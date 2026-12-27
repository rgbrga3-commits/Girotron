#define _MINIX_SYSTEM
#define _SYSTEM

#include <minix/ds.h>
#include <minix/girotron_hdc.h>
#include <minix/girotron_ipc.h>
#include <minix/ipc.h>
#include <minix/safecopies.h>

#include <errno.h>
#include <stdio.h>
#include <string.h>

static int find_service(endpoint_t *service)
{
    return ds_retrieve_label_endpt(GIROTRON_HDC_SERVICE_LABEL, service);
}

static int send_request(endpoint_t service, message *request)
{
    return ipc_sendrec(service, request);
}

static int make_grant(endpoint_t service, const void *buffer, size_t length,
                      int access, cp_grant_id_t *grant)
{
    *grant = cpf_grant_direct(service, (vir_bytes)buffer, length, access);
    if (!GRANT_VALID(*grant)) {
        return errno != 0 ? errno : ENOMEM;
    }
    return OK;
}

static int revoke_grant(cp_grant_id_t grant, int result)
{
    int revoke_result;
    if (!GRANT_VALID(grant)) {
        return result;
    }
    revoke_result = cpf_revoke(grant);
    if (revoke_result != OK) {
        fprintf(stderr, "girotron IPC: cannot revoke grant %d: %d\n",
                grant, revoke_result);
        if (result == OK) {
            return revoke_result;
        }
    }
    return result;
}

int girotron_ipc_learn(const char *text, size_t length, int *record_count)
{
    message request;
    endpoint_t service;
    cp_grant_id_t grant = GRANT_INVALID;
    int result;

    if (text == NULL || record_count == NULL || length == 0 ||
        length > GIROTRON_HDC_MAX_TEXT) {
        return EINVAL;
    }
    result = find_service(&service);
    if (result != OK) {
        return result;
    }
    result = make_grant(service, text, length + 1, CPF_READ, &grant);
    if (result != OK) {
        return result;
    }
    memset(&request, 0, sizeof(request));
    request.m_type = GIROTRON_HDC_IPC_LEARN;
    request.m1_i1 = grant;
    request.m1_i2 = (int)length + 1;
    result = send_request(service, &request);
    if (result == OK) {
        result = request.m_type;
        if (result == OK) {
            *record_count = request.m1_i1;
        }
    }
    return revoke_grant(grant, result);
}

int girotron_ipc_recall(const char *query, size_t length, char *output,
                        size_t output_capacity, int *similarity)
{
    message request;
    endpoint_t service;
    cp_grant_id_t input_grant = GRANT_INVALID;
    cp_grant_id_t output_grant = GRANT_INVALID;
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
    result = make_grant(service, query, length + 1, CPF_READ, &input_grant);
    if (result != OK) {
        return result;
    }
    result = make_grant(service, output, GIROTRON_HDC_MAX_TEXT + 1,
                        CPF_WRITE,
                        &output_grant);
    if (result != OK) {
        return revoke_grant(input_grant, result);
    }
    memset(output, 0, GIROTRON_HDC_MAX_TEXT + 1);
    memset(&request, 0, sizeof(request));
    request.m_type = GIROTRON_HDC_IPC_RECALL;
    request.m1_i1 = input_grant;
    request.m1_i2 = (int)length + 1;
    request.m1_i3 = output_grant;
    request.m2_i1 = GIROTRON_HDC_MAX_TEXT + 1;
    result = send_request(service, &request);
    if (result == OK) {
        result = request.m_type;
        if (result == OK) {
            *similarity = request.m1_i1;
        }
    }
    result = revoke_grant(output_grant, result);
    return revoke_grant(input_grant, result);
}

int girotron_ipc_status(int *record_count)
{
    message request;
    endpoint_t service;
    int result;

    if (record_count == NULL) {
        return EINVAL;
    }
    result = find_service(&service);
    if (result != OK) {
        return result;
    }
    memset(&request, 0, sizeof(request));
    request.m_type = GIROTRON_HDC_IPC_STATUS;
    result = send_request(service, &request);
    if (result == OK) {
        result = request.m_type;
        if (result == OK) {
            *record_count = request.m1_i1;
        }
    }
    return result;
}
