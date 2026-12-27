#define _SYSTEM

#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <lib.h>
#include <minix/girotron_hdc.h>
#include <minix/girotron_ipc.h>
#include <minix/syslib.h>

static int find_service(endpoint_t *service)
{
    FILE *file;
    char line[32];
    char *end;
    long value;
    int result = 0;

    file = fopen(GIROTRON_HDC_ENDPOINT_FILE, "r");
    if (file == NULL) {
        return errno != 0 ? errno : EIO;
    }
    errno = 0;
    if (fgets(line, sizeof(line), file) == NULL) {
        result = ferror(file) && errno != 0 ? errno : EINVAL;
    } else if (strlen(line) == sizeof(line) - 1 &&
               line[sizeof(line) - 2] != '\n' && !feof(file)) {
        result = EINVAL;
    }
    if (fclose(file) != 0 && result == 0) {
        result = errno != 0 ? errno : EIO;
    }
    if (result != 0) {
        return result;
    }

    errno = 0;
    value = strtol(line, &end, 10);
    if (errno == ERANGE || end == line || value < INT_MIN ||
        value > INT_MAX) {
        return EINVAL;
    }
    while (*end != '\0' && isspace((unsigned char)*end)) {
        end++;
    }
    if (*end != '\0') {
        return EINVAL;
    }
    *service = (endpoint_t)value;
    return OK;
}

static int send_request(endpoint_t service, int type,
                        girotron_hdc_ipc_payload_t *payload)
{
    message request;
    int result;

    memset(&request, 0, sizeof(request));
    request.m_type = type;
    if (payload != NULL) {
        memcpy(&request.m_m10, payload, sizeof(*payload));
    }
    result = ipc_sendrec(service, &request);
    if (result != OK) {
        return result;
    }
    if (payload != NULL) {
        memcpy(payload, &request.m_m10, sizeof(*payload));
    }
    return request.m_type;
}

static void cancel_request(endpoint_t service)
{
    girotron_hdc_ipc_payload_t payload;
    int result;

    memset(&payload, 0, sizeof(payload));
    result = send_request(service, GIROTRON_HDC_IPC_CANCEL, &payload);
    if (result != OK) {
        fprintf(stderr, "girotron IPC: cannot cancel request: %s (%d)\n",
                strerror(result), result);
    }
}

static int send_input(endpoint_t service, const char *text, size_t length,
                      int begin_type, int data_type, int commit_type,
                      girotron_hdc_ipc_payload_t *result_payload)
{
    girotron_hdc_ipc_payload_t payload;
    size_t offset;
    size_t chunk_length;
    int result;

    memset(&payload, 0, sizeof(payload));
    payload.total_length = (uint32_t)length;
    result = send_request(service, begin_type, &payload);
    if (result != OK) {
        return result;
    }

    offset = 0;
    while (offset < length) {
        size_t remaining = length - offset;
        chunk_length = remaining < GIROTRON_HDC_IPC_CHUNK_SIZE ?
            remaining : GIROTRON_HDC_IPC_CHUNK_SIZE;
        memset(&payload, 0, sizeof(payload));
        payload.offset = (uint32_t)offset;
        payload.total_length = (uint32_t)length;
        payload.chunk_length = (uint32_t)chunk_length;
        memcpy(payload.data, text + offset, chunk_length);
        result = send_request(service, data_type, &payload);
        if (result != OK) {
            cancel_request(service);
            return result;
        }
        offset += chunk_length;
    }

    memset(&payload, 0, sizeof(payload));
    result = send_request(service, commit_type, &payload);
    if (result != OK) {
        cancel_request(service);
        return result;
    }
    if (result_payload != NULL) {
        *result_payload = payload;
    }
    return OK;
}

int girotron_ipc_learn(const char *text, size_t length, int *record_count)
{
    endpoint_t service;
    girotron_hdc_ipc_payload_t payload;
    int result;

    if (text == NULL || record_count == NULL || length == 0 ||
        length > GIROTRON_HDC_MAX_TEXT) {
        return EINVAL;
    }
    result = find_service(&service);
    if (result != OK) {
        return result;
    }
    result = send_input(service, text, length,
                        GIROTRON_HDC_IPC_LEARN_BEGIN,
                        GIROTRON_HDC_IPC_LEARN_DATA,
                        GIROTRON_HDC_IPC_LEARN_COMMIT, &payload);
    if (result == OK) {
        *record_count = payload.value;
    }
    return result;
}

