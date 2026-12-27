#!/usr/bin/env python3
import socket, json, sys, time
sock_path = sys.argv[1] if len(sys.argv) > 1 else '/tmp/girotron-eolita-qmp.sock'
out = sys.argv[2] if len(sys.argv) > 1 else '/tmp/ahdiag4-ram.bin'
s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
s.settimeout(120)
s.connect(sock_path)
f = s.makefile('rwb', buffering=0)
def rd():
    return json.loads(f.readline().decode())
print(rd())
s.sendall((json.dumps({'execute': 'qmp_capabilities'}) + '\n').encode())
print(rd())
s.sendall((json.dumps({'execute': 'pmemsave', 'arguments': {'val': 0, 'size': 1073741824, 'filename': out}}) + '\n').encode())
print(rd())
s.close()
print('ok', out)
