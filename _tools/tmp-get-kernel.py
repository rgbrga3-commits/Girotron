import struct, sys
ISO=2048
img=sys.argv[1]; out=sys.argv[2]
with open(img,"rb") as f:
    f.seek(16*ISO); pvd=f.read(ISO)
    rl=struct.unpack_from("<I",pvd,158)[0]; rs=struct.unpack_from("<I",pvd,166)[0]
    f.seek(rl*ISO); data=f.read(rs)
    i=0
    while i < len(data):
        ln=data[i]
        if ln==0:
            i=((i//ISO)+1)*ISO; continue
        rec=data[i:i+ln]; nl=rec[32]; name=rec[33:33+nl].decode("latin-1")
        if name.upper().startswith("KERNEL"):
            ext=struct.unpack_from("<I",rec,2)[0]; size=struct.unpack_from("<I",rec,10)[0]
            f.seek(ext*ISO); blob=f.read(size)
            open(out,"wb").write(blob)
            print("KERNEL", size, "bytes, ext", ext)
            break
        i+=ln