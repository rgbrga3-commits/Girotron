import importlib.util, os, sys
TOOLS = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
spec = importlib.util.spec_from_file_location("rr", os.path.join(TOOLS, "Patch-GiroTron-RamRootFile.py"))
rr = importlib.util.module_from_spec(spec); spec.loader.exec_module(rr)
f = open(sys.argv[1], "rb"); sb = rr.read_super(f)
for p in rr.listdir(f, sb, "/etc/system.conf.d"):
    print(p)