#define _SYSTEM

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include <lib.h>
#include <minix/girotron_hdc.h>
#include <minix/girotron_ipc.h>
#include <minix/endpoint.h>
#include <minix/sef.h>
#include <minix/syslib.h>
#include <minix/sysutil.h>
#include <sys/stat.h>

#include "raw_device.h"

#define MAX_CLIENTS 16
#define CLIENT_TIMEOUT_SECONDS 120

typedef enum {
    CLIENT_UNUSED,
    CLIENT_LEARN,
    CLIENT_RECALL,
    CLIENT_RECALL_RESULT
} girotron_client_mode_t;

typedef struct {
    endpoint_t endpoint;
    girotron_client_mode_t mode;
    size_t input_length;
    size_t input_received;
    size_t output_length;
    size_t output_sent;
    int similarity;
    time_t last_activity;
    char input[GIROTRON_HDC_MAX_TEXT + 1];
    char output[GIROTRON_HDC_MAX_TEXT + 1];
} girotron_client_t;

typedef char girotron_payload_size_check[
    sizeof(girotron_hdc_ipc_payload_t) ==
            sizeof(((message *)0)->m_m10) ? 1 : -1];

static girotron_hdc_store_t store;
static girotron_hdc_raw_device_t raw_device = { .fd = -1 };
static char raw_device_path[PATH_MAX];
static girotron_client_t clients[MAX_CLIENTS];
static int raw_device_error;
static uint64_t raw_image_sectors;

static int publish_raw_formatted_marker(void)
{
    static const char marker_path[] =
        "/var/run/girotron-hdc-formatted";
    static const char temporary_path[] =
        "/var/run/girotron-hdc-formatted.tmp";
    static const char content[] = "raw-formatted-v1\n";
    int descriptor;
    int result = 0;
    size_t written = 0;

    descriptor = open(temporary_path,
        O_WRONLY | O_CREAT | O_TRUNC, S_IRUSR | S_IWUSR |
        S_IRGRP | S_IROTH);
    if (descriptor < 0)
        return errno != 0 ? errno : EIO;
    while (written < sizeof(content) - 1) {
        ssize_t bytes = write(descriptor, content + written,
            sizeof(content) - 1 - written);
        if (bytes < 0 && errno == EINTR)
            continue;
        if (bytes <= 0) {
            result = bytes == 0 ? EIO : errno;
            break;
        }
        written += (size_t)bytes;
    }
    if (close(descriptor) != 0 && result == 0)
        result = errno != 0 ? errno : EIO;
    if (result == 0 && rename(temporary_path, marker_path) != 0)
        result = errno != 0 ? errno : EIO;
    if (result != 0)
        unlink(temporary_path);
    return result;
}

static void publish_storage_status(const char *state, int error)
{
    static const char status_path[] = "/var/run/girotron-hdc.status";
    static const char temporary_path[] =
        "/var/run/girotron-hdc.status.tmp";
    char content[96];
    int descriptor;
    int result = 0;
    int length;
    size_t written = 0;

    if (error != 0) {
        length = snprintf(content, sizeof(content),
            "indisponivel (errno %d)\n", error);
    } else {
        length = snprintf(content, sizeof(content), "%s\n", state);
    }
    if (length < 0 || (size_t)length >= sizeof(content)) {
        fprintf(stderr, "girotron-hdc: cannot format desktop status\n");
        return;
    }
    descriptor = open(temporary_path,
        O_WRONLY | O_CREAT | O_TRUNC, S_IRUSR | S_IWUSR |
        S_IRGRP | S_IROTH);
    if (descriptor < 0) {
        fprintf(stderr, "girotron-hdc: cannot open status file %s: "
            "%s (%d)\n", temporary_path, strerror(errno), errno);
        return;
    }
    while (written < (size_t)length) {
        ssize_t bytes = write(descriptor, content + written,
            (size_t)length - written);
        if (bytes < 0 && errno == EINTR)
            continue;
        if (bytes <= 0) {
            result = bytes == 0 ? EIO : errno;
            break;
        }
        written += (size_t)bytes;
    }
    if (close(descriptor) != 0 && result == 0)
        result = errno != 0 ? errno : EIO;
    if (result == 0 && rename(temporary_path, status_path) != 0)
        result = errno != 0 ? errno : EIO;
    if (result != 0) {
        fprintf(stderr, "girotron-hdc: cannot publish status file %s: "
            "%s (%d)\n", status_path, strerror(result), result);
        unlink(temporary_path);
    }
}

