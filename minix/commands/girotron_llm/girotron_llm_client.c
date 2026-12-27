/*
 * girotron_llm_client.c — cliente IPC para o serviço LLM
 * Usado pelo desktop GiroTron (janela Chat).
 */

#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <fcntl.h>

#include "girotron_llm.h"

#define FIFO_REQ  "/var/run/girotron-llm-req"
#define FIFO_RESP "/var/run/girotron-llm-resp"

int girotron_llm_query(const girotron_llm_request_t *req,
                       girotron_llm_response_t      *resp)
{
    /* Verificar endpoint */
    if (access(GIROTRON_LLM_ENDPOINT, F_OK) != 0) return ENOENT;

    /* 1. Enviar o pedido: abrir REQ, escrever e fechar ANTES de abrir RESP.
     *    (Se RESP for aberto antes do pedido, o servidor fica preso no read
     *     e o cliente preso no open(RESP) -- deadlock.) */
    int fd_req = open(FIFO_REQ, O_WRONLY);
    if (fd_req < 0) return errno;

    ssize_t nw = write(fd_req, req, sizeof *req);
    close(fd_req);
    if (nw != (ssize_t)sizeof *req) return EIO;

    /* 2. Ler a resposta. */
    int fd_resp = open(FIFO_RESP, O_RDONLY);
    if (fd_resp < 0) return errno;

    ssize_t nr = read(fd_resp, resp, sizeof *resp);
    close(fd_resp);
    if (nr != (ssize_t)sizeof *resp) return EIO;
    return resp->status;
}
