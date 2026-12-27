#define _NETBSD_SOURCE

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#include <fcntl.h>
#include <stdint.h>

#include <minix/girotron_hdc_raw.h>

#include "../servers/girotron/raw_device.h"

#define DEVICE_OPEN_MAX_RETRIES 30
#define DEVICE_OPEN_RETRY_DELAY 1
#define TEST_DISK_SECTORS 524288u
#define TEST_PARTITION_LBA 2048u
#define TEST_CYLINDER_SECTORS (16u * 63u)
#define TEST_RECORD "GIROTRON_RAWPROBE_PERSIST_V1"

typedef struct {
    uint32_t count;
    int found_test_record;
} replay_result_t;

static int count_record(void *context, const void *data, uint32_t length)
{
    replay_result_t *result = context;

    result->count++;
    if (length == sizeof(TEST_RECORD) - 1 &&
        memcmp(data, TEST_RECORD, sizeof(TEST_RECORD) - 1) == 0) {
        result->found_test_record = 1;
    }
    return 0;
}

static int report_error(const char *stage, int error)
{
    fprintf(stderr, "RAW_TEST: ERROR stage=%s errno=%d (%s)\n",
            stage, error, strerror(error));
    return 1;
}

static int report_node_stat(const char *path)
{
    struct stat status;

    if (stat(path, &status) != 0) {
        fprintf(stderr, "RAW_TEST: STAT node=%s errno=%d (%s)\n",
                path, errno, strerror(errno));
        return errno;
    }

    fprintf(stderr,
            "RAW_TEST: STAT node=%s mode=%o block=%d rdev=%lu "
            "major=%u minor=%u\n",
            path, (unsigned int)status.st_mode,
            S_ISBLK(status.st_mode) ? 1 : 0,
            (unsigned long)status.st_rdev,
            (unsigned int)major(status.st_rdev),
            (unsigned int)minor(status.st_rdev));
    return 0;
}

static int read_mbr_only(const char *path)
{
    uint8_t mbr[GIROTRON_RAW_SECTOR]
        __attribute__((aligned(GIROTRON_RAW_SECTOR)));
    ssize_t result;
    int error;
    int fd = open(path, O_RDONLY);

    if (fd < 0) {
        error = errno != 0 ? errno : EIO;
        fprintf(stderr,
            "RAW_TEST: MBR_READ stage=open-disk-readonly errno=%d "
            "bytes=%u offset=0 alignment=%u\n",
            error, (unsigned int)GIROTRON_RAW_SECTOR,
            (unsigned int)GIROTRON_RAW_SECTOR);
        return report_error("open-disk-readonly", error);
    }

    result = pread(fd, mbr, GIROTRON_RAW_SECTOR, 0);
    error = result == (ssize_t)GIROTRON_RAW_SECTOR ? 0 :
        (result < 0 && errno != 0 ? errno : EIO);
    fprintf(stderr,
        "RAW_TEST: MBR_READ stage=read-mbr-sector0 errno=%d bytes=%u "
        "offset=0 alignment=%u buffer_mod_alignment=%lu result=%ld\n",
        error, (unsigned int)GIROTRON_RAW_SECTOR,
        (unsigned int)GIROTRON_RAW_SECTOR,
        (unsigned long)((uintptr_t)mbr % GIROTRON_RAW_SECTOR),
        (long)result);
    if (close(fd) != 0 && error == 0) {
        error = errno != 0 ? errno : EIO;
        fprintf(stderr,
            "RAW_TEST: MBR_READ stage=close-disk-readonly errno=%d\n",
            error);
    }
    if (error != 0) {
        return report_error("read-mbr-sector0", error);
    }
    return 0;
}

static void report_mbr(const char *disk_path,
                       const girotron_hdc_raw_device_t *backend)
{
    fprintf(stderr,
        "RAW_TEST: MBR_OK node=%s access=O_RDONLY sector=0 bytes=512 "
        "signature=55AA type=0xDA "
        "disk_sectors=%llu start_lba=%llu partition_sectors=%llu\n",
        disk_path,
        (unsigned long long)backend->disk_sectors,
        (unsigned long long)backend->region.start_lba,
        (unsigned long long)backend->region.sectors);
}

