import struct, sys
ISO=2048
img=sys.argv[1]
with open(img,"rb") as f:
    f.seek(16*ISO); pvd=f.read(ISO)
    root_lba=struct.unpack_from("<I",pvd,158)[0]; root_size=struct.unpack_from("<I",pvd,166)[0]
    f.seek(root_lba*ISO); data=f.read(root_size)
    i=0
    while i < len(data):
        ln=data[i]
        if ln==0:
            i=((i//ISO)+1)*ISO; continue
        rec=data[i:i+ln]
        nlen=rec[32]; name=rec[33:33+nlen]
        ext=struct.unpack_from("<I",rec,2)[0]; size=struct.unpack_from("<I",rec,10)[0]
        flags=rec[25]
        print("%-24s ext=%8d size=%10d flags=0x%02x" % (name.decode("latin-1"), ext, size, flags))
        i+=ln