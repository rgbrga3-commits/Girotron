#!/usr/bin/env python3
import json, socket, sys, time
sock_path = sys.argv[1]
prefix = sys.argv[2] if len(sys.argv) > 2 else '/tmp/hdk'
steps = sys.argv[3].split(',') if len(sys.argv) > 3 else ['tab']
s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
s.settimeout(30)
s.connect(sock_path)
f = s.makefile('rwb', buffering=0)
def rd():
    while True:
        line = f.readline()
        if not line:
            raise SystemExit('QMP fechou')
        obj = json.loads(line.decode())
        if 'event' not in obj:
            return obj
def cmd(o):
    f.write((json.dumps(o) + '\n').encode())
    return rd()
print(rd())
cmd({'execute': 'qmp_capabilities'})
def key(name, down):
    return cmd({'execute': 'input-send-event', 'arguments': {'events': [
        {'type': 'key', 'data': {'down': down, 'key': {'type': 'qcode', 'data': name}}}]}})
for i, step in enumerate(steps, 1):
    names = [p for p in step.split('+') if p]
    for n in names:
        key(n, True)
    for n in reversed(names):
        key(n, False)
    time.sleep(1.3)
    out = '%s-%d.ppm' % (prefix, i)
    print('shot', cmd({'execute': 'screendump', 'arguments': {'filename': out}}), out)
s.close()