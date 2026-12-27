#include <stdio.h>

int main(void)
{
    const char *line =
        "0 U 5 init R 0 10 100 50 7 1234 5678 1024 512 256 - 1 0 0 0 - 0 0";
    int ver, endpoint, blocked, prio;
    char type, state, pstate = '-', fstate = '-';
    unsigned long utime = 0, stime = 0, cyc_hi = 0, cyc_lo = 0;
    unsigned long total = 0, common = 0, shared = 0;
    int ppid = 0, ruid = 0, euid = 0, pgrp = 0, ftask = 0, dev = 0;
    char name[64];
    int n;

    n = sscanf(line,
        "%d %c %d %63s %c %d %d %lu %lu %lu %lu %lu %lu %lu %c %d %d %d %d %c %d %d",
        &ver, &type, &endpoint, name, &state, &blocked, &prio,
        &utime, &stime, &cyc_hi, &cyc_lo, &total, &common, &shared,
        &pstate, &ppid, &ruid, &euid, &pgrp, &fstate, &ftask, &dev);
    printf("n=%d ver=%d type=%c ep=%d name=%s state=%c blocked=%d prio=%d\n",
        n, ver, type, endpoint, name, state, blocked, prio);
    printf("utime=%lu stime=%lu total=%lu common=%lu shared=%lu ppid=%d\n",
        utime, stime, total, common, shared, ppid);
    return 0;
}