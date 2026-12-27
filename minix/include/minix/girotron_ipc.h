#ifndef _MINIX_GIROTRON_IPC_H
#define _MINIX_GIROTRON_IPC_H

#include <stddef.h>
#include <stdint.h>

#define GIROTRON_HDC_SERVICE_LABEL "girotron.hdc.sdm"
#define GIROTRON_HDC_RAW_DEVICE_UNCONFIGURED "nao configurado"
#define GIROTRON_HDC_ENDPOINT_FILE "/var/run/girotron-hdc.endpoint"
#define GIROTRON_HDC_IPC_BASE 0x4700
#define GIROTRON_HDC_IPC_LEARN_BEGIN (GIROTRON_HDC_IPC_BASE + 1)
#define GIROTRON_HDC_IPC_LEARN_DATA (GIROTRON_HDC_IPC_BASE + 2)
#define GIROTRON_HDC_IPC_LEARN_COMMIT (GIROTRON_HDC_IPC_BASE + 3)
#define GIROTRON_HDC_IPC_RECALL_BEGIN (GIROTRON_HDC_IPC_BASE + 4)
#define GIROTRON_HDC_IPC_RECALL_DATA (GIROTRON_HDC_IPC_BASE + 5)
#define GIROTRON_HDC_IPC_RECALL_COMMIT (GIROTRON_HDC_IPC_BASE + 6)
#define GIROTRON_HDC_IPC_RECALL_RESULT (GIROTRON_HDC_IPC_BASE + 7)
#define GIROTRON_HDC_IPC_CANCEL (GIROTRON_HDC_IPC_BASE + 8)
#define GIROTRON_HDC_IPC_STATUS (GIROTRON_HDC_IPC_BASE + 9)
#define GIROTRON_HDC_IPC_RAW_STATUS (GIROTRON_HDC_IPC_BASE + 10)
#define GIROTRON_HDC_IPC_FORMAT_CONFIRM (GIROTRON_HDC_IPC_BASE + 11)
#define GIROTRON_HDC_FORMAT_CONFIRMATION 0x47485246

#define GIROTRON_HDC_IPC_CHUNK_SIZE 40

typedef enum {
    GIROTRON_HDC_STATE_ENDPOINT_ABSENT,
    GIROTRON_HDC_STATE_IPC_FAILED,
    GIROTRON_HDC_STATE_DEVICE_ERROR,
    GIROTRON_HDC_STATE_NOT_FORMATTED,
    GIROTRON_HDC_STATE_READY
} girotron_hdc_state_t;

typedef struct {
    girotron_hdc_state_t state;
    int error;
    int formatted;
    int record_count;
    uint32_t region_start_lba;
    uint32_t region_sectors;
    char device_path[GIROTRON_HDC_IPC_CHUNK_SIZE];
} girotron_hdc_status_t;

typedef struct {
    uint32_t offset;
    uint32_t total_length;
    uint32_t chunk_length;
    int32_t value;
    char data[GIROTRON_HDC_IPC_CHUNK_SIZE];
} girotron_hdc_ipc_payload_t;

int girotron_ipc_learn(const char *text, size_t length, int *record_count);
int girotron_ipc_recall(const char *query, size_t length, char *output,
                        size_t output_capacity, int *similarity);
int girotron_ipc_status(int *record_count);
int girotron_ipc_raw_status(girotron_hdc_status_t *status);
int girotron_ipc_format(int *record_count);

#endif
