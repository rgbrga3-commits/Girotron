import importlib.util, sys
spec = importlib.util.spec_from_file_location("rr", r"C:\Users\Windows\Downloads\projetos\girotron-minix\_tools\Patch-GiroTron-RamRootFile.py")
rr = importlib.util.module_from_spec(spec)
spec.loader.exec_module(rr)

f = open(sys.argv[1], "rb")
sb = rr.read_super(f)
MARKS = [b"couldn't exit", b"sef_startup"]
out = []

def walk(path, ino_dict, depth=0):
    if depth > 5:
        return
    try:
        entries = rr.list_dir(f, sb, ino_dict)
    except Exception:
        return
    for ino, name in entries:
        p = path + "/" + name
        try:
            st = rr.read_inode(f, sb, ino)
        except Exception:
            continue
        m = st.get("mode", 0)
        if m & 0o170000 == 0o040000:
            walk(p, st, depth + 1)
        elif m & 0o170000 == 0o100000 and st.get("size", 0) > 2000:
            try:
                data = rr.read_file(f, sb, st)
            except Exception:
                continue
            hit = [x for x in MARKS if x in data]
            if hit:
                out.append((p, st.get("size", 0), b"+".join(hit).decode()))

walk("", rr.read_inode(f, sb, rr.ROOT_INO))
for p, sz, h in out:
    print("%-38s %8d  %s" % (p, sz, h))
print("total", len(out))
