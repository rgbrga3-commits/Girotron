#define _NETBSD_SOURCE

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#include <minix/partition.h>
#include <minix/u64.h>
#include <sys/ioc_disk.h>

#define SECTOR_SIZE 512u
#define MBR_PARTITION_OFFSET 446u
#define MBR_ENTRY_SIZE 16u
#define MBR_PARTITION_COUNT 4u
#define BOOTLOG_PARTITION_TYPE 0xDBu
#define BOOTLOG_PARTITION_SECTORS 16384u
#define BOOTLOG_PARTITION_MIN_LBA 2048u
#define BOOTLOG_SLOT_COUNT 2u
#define BOOTLOG_SLOT_SECTORS (BOOTLOG_PARTITION_SECTORS / BOOTLOG_SLOT_COUNT)
#define BOOTLOG_SLOT_BYTES (BOOTLOG_SLOT_SECTORS * SECTOR_SIZE)
#define BOOTLOG_MAX_PAYLOAD (BOOTLOG_SLOT_BYTES - SECTOR_SIZE)
#define PARTITION_MAGIC "GTLGPRT1"
#define SLOT_MAGIC "GTLGSLT1"
#define FORMAT_VERSION 1u

typedef struct {
    uint32_t generation;
    uint32_t length;
    uint32_t crc32;
    int valid;
} slot_info_t;

static uint32_t read_le32(const uint8_t *bytes)
{
    return (uint32_t)bytes[0] |
        ((uint32_t)bytes[1] << 8) |
        ((uint32_t)bytes[2] << 16) |
        ((uint32_t)bytes[3] << 24);
}

static void write_le32(uint8_t *bytes, uint32_t value)
{
    bytes[0] = (uint8_t)value;
    bytes[1] = (uint8_t)(value >> 8);
    bytes[2] = (uint8_t)(value >> 16);
    bytes[3] = (uint8_t)(value >> 24);
}

static uint64_t minix_u64_to_uint64(u64_t value)
{
    return ((uint64_t)ex64hi(value) << 32) | ex64lo(value);
}

static int read_exact(int fd, uint64_t offset, void *buffer, size_t length)
{
    size_t done = 0;

    if (offset > (uint64_t)LONG_MAX ||
        lseek(fd, (off_t)offset, SEEK_SET) < 0) {
        return -1;
    }
    while (done < length) {
        ssize_t result = read(fd, (char *)buffer + done, length - done);

        if (result < 0 && errno == EINTR) {
            continue;
        }
        if (result <= 0) {
            if (result == 0) {
                errno = EIO;
            }
            return -1;
        }
        done += (size_t)result;
    }
    return 0;
}

static int write_exact(int fd, uint64_t offset, const void *buffer,
                       size_t length)
{
    size_t done = 0;

    if (offset > (uint64_t)LONG_MAX ||
        lseek(fd, (off_t)offset, SEEK_SET) < 0) {
        return -1;
    }
    while (done < length) {
        ssize_t result = write(fd, (const char *)buffer + done,
                               length - done);

        if (result < 0 && errno == EINTR) {
            continue;
        }
        if (result <= 0) {
            if (result == 0) {
                errno = EIO;
            }
            return -1;
        }
        done += (size_t)result;
    }
    return 0;
}

static uint32_t crc32_bytes(const uint8_t *data, size_t length)
{
    uint32_t crc = 0xFFFFFFFFu;
    size_t i;

    for (i = 0; i < length; i++) {
        unsigned int bit;

        crc ^= data[i];
        for (bit = 0; bit < 8; bit++) {
            crc = (crc >> 1) ^ ((crc & 1u) ? 0xEDB88320u : 0u);
        }
    }
    return crc ^ 0xFFFFFFFFu;
}

static int get_disk_sectors(int fd, uint64_t *sectors)
{
    struct part_geom geometry;
    uint64_t size;

    if (ioctl(fd, DIOCGETP, &geometry) != 0) {
        return -1;
    }
    size = minix_u64_to_uint64(geometry.size);
    if (size == 0 || size % SECTOR_SIZE != 0) {
        errno = EINVAL;
        return -1;
    }
    *sectors = size / SECTOR_SIZE;
    return 0;
}