static void redirect_stderr_to_log(void)
{
    int descriptor = open("/var/run/girotron-hdc.log",
        O_WRONLY | O_CREAT | O_APPEND, S_IRUSR | S_IWUSR | S_IRGRP | S_IROTH);

    if (descriptor < 0) {
        fprintf(stderr, "girotron-hdc: cannot open diagnostic log: "
                "%s (%d)\n", strerror(errno), errno);
        return;
    }
    if (dup2(descriptor, STDERR_FILENO) < 0) {
        int error = errno;
        close(descriptor);
        fprintf(stderr, "girotron-hdc: cannot redirect stderr to log: "
                "%s (%d)\n", strerror(error), error);
        return;
    }
    close(descriptor);
    setvbuf(stderr, NULL, _IOLBF, 0);
}

static int read_optional_sector_count(const char *key, uint64_t *sectors)
{
    char value[32];
    char *end;
    unsigned long long parsed;
    int result;

    result = env_get_param(key, value, sizeof(value));
    if (result == ESRCH) {
        *sectors = 0;
        return OK;
    }
    if (result != OK || value[0] < '0' || value[0] > '9') {
        return result != OK ? result : EINVAL;
    }
    errno = 0;
    parsed = strtoull(value, &end, 10);
    if (errno == ERANGE || end == value || *end != '\0' || parsed == 0) {
        return EINVAL;
    }
    *sectors = (uint64_t)parsed;
    return OK;
}

static void release_client(girotron_client_t *client)
{
    memset(client, 0, sizeof(*client));
}

static void expire_clients(void)
{
    time_t now = time(NULL);
    size_t i;

    if (now == (time_t)-1) {
        return;
    }
    for (i = 0; i < MAX_CLIENTS; i++) {
        if (clients[i].mode != CLIENT_UNUSED &&
            clients[i].last_activity != (time_t)-1 &&
            now >= clients[i].last_activity &&
            now - clients[i].last_activity > CLIENT_TIMEOUT_SECONDS) {
            release_client(&clients[i]);
        }
    }
}

static girotron_client_t *find_client(endpoint_t endpoint)
{
    size_t i;

    expire_clients();
    for (i = 0; i < MAX_CLIENTS; i++) {
        if (clients[i].mode != CLIENT_UNUSED &&
            clients[i].endpoint == endpoint) {
            return &clients[i];
        }
    }
    return NULL;
}

static girotron_client_t *begin_client(endpoint_t endpoint,
                                       girotron_client_mode_t mode,
                                       size_t input_length)
{
    girotron_client_t *client = find_client(endpoint);
    size_t i;

    if (client == NULL) {
        for (i = 0; i < MAX_CLIENTS; i++) {
            if (clients[i].mode == CLIENT_UNUSED) {
                client = &clients[i];
                break;
            }
        }
    }
    if (client == NULL) {
        return NULL;
    }
    memset(client, 0, sizeof(*client));
    client->endpoint = endpoint;
    client->mode = mode;
    client->input_length = input_length;
    client->last_activity = time(NULL);
    return client;
}

static void get_payload(const message *source,
                        girotron_hdc_ipc_payload_t *payload)
{
    memcpy(payload, &source->m_m10, sizeof(*payload));
}

static void set_payload(message *destination,
                        const girotron_hdc_ipc_payload_t *payload)
{
    memcpy(&destination->m_m10, payload, sizeof(*payload));
}

