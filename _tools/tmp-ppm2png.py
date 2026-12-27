#!/usr/bin/env python3
import sys, struct, zlib
ppm = sys.argv[1]; png = sys.argv[2]
d = open(ppm, 'rb').read()
parts = d.split(b'\n', 3)
magic, dims, maxv = parts[0].decode(), parts[1].split(), parts[2].split()
W, H = int(dims[0]), int(dims[1])
rgb = parts[3]
print(magic, W, H, maxv, len(rgb))
raw = b''
stride = W * 3
for y in range(H):
    raw += b'\x00' + rgb[y*stride:(y+1)*stride]
def chunk(t, data):
    c = t + data
    return struct.pack('>I', len(data)) + c + struct.pack('>I', zlib.crc32(c) & 0xffffffff)
ihdr = struct.pack('>IIBBBBB', W, H, 8, 2, 0, 0, 0)
out = b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', ihdr) + chunk(b'IDAT', zlib.compress(raw)) + chunk(b'IEND', b'')
open(png, 'wb').write(out)
print('written', png, len(out))
