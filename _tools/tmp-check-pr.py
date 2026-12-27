#!/usr/bin/env python3
import subprocess, os
B='/root/obj.i386/destdir.i386/usr/bin/girotron'
T='/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/downloads/girotron-15b-llama2-final-menu7-model.img'
st=os.stat(B); print('bin', st.st_size, 'bytes')
print(subprocess.run(['sha256sum',B],capture_output=True,text=True).stdout.strip())
out=subprocess.run(['strings',B],capture_output=True,text=True).stdout
for s in ['draw_taskbar','flush_framebuffer_region','partial_window',
          'Shell CMD','F12 panico','nao conheco o comando','reboot forcado']:
    print('%-28s %d' % (s, out.count(s)))
print(subprocess.run(['sha256sum',T],capture_output=True,text=True).stdout.strip())