static int validate_partition(int fd, uint64_t *partition_lba)
{
    uint8_t mbr[SECTOR_SIZE] __attribute__((aligned(SECTOR_SIZE)));
    uint8_t marker[SECTOR_SIZE] __attribute__((aligned(SECTOR_SIZE)));
    uint32_t starts[MBR_PARTITION_COUNT];
    uint32_t sizes[MBR_PARTITION_COUNT];
    uint64_t disk_sectors;
    unsigned int log_count = 0;
    unsigned int i;
    unsigned int j;
    uint32_t log_start = 0;

    if (get_disk_sectors(fd, &disk_sectors) != 0 ||
        read_exact(fd, 0, mbr, sizeof(mbr)) != 0) {
        return -1;
    }
    if (mbr[510] != 0x55 || mbr[511] != 0xAA) {
        errno = EINVAL;
        return -1;
    }
    for (i = 0; i < MBR_PARTITION_COUNT; i++) {
        const uint8_t *entry = mbr + MBR_PARTITION_OFFSET +
            i * MBR_ENTRY_SIZE;

        starts[i] = read_le32(entry + 8);
        sizes[i] = read_le32(entry + 12);
        if (entry[4] == 0 && starts[i] == 0 && sizes[i] == 0) {
            continue;
        }
        if (entry[4] == 0 || sizes[i] == 0 ||
            (uint64_t)starts[i] > disk_sectors ||
            (uint64_t)sizes[i] > disk_sectors - starts[i]) {
            errno = EINVAL;
            return -1;
        }
        if (entry[4] == BOOTLOG_PARTITION_TYPE) {
            log_count++;
            log_start = starts[i];
            if (sizes[i] != BOOTLOG_PARTITION_SECTORS) {
                errno = EINVAL;
                return -1;
            }
        }
    }
    if (log_count != 1 || log_start < BOOTLOG_PARTITION_MIN_LBA) {
        errno = log_count == 0 ? ENOENT : EINVAL;
        return -1;
    }
    for (i = 0; i < MBR_PARTITION_COUNT; i++) {
        uint64_t start_i;
        uint64_t end_i;

        if (sizes[i] == 0) {
            continue;
        }
        start_i = starts[i];
        end_i = start_i + sizes[i];
        for (j = i + 1; j < MBR_PARTITION_COUNT; j++) {
            uint64_t start_j;
            uint64_t end_j;

            if (sizes[j] == 0) {
                continue;
            }
            start_j = starts[j];
            end_j = start_j + sizes[j];
            if (start_i < end_j && start_j < end_i) {
                errno = EINVAL;
                return -1;
            }
        }
    }
    if (read_exact(fd, (uint64_t)log_start * SECTOR_SIZE, marker,
                   sizeof(marker)) != 0) {
        return -1;
    }
    if (memcmp(marker, PARTITION_MAGIC, 8) != 0 ||
        read_le32(marker + 8) != FORMAT_VERSION ||
        read_le32(marker + 12) != BOOTLOG_PARTITION_SECTORS) {
        errno = EINVAL;
        return -1;
    }
    *partition_lba = log_start;
    return 0;
}

static int read_slot(int fd, uint64_t partition_lba, unsigned int slot,
                     uint8_t *payload, slot_info_t *info)
{
    uint8_t header[SECTOR_SIZE] __attribute__((aligned(SECTOR_SIZE)));
    uint64_t slot_lba = partition_lba + 1u +
        (uint64_t)slot * BOOTLOG_SLOT_SECTORS;
    uint32_t sectors;
    size_t padded_length;

    memset(info, 0, sizeof(*info));
    if (read_exact(fd, slot_lba * SECTOR_SIZE, header,
                   sizeof(header)) != 0) {
        return -1;
    }
    if (memcmp(header, SLOT_MAGIC, 8) != 0 ||
        read_le32(header + 8) != FORMAT_VERSION) {
        return 0;
    }
    info->generation = read_le32(header + 12);
    info->length = read_le32(header + 16);
    info->crc32 = read_le32(header + 20);
    if (info->generation == 0 || info->length > BOOTLOG_MAX_PAYLOAD) {
        return 0;
    }
    sectors = (info->length + SECTOR_SIZE - 1u) / SECTOR_SIZE;
    padded_length = (size_t)sectors * SECTOR_SIZE;
    if (sectors != 0 &&
        read_exact(fd, (slot_lba + 1u) * SECTOR_SIZE, payload,
                   padded_length) != 0) {
        return -1;
    }
    if (crc32_bytes(payload, info->length) != info->crc32) {
        return 0;
    }
    info->valid = 1;
    return 0;
}

