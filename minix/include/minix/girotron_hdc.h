#ifndef _MINIX_GIROTRON_HDC_H
#define _MINIX_GIROTRON_HDC_H

#include <stddef.h>
#include <stdint.h>

#include <minix/girotron_hdc_raw.h>

#define GIROTRON_HDC_MAX_TEXT 240
#define GIROTRON_HDC_MAX_RECORDS 256
#define GIROTRON_HDC_VECTOR_WORDS 32

typedef struct {
    char text[GIROTRON_HDC_MAX_TEXT + 1];
    uint32_t vector[GIROTRON_HDC_VECTOR_WORDS];
} girotron_hdc_record_t;

typedef struct {
    girotron_hdc_record_t *records;
    size_t count;
    const char *journal_path;
    girotron_raw_t raw;
    int raw_enabled;
    int raw_formatted;
    int journal_failed;
} girotron_hdc_store_t;

int girotron_hdc_store_init(girotron_hdc_store_t *store,
                            const char *journal_path);
int girotron_hdc_store_init_raw(girotron_hdc_store_t *store,
                                const girotron_raw_dev_t *device);
int girotron_hdc_store_format_raw(girotron_hdc_store_t *store);
void girotron_hdc_store_destroy(girotron_hdc_store_t *store);
int girotron_hdc_store_learn(girotron_hdc_store_t *store,
                             const char *text, size_t length);
int girotron_hdc_store_recall(girotron_hdc_store_t *store,
                              const char *query, size_t length,
                              char *output, size_t output_capacity,
                              int *similarity);

#endif
