#!/usr/bin/env python3
import struct, sys
path = sys.argv[1] if len(sys.argv) > 1 else '/tmp/girotron-hd-ps1ps2.img'
d = open(path, 'rb').read(512)
print('MBR assinatura:', hex(d[510]), hex(d[511]))
for i in range(4):
    e = d[446 + i*16:446 + (i+1)*16]
    boot, typ = e[0], e[4]
    lba, sec = struct.unpack_from('<II', e, 8)
    print('p%d boot=%02x tipo=%02x lba=%d setores=%d' % (i, boot, typ, lba, sec))
    if sec and lba:
        f = open(path, 'rb'); f.seek(lba*512); b = f.read(512)
        print('   boot512[0:16]=', b[:16], ' [3:11]=', b[3:11], ' [510:512]=', b[510:512].hex())
