import io
P='/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/commands/girotron/girotron_desktop.c'
s=io.open(P,encoding='utf-8',errors='surrogateescape').read()
s2=s.replace('Shell colorida','Shell').replace('SHELL COLORIDA','SHELL').replace('shell colorida','shell')
io.open(P,'w',encoding='utf-8',errors='surrogateescape',newline='').write(s2)
print('colorida antes:', s.lower().count('colorida'), 'depois:', s2.lower().count('colorida'))
print('Shell CMD:', s2.count('Shell CMD'), 'intercept:', s2.count('shell_pty_intercept'))
