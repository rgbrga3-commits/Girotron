#include <minix/girotron_hdc_region.h>

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>

#define DISK_SECTORS 524288u
#define START_LBA 2048u
#define REGION_SECTORS GIROTRON_HDC_REGION_SECTORS
#define TEST_REGION_SECTORS REGION_SECTORS
#define TEST_STORED_SECTORS 16u
#define TEST_CYLINDER_SECTORS (16u * 63u)

typedef struct {
    uint8_t mbr[GIROTRON_RAW_SECTOR];
    uint8_t outside_before[3][GIROTRON_RAW_SECTOR];
    uint64_t stored_lba[TEST_STORED_SECTORS];
    uint8_t stored_data[TEST_STORED_SECTORS][GIROTRON_RAW_SECTOR];
    unsigned int stored_count;
    unsigned int writes;
} test_disk_t;

static void write_le32(uint8_t *bytes, uint32_t value)
{
    bytes[0] = (uint8_t)value;
    bytes[1] = (uint8_t)(value >> 8);
    bytes[2] = (uint8_t)(value >> 16);
    bytes[3] = (uint8_t)(value >> 24);
}

static int disk_read(void *context, uint64_t lba, void *buffer, uint32_t count)
{
    test_disk_t *disk = context;
    uint32_t sector;

    if (lba > DISK_SECTORS || count > DISK_SECTORS - lba ||
        lba < START_LBA || lba + count > START_LBA + TEST_REGION_SECTORS) {
        return -1;
    }
    for (sector = 0; sector < count; sector++) {
        uint64_t current = lba + sector - START_LBA;
        unsigned int i;
        memset((uint8_t *)buffer + (size_t)sector * GIROTRON_RAW_SECTOR,
               0, GIROTRON_RAW_SECTOR);
        for (i = 0; i < disk->stored_count; i++) {
            if (disk->stored_lba[i] == current) {
                memcpy((uint8_t *)buffer +
                       (size_t)sector * GIROTRON_RAW_SECTOR,
                       disk->stored_data[i], GIROTRON_RAW_SECTOR);
                break;
            }
        }
    }
    return 0;
}

static int disk_write(void *context, uint64_t lba, const void *buffer,
                      uint32_t count)
{
    test_disk_t *disk = context;
    uint32_t sector;

    if (lba > DISK_SECTORS || count > DISK_SECTORS - lba ||
        lba < START_LBA || lba + count > START_LBA + TEST_REGION_SECTORS) {
        return -1;
    }
    for (sector = 0; sector < count; sector++) {
        uint64_t current = lba + sector - START_LBA;
        unsigned int i;
        for (i = 0; i < disk->stored_count; i++) {
            if (disk->stored_lba[i] == current) {
                break;
            }
        }
        if (i == TEST_STORED_SECTORS) {
            return -1;
        }
        if (i == disk->stored_count) {
            disk->stored_lba[i] = current;
            disk->stored_count++;
        }
        memcpy(disk->stored_data[i],
               (const uint8_t *)buffer +
                   (size_t)sector * GIROTRON_RAW_SECTOR,
               GIROTRON_RAW_SECTOR);
        disk->writes++;
    }
    return 0;
}

static int disk_flush(void *context)
{
    (void)context;
    return 0;
}

static int emit_live(void *context, girotron_raw_emit emit, void *emit_context)
{
    (void)context;
    if (emit(emit_context, "live-one", 8) != 0) {
        return EIO;
    }
    return emit(emit_context, "live-two", 8);
}