static void *allocate_aligned(size_t length, void **allocation)
{
    uintptr_t address;

    *allocation = malloc(length + SECTOR_SIZE - 1u);
    if (*allocation == NULL) {
        return NULL;
    }
    address = (uintptr_t)*allocation;
    address = (address + SECTOR_SIZE - 1u) &
        ~((uintptr_t)SECTOR_SIZE - 1u);
    return (void *)address;
}

static int write_bootlog(int fd, uint64_t partition_lba,
                         const char *log_path)
{
    uint8_t *payload;
    uint8_t *existing0;
    uint8_t *existing1;
    uint8_t *allocation;
    uint8_t header[SECTOR_SIZE] __attribute__((aligned(SECTOR_SIZE)));
    struct stat status;
    slot_info_t slots[BOOTLOG_SLOT_COUNT];
    uint64_t slot_lba;
    uint32_t generation;
    uint32_t sectors;
    size_t padded_length;
    size_t done = 0;
    int target;
    int log_fd;
    int error;

    log_fd = open(log_path, O_RDONLY);
    if (log_fd < 0) {
        return -1;
    }
    if (fstat(log_fd, &status) != 0) {
        error = errno;
        close(log_fd);
        errno = error;
        return -1;
    }
    if (!S_ISREG(status.st_mode) || status.st_size < 0) {
        close(log_fd);
        errno = EINVAL;
        return -1;
    }
    if ((uint64_t)status.st_size > BOOTLOG_MAX_PAYLOAD) {
        close(log_fd);
        errno = EFBIG;
        return -1;
    }
    payload = allocate_aligned(3u * BOOTLOG_SLOT_BYTES,
                               (void **)&allocation);
    if (payload == NULL) {
        error = errno != 0 ? errno : ENOMEM;
        close(log_fd);
        errno = error;
        return -1;
    }
    existing0 = payload + BOOTLOG_SLOT_BYTES;
    existing1 = existing0 + BOOTLOG_SLOT_BYTES;
    memset(payload, 0, BOOTLOG_SLOT_BYTES);
    while (done < (size_t)status.st_size) {
        ssize_t result = read(log_fd, payload + done,
                              (size_t)status.st_size - done);

        if (result < 0 && errno == EINTR) {
            continue;
        }
        if (result <= 0) {
            error = result == 0 ? EIO : errno;
            free(allocation);
            close(log_fd);
            errno = error;
            return -1;
        }
        done += (size_t)result;
    }
    if (close(log_fd) != 0) {
        error = errno;
        free(allocation);
        errno = error;
        return -1;
    }
    if (read_slot(fd, partition_lba, 0, existing0, &slots[0]) != 0 ||
        read_slot(fd, partition_lba, 1, existing1, &slots[1]) != 0) {
        error = errno;
        free(allocation);
        errno = error;
        return -1;
    }
    if (!slots[0].valid && !slots[1].valid) {
        target = 0;
        generation = 1;
    } else {
        unsigned int newest = !slots[0].valid ? 1u :
            (!slots[1].valid ? 0u :
             (slots[0].generation > slots[1].generation ? 0u : 1u));

        if (slots[newest].generation == UINT32_MAX) {
            free(allocation);
            errno = EOVERFLOW;
            return -1;
        }
        target = (int)(1u - newest);
        generation = slots[newest].generation + 1u;
    }
    sectors = ((uint32_t)status.st_size + SECTOR_SIZE - 1u) / SECTOR_SIZE;
    padded_length = (size_t)sectors * SECTOR_SIZE;
    slot_lba = partition_lba + 1u +
        (uint64_t)(unsigned int)target * BOOTLOG_SLOT_SECTORS;
    if (padded_length != 0 &&
        write_exact(fd, (slot_lba + 1u) * SECTOR_SIZE, payload,
                    padded_length) != 0) {
        error = errno;
        free(allocation);
        errno = error;
        return -1;
    }
    if (fsync(fd) != 0) {
        error = errno;
        free(allocation);
        errno = error;
        return -1;
    }
    memset(header, 0, sizeof(header));
    memcpy(header, SLOT_MAGIC, 8);
    write_le32(header + 8, FORMAT_VERSION);
    write_le32(header + 12, generation);
    write_le32(header + 16, (uint32_t)status.st_size);
    write_le32(header + 20,
               crc32_bytes(payload, (size_t)status.st_size));
    if (write_exact(fd, slot_lba * SECTOR_SIZE, header,
                    sizeof(header)) != 0 || fsync(fd) != 0) {
        error = errno;
        free(allocation);
        errno = error;
        return -1;
    }
    {
        slot_info_t verified;
        uint8_t *verify_payload = target == 0 ? existing0 : existing1;
        int verify_result = read_slot(fd, partition_lba,
                                      (unsigned int)target,
                                      verify_payload, &verified);

        if (verify_result != 0) {
            error = errno;
            free(allocation);
            errno = error;
            return -1;
        }
        if (!verified.valid || verified.generation != generation ||
            verified.length != (uint32_t)status.st_size ||
            memcmp(payload, verify_payload, (size_t)status.st_size) != 0) {
            free(allocation);
            errno = EIO;
            return -1;
        }
    }
    free(allocation);
    printf("BOOTLOG: WRITE_OK generation=%u bytes=%lu slot=%d\n",
           generation, (unsigned long)status.st_size, target);
    return 0;
}

