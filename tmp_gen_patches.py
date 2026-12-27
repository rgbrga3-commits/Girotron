import difflib

# 1. arch_smp.c
orig_path = '/root/minix-src/minix/kernel/arch/i386/arch_smp.c'
with open(orig_path, 'r') as f:
    orig_lines = f.readlines()

mod_lines = orig_lines[:]
# line 435 (1-based) -> index 434, insert after it
insert_idx = 434 + 1
mod_lines.insert(insert_idx, '\tbsp_cpu_id = 0; /* Ensure single-CPU BSP semantics */\n')

diff = list(difflib.unified_diff(orig_lines, mod_lines,
    fromfile='a/minix/kernel/arch/i386/arch_smp.c',
    tofile='b/minix/kernel/arch/i386/arch_smp.c',
    lineterm=''))
out1 = '/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/patches/minix-3.3.0-pae-bsp-cpuid-fix.patch'
with open(out1, 'w') as f:
    f.write('\n'.join(diff) + '\n')
print('Patch 1 written', out1)

# 2. clock.c
orig_path2 = '/root/minix-src/minix/kernel/clock.c'
with open(orig_path2, 'r') as f:
    orig_lines2 = f.readlines()

mod_lines2 = orig_lines2[:]
# line 98 (1-based) -> index 97, insert after it
printf_block = [
    '\t\tprintf("timer_tick: cpu=%d bsp=%d mono=%lu realtime=%lu\\n",\n',
    '\t\t\tcpuid, bsp_cpu_id, (unsigned long)monotonic,\n',
    '\t\t\t(unsigned long)realtime);\n',
]
insert_idx2 = 97 + 1
for i, line in enumerate(printf_block):
    mod_lines2.insert(insert_idx2 + i, line)

diff2 = list(difflib.unified_diff(orig_lines2, mod_lines2,
    fromfile='a/minix/kernel/clock.c',
    tofile='b/minix/kernel/clock.c',
    lineterm=''))
out2 = '/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/patches/minix-3.3.0-pae-clock-tick-instrumentation.patch'
with open(out2, 'w') as f:
    f.write('\n'.join(diff2) + '\n')
print('Patch 2 written', out2)
