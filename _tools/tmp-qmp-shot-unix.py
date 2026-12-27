#!/usr/bin/env python3
import socket, json, sys
sock_path = sys.argv[1] if len(sys.argv) > 1 else '/tmp/girotron-eolita-qmp.sock'
out = sys.argv[2] if len(sys.argv) > 2 else '/tmp/ahdiag5-shot.ppm'
s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM); s.settimeout(60); s.connect(sock_path)
f = s.makefile('rwb', buffering=0)
def rd():
    while True:
        line = f.readline()
        if not line: raise SystemExit('QMP fechou')
        obj = json.loads(line.decode())
        if 'event' not in obj: return obj
        print('evento', obj.get('event'))
def cmd(o):
    f.write((json.dumps(o) + '\n').encode()); print(rd())
print(rd())
cmd({'execute': 'qmp_capabilities'})
cmd({'execute': 'query-status'})
cmd({'execute': 'screendump', 'arguments': {'filename': out}})
print('ok', out)
