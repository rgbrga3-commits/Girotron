import subprocess
import os

def make_patch(src_path, out_path, rel_path, insert_after_line_containing, inserted_lines):
    with open(src_path, 'r', newline='') as f:
        lines = f.readlines()
    # find insertion index
    idx = None
    for i, l in enumerate(lines):
        if insert_after_line_containing in l:
            idx = i
            break
    if idx is None:
        raise SystemExit('marker not found in ' + src_path)
    mod_lines = lines[:idx+1] + inserted_lines + lines[idx+1:]
    orig_tmp = '/tmp/orig_' + os.path.basename(rel_path)
    mod_tmp = '/tmp/mod_' + os.path.basename(rel_path)
    with open(orig_tmp, 'w', newline='') as f:
        f.writelines(lines)
    with open(mod_tmp, 'w', newline='') as f:
        f.writelines(mod_lines)
    p = subprocess.run(['diff', '-u', orig_tmp, mod_tmp], capture_output=True, text=True)
    diff = p.stdout.splitlines()
    # diff -u output starts with --- and +++
    # replace first two lines with desired headers
    if len(diff) < 2:
        raise SystemExit('output empty')
    diff[0] = '--- a/' + rel_path
    diff[1] = '+++ b/' + rel_path
    with open(out_path, 'w', newline='') as f:
        f.write('\n'.join(diff) + '\n')
    print('wrote', out_path)

base = '/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/patches'

make_patch(
    '/root/minix-src/minix/kernel/arch/i386/arch_smp.c',
    os.path.join(base, 'minix-3.3.0-pae-bsp-cpuid-fix.patch'),
    'minix/kernel/arch/i386/arch_smp.c',
    'smp_reinit_vars (); /* revert to a single proc system. */',
    ['\tbsp_cpu_id = 0; /* Ensure single-CPU BSP semantics */\n']
)

make_patch(
    '/root/minix-src/minix/kernel/clock.c',
    os.path.join(base, 'minix-3.3.0-pae-clock-tick-instrumentation.patch'),
    'minix/kernel/clock.c',
    'monotonic++;',
    ['\t\tprintf("timer_tick: cpu=%d bsp=%d mono=%lu realtime=%lu\\n",\n',
     '\t\t\tcpuid, bsp_cpu_id, (unsigned long)monotonic,\n',
     '\t\t\t(unsigned long)realtime);\n']
)