int girotron_ipc_recall(const char *query, size_t length, char *output,
                        size_t output_capacity, int *similarity)
{
    endpoint_t service;
    girotron_hdc_ipc_payload_t payload;
    size_t output_length;
    size_t offset;
    size_t chunk_length;
    int result_similarity;
    int result;

    if (query == NULL || output == NULL || similarity == NULL || length == 0 ||
        length > GIROTRON_HDC_MAX_TEXT ||
        output_capacity < GIROTRON_HDC_MAX_TEXT + 1) {
        return EINVAL;
    }
    result = find_service(&service);
    if (result != OK) {
        return result;
    }
    result = send_input(service, query, length,
                        GIROTRON_HDC_IPC_RECALL_BEGIN,
                        GIROTRON_HDC_IPC_RECALL_DATA,
                        GIROTRON_HDC_IPC_RECALL_COMMIT, &payload);
    if (result != OK) {
        return result;
    }
    output_length = payload.total_length;
    result_similarity = payload.value;
    if (output_length == 0 ||
        output_length > GIROTRON_HDC_MAX_TEXT + 1 ||
        output_length > output_capacity) {
        cancel_request(service);
        return EPROTO;
    }
    memset(output, 0, GIROTRON_HDC_MAX_TEXT + 1);
    offset = 0;
    while (offset < output_length) {
        size_t remaining = output_length - offset;
        chunk_length = remaining < GIROTRON_HDC_IPC_CHUNK_SIZE ?
            remaining : GIROTRON_HDC_IPC_CHUNK_SIZE;
        memset(&payload, 0, sizeof(payload));
        payload.offset = (uint32_t)offset;
        payload.total_length = (uint32_t)output_length;
        result = send_request(service, GIROTRON_HDC_IPC_RECALL_RESULT,
                              &payload);
        if (result != OK) {
            cancel_request(service);
            return result;
        }
        if (payload.offset != offset ||
            payload.total_length != output_length ||
            payload.chunk_length != chunk_length) {
            cancel_request(service);
            return EPROTO;
        }
        memcpy(output + offset, payload.data, chunk_length);
        offset += chunk_length;
    }
    if (output[output_length - 1] != '\0' ||
        memchr(output, '\0', output_length - 1) != NULL) {
        return EPROTO;
    }
    *similarity = result_similarity;
    return OK;
}

int girotron_ipc_status(int *record_count)
{
    endpoint_t service;
    girotron_hdc_ipc_payload_t payload;
    int result;

    if (record_count == NULL) {
        return EINVAL;
    }
    result = find_service(&service);
    if (result != OK) {
        return result;
    }
    memset(&payload, 0, sizeof(payload));
    result = send_request(service, GIROTRON_HDC_IPC_STATUS, &payload);
    if (result == OK) {
        *record_count = payload.value;
    }
    return result;
}

int girotron_ipc_raw_status(girotron_hdc_status_t *status)
{
    endpoint_t service;
    girotron_hdc_ipc_payload_t payload;
    int result;

    if (status == NULL) {
        return EINVAL;
    }
    memset(status, 0, sizeof(*status));
    result = find_service(&service);
    if (result == ENOENT) {
        status->state = GIROTRON_HDC_STATE_ENDPOINT_ABSENT;
        status->error = result;
        return OK;
    }
    if (result != OK) {
        status->state = GIROTRON_HDC_STATE_IPC_FAILED;
        status->error = result;
        return OK;
    }
    memset(&payload, 0, sizeof(payload));
    result = send_request(service, GIROTRON_HDC_IPC_RAW_STATUS, &payload);
    if (result != OK) {
        status->state = GIROTRON_HDC_STATE_IPC_FAILED;
        status->error = result;
        return OK;
    }
    if ((payload.data[0] != '0' && payload.data[0] != '1') ||
        memchr(payload.data + 1, '\0', sizeof(payload.data) - 1) == NULL) {
        status->state = GIROTRON_HDC_STATE_IPC_FAILED;
        status->error = EPROTO;
        return OK;
    }
    memcpy(status->device_path, payload.data + 1,
           sizeof(payload.data) - 1);
    status->device_path[sizeof(status->device_path) - 1] = '\0';
    status->error = payload.value;
    status->formatted = payload.data[0] == '1';
    status->record_count = (int)payload.offset;
    status->region_start_lba = payload.total_length;
    status->region_sectors = payload.chunk_length;
    if (status->error != 0) {
        status->state = GIROTRON_HDC_STATE_DEVICE_ERROR;
    } else if (status->region_sectors == 0) {
        status->state = GIROTRON_HDC_STATE_IPC_FAILED;
        status->error = EPROTO;
    } else if (!status->formatted) {
        status->state = GIROTRON_HDC_STATE_NOT_FORMATTED;
    } else {
        status->state = GIROTRON_HDC_STATE_READY;
    }
    return OK;
}

int girotron_ipc_format(int *record_count)
{
    endpoint_t service;
    girotron_hdc_ipc_payload_t payload;
    int result;

    if (record_count == NULL) {
        return EINVAL;
    }
    result = find_service(&service);
    if (result != OK) {
        return result;
    }
    memset(&payload, 0, sizeof(payload));
    payload.value = GIROTRON_HDC_FORMAT_CONFIRMATION;
    result = send_request(service, GIROTRON_HDC_IPC_FORMAT_CONFIRM, &payload);
    if (result == OK) {
        *record_count = payload.offset;
    }
    return result;
}
