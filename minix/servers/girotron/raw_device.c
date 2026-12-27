#define _POSIX_C_SOURCE 200809L
#define _NETBSD_SOURCE

#include "raw_device.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/types.h>
#include <unistd.h>

#include <minix/partition.h>
#include <minix/u64.h>
#include <sys/ioc_disk.h>

#define PARTITION_NODE_COUNT 4

static uint64_t u64_to_uint64(u64_t value)
{
    return ((uint64_t)ex64hi(value) << 32) | ex64lo(value);
}

static int read_exact(int fd, uint64_t lba, void *buffer, uint32_t count)
{
    uint64_t byte_offset = lba * GIROTRON_RAW_SECTOR;
    size_t bytes = (size_t)count * GIROTRON_RAW_SECTOR;
    size_t done = 0;

    if (lba > (uint64_t)LONG_MAX / GIROTRON_RAW_SECTOR ||
        lseek(fd, (off_t)byte_offset, SEEK_SET) < 0) {
        return -1;
    }
    while (done < bytes) {
        ssize_t result = read(fd, (char *)buffer + done, bytes - done);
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

static int write_exact(int fd, uint64_t lba, const void *buffer,
                       uint32_t count)
{
    uint64_t byte_offset = lba * GIROTRON_RAW_SECTOR;
    size_t bytes = (size_t)count * GIROTRON_RAW_SECTOR;
    size_t done = 0;

    if (lba > (uint64_t)LONG_MAX / GIROTRON_RAW_SECTOR ||
        lseek(fd, (off_t)byte_offset, SEEK_SET) < 0) {
        return -1;
    }
    while (done < bytes) {
        ssize_t result = write(fd, (const char *)buffer + done,
                               bytes - done);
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

static int io_read(void *context, uint64_t lba, void *buffer, uint32_t count)
{
    girotron_hdc_raw_device_t *backend = context;
    return read_exact(backend->fd, lba, buffer, count);
}

static int io_write(void *context, uint64_t lba, const void *buffer,
                    uint32_t count)
{
    girotron_hdc_raw_device_t *backend = context;
    return write_exact(backend->fd, lba, buffer, count);
}

static int io_flush(void *context)
{
    girotron_hdc_raw_device_t *backend = context;
    return fsync(backend->fd);
}

static int get_partition_geometry(int fd, uint64_t *base_bytes,
                                  uint64_t *size_bytes,
                                  uint64_t *cylinder_sectors)
{
    struct part_geom geometry;

    if (ioctl(fd, DIOCGETP, &geometry) != 0) {
        return -1;
    }
    *base_bytes = u64_to_uint64(geometry.base);
    *size_bytes = u64_to_uint64(geometry.size);
    if (cylinder_sectors != NULL) {
        if (geometry.heads == 0 || geometry.sectors == 0) {
            errno = EINVAL;
            return -1;
        }
        *cylinder_sectors =
            (uint64_t)geometry.heads * (uint64_t)geometry.sectors;
    }
    return 0;
}

static int read_disk_mbr(int fd, uint8_t mbr[GIROTRON_RAW_SECTOR])
{
    ssize_t result = pread(fd, mbr, GIROTRON_RAW_SECTOR, 0);
    int error = result == (ssize_t)GIROTRON_RAW_SECTOR ? 0 :
        (result < 0 && errno != 0 ? errno : EIO);

    fprintf(stderr,
        "GIROTRON_HDC: MBR_READ offset=0 bytes=%u alignment=%u "
        "buffer_mod_alignment=%lu result=%ld errno=%d\n",
        (unsigned int)GIROTRON_RAW_SECTOR,
        (unsigned int)GIROTRON_RAW_SECTOR,
        (unsigned long)((uintptr_t)mbr % GIROTRON_RAW_SECTOR),
        (long)result, error);
    if (error != 0) {
        errno = error;
        return -1;
    }
    return 0;
}

static int open_partition_node(const char *disk_path,
                               girotron_hdc_raw_device_t *backend,
                               const uint8_t mbr[GIROTRON_RAW_SECTOR],
                               uint64_t start_lba, uint64_t sectors,
                               int partition0_only)
{
    unsigned int i;
    unsigned int node_count =
        partition0_only ? 1 : PARTITION_NODE_COUNT;
    int found_node = 0;

    for (i = 0; i < node_count; i++) {
        char path[PATH_MAX];
        uint64_t base_bytes;
        uint64_t size_bytes;
        int fd;
        int length = snprintf(path, sizeof(path), "%sp%u", disk_path, i);

        if (length < 0 || (size_t)length >= sizeof(path)) {
            return ENAMETOOLONG;
        }
        fd = open(path, O_RDONLY);
        if (fd < 0) {
            if (errno == ENOENT) {
                continue;
            }
            return errno != 0 ? errno : EIO;
        }
        found_node = 1;
        if (get_partition_geometry(fd, &base_bytes, &size_bytes, NULL) != 0) {
            int error = errno != 0 ? errno : EIO;
            close(fd);
            return error;
        }
        close(fd);
        if (base_bytes == start_lba * GIROTRON_RAW_SECTOR &&
            size_bytes == sectors * GIROTRON_RAW_SECTOR) {
            fd = open(path, O_RDWR);
            if (fd < 0) {
                return errno != 0 ? errno : EIO;
            }
            backend->fd = fd;
            backend->partition_node = 1;
            {
                int result = girotron_hdc_region_open(&backend->region, mbr,
                backend->disk_sectors, sectors, 1, backend, io_read,
                io_write, io_flush, &backend->device);
                if (result != 0) {
                    close(backend->fd);
                    backend->fd = -1;
                }
                return result;
            }
        }
    }
    return found_node ? EINVAL : ENOENT;
}

static int raw_device_open_diagnostic(
    const char *disk_path, girotron_hdc_raw_device_t *backend,
    const char **failure_stage, int allow_disk_fallback,
    int partition0_only)
{
    uint8_t mbr[GIROTRON_RAW_SECTOR]
        __attribute__((aligned(GIROTRON_RAW_SECTOR)));
    uint64_t disk_bytes;
    uint64_t start_lba;
    uint64_t region_sectors;
    int read_fd;
    int result;

    if (failure_stage != NULL) {
        *failure_stage = "validate-arguments";
    }
    if (disk_path == NULL || disk_path[0] == '\0' || backend == NULL) {
        return EINVAL;
    }
    memset(backend, 0, sizeof(*backend));
    backend->fd = -1;
    if (failure_stage != NULL) {
        *failure_stage = "open-disk-readonly";
    }
    read_fd = open(disk_path, O_RDONLY);
    if (read_fd < 0) {
        return errno != 0 ? errno : EIO;
    }
    {
        uint64_t base_bytes;
        if (failure_stage != NULL) {
            *failure_stage = "read-disk-geometry";
        }
        if (get_partition_geometry(read_fd, &base_bytes, &disk_bytes,
                                   &backend->cylinder_sectors) != 0) {
            result = errno != 0 ? errno : EIO;
            close(read_fd);
            return result;
        }
    }
    if (failure_stage != NULL) {
        *failure_stage = "validate-disk-geometry";
    }
    if (disk_bytes == 0 || disk_bytes % GIROTRON_RAW_SECTOR != 0) {
        close(read_fd);
        return EINVAL;
    }
    backend->disk_sectors = disk_bytes / GIROTRON_RAW_SECTOR;
    if (failure_stage != NULL) {
        *failure_stage = "read-mbr-sector0";
    }
    if (read_disk_mbr(read_fd, mbr) != 0) {
        result = errno != 0 ? errno : EIO;
        close(read_fd);
        return result;
    }
    close(read_fd);
    if (failure_stage != NULL) {
        *failure_stage = "validate-mbr";
    }
    result = girotron_hdc_region_open(&backend->region, mbr,
        backend->disk_sectors, backend->disk_sectors, 0, backend, io_read,
        io_write, io_flush, &backend->device);
    if (result != 0) {
        return result;
    }
    start_lba = backend->region.start_lba;
    region_sectors = backend->region.sectors;
    if (failure_stage != NULL) {
        *failure_stage = "open-partition-node";
    }
    result = open_partition_node(disk_path, backend, mbr, start_lba,
                                 region_sectors, partition0_only);
    if (result == 0) {
        if (failure_stage != NULL) {
            *failure_stage = NULL;
        }
        return 0;
    }
    if (result != ENOENT) {
        return result;
    }
    if (!allow_disk_fallback) {
        return result;
    }
    if (failure_stage != NULL) {
        *failure_stage = "open-disk-readwrite";
    }
    backend->fd = open(disk_path, O_RDWR);
    if (backend->fd < 0) {
        return errno != 0 ? errno : EIO;
    }
    backend->partition_node = 0;
    if (failure_stage != NULL) {
        *failure_stage = "validate-mbr";
    }
    result = girotron_hdc_region_open(&backend->region, mbr,
        backend->disk_sectors, backend->disk_sectors, 0, backend, io_read,
        io_write, io_flush, &backend->device);
    if (result != 0) {
        close(backend->fd);
        backend->fd = -1;
    } else if (failure_stage != NULL) {
        *failure_stage = NULL;
    }
    return result;
}

int girotron_hdc_raw_device_open_diagnostic(
    const char *disk_path, girotron_hdc_raw_device_t *backend,
    const char **failure_stage)
{
    return raw_device_open_diagnostic(disk_path, backend, failure_stage, 1, 0);
}

int girotron_hdc_raw_device_open_partition0_only_diagnostic(
    const char *disk_path, girotron_hdc_raw_device_t *backend,
    const char **failure_stage)
{
    return raw_device_open_diagnostic(disk_path, backend, failure_stage, 0,
                                      1);
}

int girotron_hdc_raw_device_open(const char *disk_path,
                                 girotron_hdc_raw_device_t *backend)
{
    return girotron_hdc_raw_device_open_diagnostic(disk_path, backend, NULL);
}

void girotron_hdc_raw_device_close(girotron_hdc_raw_device_t *backend)
{
    if (backend != NULL && backend->fd >= 0) {
        close(backend->fd);
        backend->fd = -1;
    }
}