static int run(const char *device, const char *log_path)
{
    uint64_t partition_lba;
    int fd;
    int error;
    struct stat status;

    fd = open(device, log_path == NULL ? O_RDONLY : O_RDWR);
    if (fd < 0) {
        error = errno;
        fprintf(stderr, "BOOTLOG: ERROR stage=open device=%s errno=%d (%s)\n",
                device, error, strerror(error));
        return 1;
    }
    if (fstat(fd, &status) != 0) {
        error = errno;
        close(fd);
        fprintf(stderr, "BOOTLOG: ERROR stage=stat-device errno=%d (%s)\n",
                error, strerror(error));
        return 1;
    }
    if (!S_ISBLK(status.st_mode)) {
        error = EINVAL;
        close(fd);
        fprintf(stderr, "BOOTLOG: ERROR stage=validate-device errno=%d (%s)\n",
                error, strerror(error));
        return 1;
    }
    if (validate_partition(fd, &partition_lba) != 0) {
        error = errno;
        close(fd);
        fprintf(stderr,
                "BOOTLOG: ERROR stage=validate-partition device=%s "
                "errno=%d (%s)\n", device, error, strerror(error));
        return 1;
    }
    if (log_path == NULL) {
        close(fd);
        printf("BOOTLOG: PARTITION_OK device=%s start_lba=%llu "
               "sectors=%u\n", device,
               (unsigned long long)partition_lba,
               BOOTLOG_PARTITION_SECTORS);
        return 0;
    }
    if (write_bootlog(fd, partition_lba, log_path) != 0) {
        error = errno;
        close(fd);
        fprintf(stderr, "BOOTLOG: ERROR stage=write errno=%d (%s)\n",
                error, strerror(error));
        return 1;
    }
    if (close(fd) != 0) {
        error = errno;
        fprintf(stderr, "BOOTLOG: ERROR stage=close errno=%d (%s)\n",
                error, strerror(error));
        return 1;
    }
    return 0;
}

int main(int argc, char **argv)
{
    if (argc == 3 && strcmp(argv[1], "--probe") == 0) {
        return run(argv[2], NULL);
    }
    if (argc == 3) {
        return run(argv[1], argv[2]);
    }
    fprintf(stderr, "usage: girotron_bootlog --probe device | device log-file\n");
    return 2;
}