static int publish_endpoint_file(void)
{
    FILE *file;
    int result = 0;
    int descriptor;

    file = fopen(GIROTRON_HDC_ENDPOINT_FILE, "w");
    if (file == NULL) {
        return errno != 0 ? errno : EIO;
    }
    descriptor = fileno(file);
    if (fchmod(descriptor, S_IRUSR | S_IWUSR | S_IRGRP | S_IROTH) != 0) {
        result = errno != 0 ? errno : EIO;
    }
    if (result == 0 &&
        fprintf(file, "%d\n", (int)sef_self()) < 0) {
        result = errno != 0 ? errno : EIO;
    }
    if (result == 0 && fflush(file) != 0) {
        result = errno != 0 ? errno : EIO;
    }
    if (result == 0 && fsync(descriptor) != 0) {
        result = errno != 0 ? errno : EIO;
    }
    if (fclose(file) != 0 && result == 0) {
        result = errno != 0 ? errno : EIO;
    }
    return result;
}

static int initialize_service(int type, sef_init_info_t *info)
{
    const char *failure_stage = NULL;
    uint64_t required_sectors;
    uint64_t capacity_difference;
    int result;
    (void)type;
    (void)info;

    result = publish_endpoint_file();
    if (result != 0) {
        fprintf(stderr, "girotron-hdc: cannot publish endpoint file %s: "
                "%s (%d)\n", GIROTRON_HDC_ENDPOINT_FILE,
                strerror(result), result);
        publish_storage_status("indisponivel", result);
        return result;
    }
    publish_storage_status("iniciando", 0);
    fprintf(stderr,
        "GIROTRON_HDC: SERVICE_INIT endpoint=%d device=%s "
        "expected_image_sectors=%llu\n",
        (int)sef_self(), raw_device_path[0] != '\0' ?
            raw_device_path : "(unconfigured)",
        (unsigned long long)raw_image_sectors);
    if (store.records != NULL) {
        girotron_hdc_store_destroy(&store);
    }
    girotron_hdc_raw_device_close(&raw_device);
    raw_device_error = 0;
    result = girotron_hdc_raw_device_open_diagnostic(raw_device_path,
        &raw_device, &failure_stage);
    if (result != 0) {
        raw_device_error = result;
        fprintf(stderr,
            "GIROTRON_HDC: RAW_OPEN_FAILED device=%s stage=%s "
            "errno=%d (%s); service remains available\n",
            raw_device_path[0] != '\0' ? raw_device_path : "(unconfigured)",
            failure_stage != NULL ? failure_stage : "unknown",
            result, strerror(result));
        publish_storage_status("indisponivel", result);
        girotron_hdc_raw_device_close(&raw_device);
        return OK;
    }
    fprintf(stderr,
        "GIROTRON_HDC: RAW_OPEN_OK device=%s disk_sectors=%llu "
        "cylinder_sectors=%llu partition_node=%d start_lba=%llu "
        "region_sectors=%llu\n",
        raw_device_path,
        (unsigned long long)raw_device.disk_sectors,
        (unsigned long long)raw_device.cylinder_sectors,
        raw_device.partition_node,
        (unsigned long long)raw_device.region.start_lba,
        (unsigned long long)raw_device.region.sectors);
    if (raw_image_sectors != 0) {
        required_sectors = raw_device.region.start_lba +
            raw_device.region.sectors;
        result = girotron_hdc_region_validate_capacity(
            raw_device.disk_sectors, raw_image_sectors, required_sectors,
            raw_device.cylinder_sectors, &capacity_difference);
        if (result != 0) {
            raw_device_error = result;
            fprintf(stderr, "girotron-hdc: geometry rejected on %s: "
                    "driver_sectors=%llu image_sectors=%llu "
                    "cylinder_sectors=%llu required_sectors=%llu "
                    "errno=%d\n", raw_device_path,
                    (unsigned long long)raw_device.disk_sectors,
                    (unsigned long long)raw_image_sectors,
                    (unsigned long long)raw_device.cylinder_sectors,
                    (unsigned long long)required_sectors, result);
            publish_storage_status("indisponivel", result);
            girotron_hdc_raw_device_close(&raw_device);
            return OK;
        }
        if (capacity_difference != 0) {
            fprintf(stderr, "girotron-hdc: WARN geometry "
                    "driver_sectors=%llu image_sectors=%llu difference=%llu "
                    "cylinder_sectors=%llu\n",
                    (unsigned long long)raw_device.disk_sectors,
                    (unsigned long long)raw_image_sectors,
                    (unsigned long long)capacity_difference,
                    (unsigned long long)raw_device.cylinder_sectors);
        }
    }
    result = girotron_hdc_store_init_raw(&store, &raw_device.device);
    if (result != 0) {
        raw_device_error = result;
        fprintf(stderr, "girotron-hdc: cannot replay raw journal on %s: "
                "%s (%d); service remains available\n", raw_device_path,
                strerror(result), result);
        publish_storage_status("indisponivel", result);
        girotron_hdc_raw_device_close(&raw_device);
        return OK;
    } else if (!store.raw_formatted) {
        fprintf(stderr, "girotron-hdc: raw region on %s is not formatted; "
                "desktop confirmation is required\n", raw_device_path);
    } else {
        result = publish_raw_formatted_marker();
        if (result != OK) {
            fprintf(stderr, "girotron-hdc: cannot publish raw-format marker: "
                "%s (%d); USB boot logging remains disabled\n",
                strerror(result), result);
        } else {
            fprintf(stderr, "GIROTRON_HDC: RAW_FORMAT_READY\n");
        }
    }
    publish_storage_status("ativo", 0);
    return OK;
}

