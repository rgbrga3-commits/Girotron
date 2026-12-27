import importlib.util, os, sys
TOOLS = r"C:\\Users\\Windows\\Downloads\\projetos\\girotron-minix\\_tools"
spec = importlib.util.spec_from_file_location("rr", os.path.join(TOOLS, "Patch-GiroTron-RamRootFile.py"))
rr = importlib.util.module_from_spec(spec); spec.loader.exec_module(rr)
f = open(sys.argv[1], "rb"); sb = rr.read_super(f)
for p in sys.argv[2:]:
    try:
        ino = rr.resolve(f, sb, p)
        data = rr.read_file(f, sb, ino)
        print("=====", p, len(data))
        sys.stdout.write(data.decode("latin-1"))
        print()
    except Exception as e:
        print("=====", p, "ERR", e)
