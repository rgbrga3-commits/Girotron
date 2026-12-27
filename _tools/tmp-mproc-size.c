/* Sonda de tamanho: usa o PROPRIO header do PM (servers/pm/mproc.h) para
 * obter sizeof(struct mproc) e sizeof*NR_PROCS tal como o PM em execucao. */
#include <minix/sysinfo.h>
#include <minix/ipc.h>   /* message */
/* O mproc.h espera o EXTERN definido pelo preambulo do servidor (pm.h). */
#define EXTERN
#include "mproc.h"

char probe_mproc[sizeof(struct mproc)];
char probe_total[sizeof(struct mproc) * NR_PROCS];

int probe_dummy(void)
{
    return (int)sizeof(probe_mproc) + (int)sizeof(probe_total);
}