int main(int argc, char **argv)
{
    girotron_hdc_raw_device_t backend;
    girotron_raw_t raw;
    girotron_raw_t verified;
    replay_result_t replay;
    const char *stage = "arguments";
    const char *device_failure_stage = NULL;
    const char *disk_path;
    int error;
    int exit_code = 1;
    int partition_only = 0;
    uint64_t required_sectors;
    uint64_t capacity_difference;
    unsigned int attempts = 0;
    unsigned int retries = 0;
    int mbr_reported = 0;

    memset(&backend, 0, sizeof(backend));
    backend.fd = -1;
    if (argc == 3 && strcmp(argv[1], "--read-mbr-only") == 0) {
        return read_mbr_only(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "--stat-only") == 0) {
        error = report_node_stat(argv[2]);
        return error == 0 ? 0 : report_error("stat-device-node", error);
    }
    if (argc == 3 && strcmp(argv[1], "--partition0-only") == 0) {
        disk_path = argv[2];
        partition_only = 1;
    } else if (argc == 2) {
        disk_path = argv[1];
    } else {
        return report_error(stage, EINVAL);
    }

    (void)report_node_stat(disk_path);

    stage = "open-device";
    for (;;) {
        attempts++;
        fprintf(stderr, "RAW_TEST: DEVICE_ATTEMPT attempt=%u\n", attempts);
        if (partition_only) {
            error = girotron_hdc_raw_device_open_partition0_only_diagnostic(
                disk_path, &backend, &device_failure_stage);
        } else {
            error = girotron_hdc_raw_device_open_diagnostic(
                disk_path, &backend, &device_failure_stage);
        }
        if (backend.region.sectors != 0 && !mbr_reported) {
            report_mbr(disk_path, &backend);
            mbr_reported = 1;
        }
        if (error == 0) {
            fprintf(stderr,
                "RAW_TEST: DEVICE_RESULT attempt=%u status=ok\n", attempts);
            break;
        }
        fprintf(stderr,
            "RAW_TEST: DEVICE_RESULT attempt=%u stage=%s errno=%d (%s)\n",
            attempts,
            device_failure_stage != NULL ? device_failure_stage :
                "open-device",
            error, strerror(error));
        if (error != ENXIO || retries == DEVICE_OPEN_MAX_RETRIES) {
            if (error == ENXIO) {
                fprintf(stderr,
                    "RAW_TEST: ENXIO retries exhausted count=%u\n",
                    retries);
            }
            stage = device_failure_stage != NULL ?
                device_failure_stage : "open-device";
            goto failed;
        }
        retries++;
        fprintf(stderr, "RAW_TEST: DEVICE_WAIT retry=%u/%u delay_s=%d\n",
                retries, DEVICE_OPEN_MAX_RETRIES, DEVICE_OPEN_RETRY_DELAY);
        sleep(DEVICE_OPEN_RETRY_DELAY);
    }
    if (!mbr_reported) {
        report_mbr(argv[1], &backend);
    }
    if (error != 0) {
        goto failed;
    }
    if (backend.region.start_lba != TEST_PARTITION_LBA ||
        backend.region.sectors != GIROTRON_HDC_REGION_SECTORS) {
        stage = "test-disk-geometry";
        error = EINVAL;
        goto failed;
    }
    required_sectors = backend.region.start_lba + backend.region.sectors;
    error = girotron_hdc_region_validate_capacity(backend.disk_sectors,
        TEST_DISK_SECTORS, required_sectors, TEST_CYLINDER_SECTORS,
        &capacity_difference);
    if (error != 0) {
        uint64_t difference = backend.disk_sectors > TEST_DISK_SECTORS ?
            backend.disk_sectors - TEST_DISK_SECTORS :
            TEST_DISK_SECTORS - backend.disk_sectors;

        fprintf(stderr,
            "RAW_TEST: GEOMETRY_REJECT driver_sectors=%llu image_sectors=%u "
            "difference=%llu required_sectors=%llu cylinder_sectors=%u\n",
            (unsigned long long)backend.disk_sectors,
            (unsigned int)TEST_DISK_SECTORS,
            (unsigned long long)difference,
            (unsigned long long)required_sectors,
            (unsigned int)TEST_CYLINDER_SECTORS);
        stage = "test-disk-geometry";
        goto failed;
    }
    if (capacity_difference != 0) {
        fprintf(stderr,
            "RAW_TEST: WARN geometry driver_sectors=%llu image_sectors=%u "
            "difference=%llu cylinder_sectors=%u\n",
            (unsigned long long)backend.disk_sectors,
            (unsigned int)TEST_DISK_SECTORS,
            (unsigned long long)capacity_difference,
            (unsigned int)TEST_CYLINDER_SECTORS);
    } else {
        fprintf(stderr,
            "RAW_TEST: GEOMETRY_OK driver_sectors=%llu image_sectors=%u "
            "difference=0 required_sectors=%llu\n",
            (unsigned long long)backend.disk_sectors,
            (unsigned int)TEST_DISK_SECTORS,
            (unsigned long long)required_sectors);
    }

    stage = "open-journal";
    error = girotron_raw_open(&raw, &backend.device);
    if (error == ENOENT) {
        stage = "format-unformatted-journal";
        error = girotron_raw_format(&raw, &backend.device);
        if (error != 0) {
            goto failed;
        }
        stage = "append-test-record";
        error = girotron_raw_append(&raw, TEST_RECORD,
                                    sizeof(TEST_RECORD) - 1);
        if (error != 0) {
            goto failed;
        }
        stage = "verify-written-record";
        error = girotron_raw_open(&verified, &backend.device);
        if (error != 0) {
            goto failed;
        }
        memset(&replay, 0, sizeof(replay));
        error = girotron_raw_replay(&verified, count_record, &replay);
        if (error != 0) {
            goto failed;
        }
        if (!replay.found_test_record || replay.count != 1) {
            error = EIO;
            goto failed;
        }
        printf("RAW_TEST: WRITE_OK count=%u\n", replay.count);
        exit_code = 0;
        goto done;
    }
    if (error != 0) {
        goto failed;
    }

    stage = "replay-formatted-journal";
    memset(&replay, 0, sizeof(replay));
    error = girotron_raw_replay(&raw, count_record, &replay);
    if (error != 0) {
        goto failed;
    }
    if (!replay.found_test_record) {
        stage = "persistence-marker";
        error = ENOENT;
        goto failed;
    }
    printf("RAW_TEST: PERSIST_OK count=%u\n", replay.count);
    exit_code = 0;
    goto done;

failed:
    report_error(stage, error);
done:
    girotron_hdc_raw_device_close(&backend);
    return exit_code;
}
