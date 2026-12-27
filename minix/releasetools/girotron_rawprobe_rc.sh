#!/bin/sh

if [ "$1" != start ] && [ "$1" != autoboot ]; then
    exit 0
fi
if [ ! -f /etc/girotron-rawprobe-test ]; then
    exit 0
fi

log=/var/run/girotron-rawprobe.log
lock=/var/run/girotron-rawprobe.lock
if ! : >"$log" 2>/dev/null; then
    printf '%s\n' "RAW_TEST: cannot create $log" >&2
    exit 1
fi
printf '%s\n' "RAW_TEST: running standalone raw probe after system startup" \
    >>"$log"
device=/dev/c0d1
partition_only=
if [ -f /etc/girotron-rawprobe-c0d0-test ]; then
    device=/dev/c0d0
    partition_only=--partition0-only
fi
if ! /bin/mkdir "$lock" 2>/dev/null; then
    printf '%s\n' "RAW_TEST: another probe invocation holds the lock" \
        >>"$log"
    exit 0
fi
trap '/bin/rmdir "$lock" 2>/dev/null || :' 0

{
    printf 'RAW_TEST: stat disk node node=%s\n' "$device"
    /usr/bin/girotron_rawprobe --stat-only "$device"
} >"$log" 2>&1

{
    procfs_available=1
    printf '%s\n' "RAW_TEST: ensuring procfs is available for ps"
    if /bin/service -c up /service/procfs; then
        printf '%s\n' "RAW_TEST: procfs service-up=ok"
    else
        procfs_status=$?
        if [ "$procfs_status" -eq 16 ]; then
            printf '%s\n' "RAW_TEST: procfs service already active"
        else
            printf 'RAW_TEST: procfs service-up=failed exit=%d\n' \
                "$procfs_status"
            procfs_available=0
        fi
    fi
    if [ "$procfs_available" -eq 1 ]; then
        if [ ! -d /proc ]; then
            if /bin/mkdir /proc; then
                printf '%s\n' "RAW_TEST: procfs mountpoint created"
            else
                mkdir_status=$?
                printf 'RAW_TEST: procfs mountpoint create failed exit=%d\n' \
                    "$mkdir_status"
                procfs_available=0
            fi
        fi
    fi
    if [ "$procfs_available" -eq 1 ]; then
        if /bin/mount -t procfs none /proc; then
            printf '%s\n' "RAW_TEST: procfs mount=ok"
        else
            mount_status=$?
            printf 'RAW_TEST: procfs mount=failed exit=%d\n' "$mount_status"
        fi
    fi
    printf '%s\n' "RAW_TEST: process snapshot before at_wini check"
    /usr/bin/ps -ax

    pci_available=1
    printf '%s\n' "RAW_TEST: ensuring PCI service is available"
    if /bin/service -c up /service/pci; then
        printf '%s\n' "RAW_TEST: pci service-up=ok"
    else
        pci_status=$?
        if [ "$pci_status" -eq 16 ]; then
            printf '%s\n' "RAW_TEST: pci service already active"
        else
            printf 'RAW_TEST: pci service-up=failed exit=%d\n' "$pci_status"
            pci_available=0
        fi
    fi

    if /usr/bin/ps -ax | /usr/bin/grep -q '[a]t_wini'; then
        printf '%s\n' "RAW_TEST: at_wini process=active before probe"
    elif [ "$pci_available" -eq 0 ]; then
        printf '%s\n' "RAW_TEST: at_wini start skipped; PCI unavailable"
    else
        printf '%s\n' "RAW_TEST: at_wini process=absent; requesting service up"
        if /bin/service -c up /service/at_wini -dev /dev/c0d0 \
                -label at_wini_0; then
            printf '%s\n' "RAW_TEST: at_wini service-up=ok"
        else
            service_status=$?
            printf 'RAW_TEST: at_wini service-up=failed exit=%d\n' \
                "$service_status"
        fi
    fi
    printf '%s\n' "RAW_TEST: process snapshot before device open"
    /usr/bin/ps -ax
    printf '%s\n' "RAW_TEST: node listing before device open"
    /bin/ls -l "$device" "${device}p0"
} >"$log" 2>&1

if [ -n "$partition_only" ]; then
    set -- "$partition_only" "$device"
else
    set -- "$device"
fi
if /usr/bin/dd if="$device" of=/dev/null bs=512 count=1 \
        >>"$log" 2>&1; then
    printf '%s\n' "RAW_TEST: dd-sector0-read=ok bytes=512 offset=0" \
        >>"$log"
else
    read_status=$?
    printf 'RAW_TEST: dd-sector0-read=failed exit=%d bytes=512 offset=0\n' \
        "$read_status" >>"$log"
    printf 'RAW_TEST: stopped-before-write stage=dd-sector0-read exit=%d\n' \
        "$read_status" >>"$log"
    exit 0
fi
if /usr/bin/grep -q 'MFS: block special safecopy failed' "$log"; then
    printf '%s\n' \
        "RAW_TEST: stopped-before-write reason=MFS-safecopy-failure" \
        >>"$log"
    exit 0
fi
if /usr/bin/girotron_rawprobe --read-mbr-only "$device" >>"$log" 2>&1; then
    printf '%s\n' \
        "RAW_TEST: aligned-pread-sector0=ok bytes=512 offset=0 alignment=512" \
        >>"$log"
else
    read_status=$?
    printf 'RAW_TEST: aligned-pread-sector0=failed exit=%d\n' \
        "$read_status" >>"$log"
    printf 'RAW_TEST: stopped-before-write stage=aligned-pread-sector0 exit=%d\n' \
        "$read_status" >>"$log"
    exit 0
fi
if /usr/bin/grep -q 'MFS: block special safecopy failed' "$log"; then
    printf '%s\n' \
        "RAW_TEST: stopped-before-write reason=MFS-safecopy-failure" \
        >>"$log"
    exit 0
fi
if /usr/bin/girotron_rawprobe "$@" >>"$log" 2>&1; then
    probe_status=0
else
    probe_status=$?
fi
if /usr/bin/grep -q 'MFS: block special safecopy failed' "$log"; then
    printf '%s\n' \
        "RAW_TEST: MFS-safecopy-failure-observed; inspect exact failing stage" \
        >>"$log"
fi
printf 'RAW_TEST: exit=%d\n' "$probe_status" >>"$log"
exit 0