static int receive_chunk(girotron_client_t *client,
                        const girotron_hdc_ipc_payload_t *payload)
{
    size_t remaining;
    size_t expected;

    if (client == NULL ||
        (client->mode != CLIENT_LEARN && client->mode != CLIENT_RECALL) ||
        payload->total_length != client->input_length ||
        payload->offset != client->input_received ||
        client->input_received >= client->input_length) {
        return EINVAL;
    }
    remaining = client->input_length - client->input_received;
    expected = remaining < GIROTRON_HDC_IPC_CHUNK_SIZE ?
        remaining : GIROTRON_HDC_IPC_CHUNK_SIZE;
    if (payload->chunk_length != expected) {
        return EINVAL;
    }
    memcpy(client->input + client->input_received, payload->data, expected);
    client->input_received += expected;
    client->last_activity = time(NULL);
    return OK;
}

static int handle_request(const message *request, message *reply)
{
    girotron_hdc_ipc_payload_t payload;
    girotron_client_t *client;
    size_t remaining;
    size_t chunk_length;
    int result;

    *reply = *request;
    get_payload(request, &payload);
    switch (request->m_type) {
    case GIROTRON_HDC_IPC_LEARN_BEGIN:
    case GIROTRON_HDC_IPC_LEARN_DATA:
    case GIROTRON_HDC_IPC_LEARN_COMMIT:
    case GIROTRON_HDC_IPC_RECALL_BEGIN:
    case GIROTRON_HDC_IPC_RECALL_DATA:
    case GIROTRON_HDC_IPC_RECALL_COMMIT:
    case GIROTRON_HDC_IPC_RECALL_RESULT:
    case GIROTRON_HDC_IPC_STATUS:
    case GIROTRON_HDC_IPC_FORMAT_CONFIRM:
        if (raw_device_error != 0) {
            if (request->m_type == GIROTRON_HDC_IPC_FORMAT_CONFIRM) {
                fprintf(stderr,
                    "GIROTRON_HDC: FORMAT_REJECTED reason=raw-unavailable "
                    "errno=%d\n", raw_device_error);
            }
            return raw_device_error;
        }
        if (store.records == NULL) {
            if (request->m_type == GIROTRON_HDC_IPC_FORMAT_CONFIRM) {
                fprintf(stderr,
                    "GIROTRON_HDC: FORMAT_REJECTED "
                    "reason=store-unavailable errno=%d\n", EIO);
            }
            return EIO;
        }
        break;
    default:
        break;
    }
    switch (request->m_type) {
    case GIROTRON_HDC_IPC_LEARN_BEGIN:
    case GIROTRON_HDC_IPC_RECALL_BEGIN:
        if (payload.total_length == 0 ||
            payload.total_length > GIROTRON_HDC_MAX_TEXT) {
            return EINVAL;
        }
        client = begin_client(
            request->m_source,
            request->m_type == GIROTRON_HDC_IPC_LEARN_BEGIN ?
                CLIENT_LEARN : CLIENT_RECALL,
            (size_t)payload.total_length);
        return client != NULL ? OK : ENOSPC;
    case GIROTRON_HDC_IPC_LEARN_DATA:
    case GIROTRON_HDC_IPC_RECALL_DATA:
        client = find_client(request->m_source);
        if (client == NULL ||
            (request->m_type == GIROTRON_HDC_IPC_LEARN_DATA &&
             client->mode != CLIENT_LEARN) ||
            (request->m_type == GIROTRON_HDC_IPC_RECALL_DATA &&
             client->mode != CLIENT_RECALL)) {
            return EINVAL;
        }
        return receive_chunk(client, &payload);
    case GIROTRON_HDC_IPC_LEARN_COMMIT:
        client = find_client(request->m_source);
        if (client == NULL || client->mode != CLIENT_LEARN ||
            client->input_received != client->input_length) {
            return EINVAL;
        }
        result = girotron_hdc_store_learn(
            &store, client->input, client->input_length);
        if (result == OK) {
            payload.value = (int32_t)store.count;
            set_payload(reply, &payload);
        }
        release_client(client);
        return result;
    case GIROTRON_HDC_IPC_RECALL_COMMIT:
        client = find_client(request->m_source);
        if (client == NULL || client->mode != CLIENT_RECALL ||
            client->input_received != client->input_length) {
            return EINVAL;
        }
        result = girotron_hdc_store_recall(
            &store, client->input, client->input_length, client->output,
            sizeof(client->output), &client->similarity);
        if (result != OK) {
            release_client(client);
            return result;
        }
        client->mode = CLIENT_RECALL_RESULT;
        client->output_length = strlen(client->output) + 1;
        client->output_sent = 0;
        client->last_activity = time(NULL);
        payload.offset = 0;
        payload.total_length = (uint32_t)client->output_length;
        payload.chunk_length = 0;
        payload.value = client->similarity;
        set_payload(reply, &payload);
        return OK;
    case GIROTRON_HDC_IPC_RECALL_RESULT:
        client = find_client(request->m_source);
        if (client == NULL || client->mode != CLIENT_RECALL_RESULT ||
            payload.offset != client->output_sent ||
            payload.total_length != client->output_length ||
            client->output_sent >= client->output_length) {
            return EINVAL;
        }
        remaining = client->output_length - client->output_sent;
        chunk_length = remaining < GIROTRON_HDC_IPC_CHUNK_SIZE ?
            remaining : GIROTRON_HDC_IPC_CHUNK_SIZE;
        payload.offset = (uint32_t)client->output_sent;
        payload.chunk_length = (uint32_t)chunk_length;
        payload.value = client->similarity;
        memcpy(payload.data, client->output + client->output_sent,
               chunk_length);
        client->output_sent += chunk_length;
        client->last_activity = time(NULL);
        set_payload(reply, &payload);
        if (client->output_sent == client->output_length) {
            release_client(client);
        }
        return OK;
    case GIROTRON_HDC_IPC_CANCEL:
        client = find_client(request->m_source);
        if (client != NULL) {
            release_client(client);
        }
        return OK;
    case GIROTRON_HDC_IPC_STATUS:
        memset(&payload, 0, sizeof(payload));
        payload.value = (int32_t)store.count;
        set_payload(reply, &payload);
        return OK;
    case GIROTRON_HDC_IPC_RAW_STATUS:
        memset(&payload, 0, sizeof(payload));
        payload.value = raw_device_error != 0 ? raw_device_error :
            (store.journal_failed ? EIO : 0);
        if (payload.value == 0) {
            payload.offset = (uint32_t)store.count;
            payload.total_length = (uint32_t)raw_device.region.start_lba;
            payload.chunk_length = (uint32_t)raw_device.region.sectors;
        }
        payload.data[0] = payload.value == 0 && store.raw_formatted ?
            '1' : '0';
        if (snprintf(payload.data + 1, sizeof(payload.data) - 1, "%s",
                     raw_device_path) >=
            (int)(sizeof(payload.data) - 1)) {
            return EOVERFLOW;
        }
        set_payload(reply, &payload);
        return OK;
    case GIROTRON_HDC_IPC_FORMAT_CONFIRM:
        if (payload.value != GIROTRON_HDC_FORMAT_CONFIRMATION) {
            fprintf(stderr,
                "GIROTRON_HDC: FORMAT_REJECTED "
                "reason=confirmation-token errno=%d\n", EACCES);
            return EACCES;
        }
        if (store.raw_formatted) {
            fprintf(stderr,
                "GIROTRON_HDC: FORMAT_REJECTED reason=already-formatted "
                "errno=%d\n", EALREADY);
            return EALREADY;
        }
        fprintf(stderr,
            "GIROTRON_HDC: FORMAT_BEGIN device=%s start_lba=%llu "
            "region_sectors=%llu\n",
            raw_device_path,
            (unsigned long long)raw_device.region.start_lba,
            (unsigned long long)raw_device.region.sectors);
        result = girotron_hdc_store_format_raw(&store);
        if (result == OK) {
            int marker_result = publish_raw_formatted_marker();

            memset(&payload, 0, sizeof(payload));
            payload.offset = (uint32_t)store.count;
            set_payload(reply, &payload);
            fprintf(stderr,
                "GIROTRON_HDC: FORMAT_COMPLETE device=%s records=%lu\n",
                raw_device_path, (unsigned long)store.count);
            if (marker_result != OK) {
                fprintf(stderr,
                    "girotron-hdc: cannot publish raw-format marker: "
                    "%s (%d); USB boot logging remains disabled\n",
                    strerror(marker_result), marker_result);
            } else {
                fprintf(stderr, "GIROTRON_HDC: RAW_FORMAT_READY\n");
            }
        } else {
            fprintf(stderr,
                "GIROTRON_HDC: FORMAT_FAILED device=%s errno=%d (%s)\n",
                raw_device_path, result, strerror(result));
        }
        return result;
    default:
        return ENOSYS;
    }
}