int main(void)
{
    test_disk_t disk;
    uint8_t mbr_before[GIROTRON_RAW_SECTOR];
    uint8_t outside_before[3][GIROTRON_RAW_SECTOR];
    girotron_hdc_region_t region;
    girotron_raw_dev_t device;
    girotron_raw_t raw;
    uint8_t sector[GIROTRON_RAW_SECTOR];
    uint8_t altered_mbr[GIROTRON_RAW_SECTOR];
    uint64_t underflow_lba;
    uint64_t capacity_difference;
    unsigned int writes_before;

    memset(&disk, 0, sizeof(disk));
    memset(disk.mbr, 0x3C, sizeof(disk.mbr));
    memset(disk.mbr + 446, 0, 64);
    disk.mbr[510] = 0x55;
    disk.mbr[511] = 0xAA;
    disk.mbr[446 + 4] = 0xDA;
    write_le32(disk.mbr + 446 + 8, START_LBA);
    write_le32(disk.mbr + 446 + 12, REGION_SECTORS);
    memcpy(mbr_before, disk.mbr, sizeof(mbr_before));
    memset(disk.outside_before, 0xA7, sizeof(disk.outside_before));
    memcpy(outside_before, disk.outside_before, sizeof(outside_before));

    assert(girotron_hdc_region_validate_capacity(DISK_SECTORS,
        DISK_SECTORS, START_LBA + REGION_SECTORS, TEST_CYLINDER_SECTORS,
        &capacity_difference) == 0);
    assert(capacity_difference == 0);
    assert(girotron_hdc_region_validate_capacity(START_LBA + REGION_SECTORS - 1,
        DISK_SECTORS, START_LBA + REGION_SECTORS, TEST_CYLINDER_SECTORS,
        &capacity_difference) == EINVAL);
    assert(girotron_hdc_region_validate_capacity(
        DISK_SECTORS - (TEST_CYLINDER_SECTORS - 1), DISK_SECTORS,
        START_LBA + REGION_SECTORS, TEST_CYLINDER_SECTORS,
        &capacity_difference) == 0);
    assert(capacity_difference == TEST_CYLINDER_SECTORS - 1);
    assert(girotron_hdc_region_validate_capacity(
        DISK_SECTORS - (TEST_CYLINDER_SECTORS + 1), DISK_SECTORS,
        START_LBA + REGION_SECTORS, TEST_CYLINDER_SECTORS,
        &capacity_difference) == EINVAL);
    assert(girotron_hdc_region_validate_capacity(
        DISK_SECTORS + TEST_CYLINDER_SECTORS + 1, DISK_SECTORS,
        START_LBA + REGION_SECTORS, TEST_CYLINDER_SECTORS,
        &capacity_difference) == EINVAL);

    assert(girotron_hdc_region_open(&region, disk.mbr, DISK_SECTORS,
        DISK_SECTORS, 0, &disk, disk_read, disk_write, disk_flush,
        &device) == 0);
    assert(device.sectors == REGION_SECTORS);
    assert(girotron_raw_open(&raw, &device) == ENOENT);
    assert(girotron_raw_format(&raw, &device) == 0);
    assert(girotron_raw_append(&raw, "persist", 7) == 0);
    assert(girotron_raw_compact(&raw, emit_live, NULL) == 0);

    writes_before = disk.writes;
    assert(girotron_hdc_region_write(&region, 1, sector, UINT32_MAX) ==
           EINVAL);
    assert(girotron_hdc_region_write(&region, 0, sector,
        (uint32_t)(device.sectors + 1)) == EINVAL);
    assert(girotron_hdc_region_write(&region, device.sectors, sector, 1) ==
           EINVAL);
    assert(girotron_hdc_region_write(&region, device.sectors - 1, sector, 2) ==
           EINVAL);
    assert(girotron_hdc_region_write(&region, 0, sector, 0) == EINVAL);
    underflow_lba = (uint64_t)0 - START_LBA;
    assert(girotron_hdc_region_write(&region, underflow_lba, sector, 1) ==
           EINVAL);
    assert(disk.writes == writes_before);
    assert(disk.writes > 0);
    assert(memcmp(mbr_before, disk.mbr, sizeof(mbr_before)) == 0);
    assert(memcmp(outside_before, disk.outside_before,
                  sizeof(outside_before)) == 0);

    assert(girotron_hdc_region_write(&region, 0, sector, 1) == 0);
    assert(disk.writes == writes_before + 1);
    assert(memcmp(mbr_before, disk.mbr, sizeof(mbr_before)) == 0);

    memcpy(altered_mbr, disk.mbr, sizeof(altered_mbr));
    altered_mbr[446 + 4] = 0x83;
    assert(girotron_hdc_region_open(&region, altered_mbr, DISK_SECTORS,
        DISK_SECTORS, 0, &disk, disk_read, disk_write, disk_flush,
        &device) == ENOENT);
    puts("girotron_hdc_region: ok");
    return 0;
}
