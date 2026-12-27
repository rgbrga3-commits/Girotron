/* Regression: data-sector success must not hide directory-sector failure.
 * Host-only, operates on an anonymous temporary image. */
#define _POSIX_C_SOURCE 200809L
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

static off_t failed_sector = -1;
static ssize_t fault_write(int fd, const void *data, size_t size)
{
    off_t pos = lseek(fd, 0, SEEK_CUR);
    if (failed_sector >= 0 && pos == failed_sector) {
        errno = EIO;
        return -1;
    }
    return write(fd, data, size);
}

#define write fault_write
#include "../../minix/commands/girotron/girotron_fat.c"
#undef write

int main(void)
{
    char path[] = "/tmp/girotron-fat-fault-XXXXXX";
    gfat_format_t options;
    gfat_t volume;
    gfat_dirent_t entry;
    int result, fd = mkstemp(path);

    if (fd < 0)
        return 2;
    unlink(path);
    memset(&options, 0, sizeof(options));
    options.fat_bits = 32;
    if (ftruncate(fd, 64 * 1024 * 1024) != 0 ||
        gfat_format(fd, 64 * 1024 * 2, &options) != 0 ||
        gfat_mount(&volume, fd, 1, 0) != 0)
        return 2;
    {
        int i;
        char name[80];
        for (i = 0; i < 40; i++) {
            snprintf(name, sizeof(name), "ficheiro longo fronteira %02d.txt", i);
            if (gfat_create(&volume, GFAT_ROOT, name, 0, &entry) != 0) {
                fprintf(stderr, "FAIL: sector boundary create %d\n", i);
                return 1;
            }
        }
        for (i = 0; i < 40; i++) {
            snprintf(name, sizeof(name), "ficheiro longo fronteira %02d.txt", i);
            if (gfat_dir_find(&volume, GFAT_ROOT, name, &entry) != 0) {
                fprintf(stderr, "FAIL: hidden behind end marker %d\n", i);
                return 1;
            }
        }
        puts("FAT_DIRECTORY_BOUNDARIES_VISIBLE");
    }
    if (gfat_create(&volume, GFAT_ROOT, "fault.txt", 0, &entry) != 0 ||
        gfat_write(&volume, &entry, 0, "abc", 3) != 3)
        return 2;
    failed_sector = (off_t)(entry.entry_lba * volume.bytes_per_sector);
    result = gfat_write(&volume, &entry, 0, "xyz", 3);
    failed_sector = -1;
    if (gfat_sync(&volume) != -EIO || gfat_mark_clean(&volume) != -EIO) {
        fprintf(stderr, "FAIL: failed transaction may be marked clean\n");
        return 1;
    }
    gfat_unmount(&volume);
    close(fd);
    if (result != -EIO) {
        fprintf(stderr, "FAIL: directory write failed but result=%d\n", result);
        return 1;
    }
    puts("FAT_METADATA_FAILURE_PROPAGATED");
    return 0;
}