int main(int argc, char **argv)
{
    message request;
    message reply;
    int ipc_status;
    int result;

    redirect_stderr_to_log();
    env_setargs(argc, argv);
    result = env_get_param("GIROTRON_HDC_RAW_DEVICE", raw_device_path,
                           (int)sizeof(raw_device_path));
    if (result == ESRCH) {
        raw_device_path[0] = '\0';
        fprintf(stderr, "girotron-hdc: no raw device configured; "
                "service will remain unavailable\n");
    } else if (result != OK) {
        fprintf(stderr, "girotron-hdc: cannot read raw device parameter: %d\n",
                result);
        return result;
    }
    result = read_optional_sector_count("GIROTRON_HDC_RAW_IMAGE_SECTORS",
                                       &raw_image_sectors);
    if (result != OK) {
        fprintf(stderr, "girotron-hdc: invalid expected image capacity: "
                "%s (%d)\n", strerror(result), result);
        return result;
    }

    sef_setcb_init_fresh(initialize_service);
    sef_setcb_init_restart(initialize_service);
    sef_startup();

    for (;;) {
        result = sef_receive_status(ANY, &request, &ipc_status);
        if (result != OK) {
            fprintf(stderr, "girotron-hdc: receive failed: %d\n", result);
            girotron_hdc_store_destroy(&store);
            girotron_hdc_raw_device_close(&raw_device);
            return result;
        }
        if (is_ipc_notify(ipc_status)) {
            continue;
        }
        result = handle_request(&request, &reply);
        reply.m_type = result;
        result = ipc_send(request.m_source, &reply);
        if (result != OK) {
            fprintf(stderr, "girotron-hdc: reply to %d failed: %d\n",
                    request.m_source, result);
        }
    }
}
