#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>
#include "girotron_ntfs.h"

static uint16_t le16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static uint32_t le32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
        ((uint32_t)p[3] << 24);
}

int main(int argc, char **argv)
{
    gntfs_t fs;
    char attributes[2048];
    int fd, dirty = -1, r;

    if (argc < 2) return 2;
    memset(&fs, 0, sizeof(fs));
    fd = open(argv[1], O_RDWR);
    if (fd < 0) { perror("open"); return 2; }
    r = gntfs_mount(&fs, fd, 0);
    printf("mount=%d record_bytes=%u\n", r, fs.record_bytes);
    if (r != 0) return 1;

    /* Carrega o registo 3 ($Volume) e mostra o que a biblioteca ve. */
    r = gntfs_record_attributes(&fs, GNTFS_VOLUME_RECORD, attributes,
        sizeof(attributes));
    printf("gntfs_record_attributes(3) = %d\n%s\n", r, attributes);
    if (fs.record != NULL) {
        uint8_t *rec = fs.record;
        uint32_t cursor = le16(rec + 0x14);

        printf("record 0x14 (attrOffset) = %u\n", cursor);
        for (;;) {
            uint32_t type = le32(rec + cursor);
            uint32_t len;
            int nonres;

            if (type == 0xFFFFFFFFu)
                break;
            len = le32(rec + cursor + 4);
            nonres = rec[cursor + 8] != 0;
            printf("  attr type=0x%02x len=%u nonres=%d", type, len, nonres);
            if (!nonres) {
                uint32_t vlen = le32(rec + cursor + 0x10);
                uint16_t voff = le16(rec + cursor + 0x14);

                printf(" vlen=%u voff=%u", vlen, voff);
                if (type == 0x70 && vlen >= 12) {
                    const uint8_t *v = rec + cursor + voff;
                    int i;

                    printf(" value:");
                    for (i = 0; i < 12; i++)
                        printf(" %02x", v[i]);
                    printf(" flags=%u", le16(v + 10));
                }
            }
            printf("\n");
            if (len < 8)
                break;
            cursor += len;
        }
    } else {
        printf("fs.record == NULL\n");
    }
    r = gntfs_volume_dirty(&fs, &dirty);
    printf("gntfs_volume_dirty r=%d dirty=%d\n", r, dirty);
    gntfs_unmount(&fs);
    close(fd);
    return 0;
}
