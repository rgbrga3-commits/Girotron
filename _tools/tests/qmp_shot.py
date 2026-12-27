import json
import socket
import sys
import time

port = int(sys.argv[1])
out = sys.argv[2]

sock = socket.create_connection(("127.0.0.1", port), timeout=20)
stream = sock.makefile("rwb")


def read_message():
    while True:
        line = stream.readline()
        if not line:
            return None
        try:
            return json.loads(line)
        except ValueError:
            continue


read_message()
stream.write(json.dumps({"execute": "qmp_capabilities"}).encode() + b"\n")
stream.flush()
read_message()

stream.write(json.dumps({
    "execute": "screendump",
    "arguments": {"filename": out, "format": "png"},
}).encode() + b"\n")
stream.flush()
print(read_message())
time.sleep(1)
print("screendump escrito em", out)