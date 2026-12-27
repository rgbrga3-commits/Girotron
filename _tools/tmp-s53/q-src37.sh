#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix || exit 1
echo '== exit( em rtl8169.c =='
grep -n 'exit(\|abort(' drivers/net/rtl8169/rtl8169.c | head
echo '== exit( em inet =='
grep -rn 'exit(\|abort(' net/inet/inet.c | head
echo '== ip_panic / panic definicao em inet =='
grep -rn 'define ip_panic\|define panic\|void panic' net/inet/*.c net/inet/generic/*.h include/minix/*.h 2>/dev/null | head
echo '== panic em libsys? =='
grep -rn 'void panic' lib/libsys/*.c lib/libminixfs/*.c 2>/dev/null | head -5