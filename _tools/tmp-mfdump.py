#!/usr/bin/env python3
"""Dump module names/sizes/sha256 from a GiroTron image manifest for comparison."""
import json
import sys


def load(path):
    with open(path, "r", encoding="utf-8") as fh:
        return json.load(fh)


def norm(data):
    mods = data.get("modules")
    if mods is None:
        mods = data.get("MODULES")
    out = {}
    if isinstance(mods, list):
        for m in mods:
            name = m.get("name") or m.get("module") or m.get("id")
            out[name] = m
    elif isinstance(mods, dict):
        out = dict(mods)
    return out


def main():
    if len(sys.argv) < 2:
        print("usage: tmp-mfdump.py <manifest.json> [<manifest2.json>]")
        return 1
    a = load(sys.argv[1])
    print("== %s ==" % sys.argv[1])
    print("stage=%s features=%s" % (a.get("stage"), a.get("features")))
    ma = norm(a)
    for name in sorted(ma):
        m = ma[name]
        size = m.get("size") if isinstance(m, dict) else None
        sha = (m.get("sha256") if isinstance(m, dict) else None) or ""
        print("  %-16s %10s %s" % (name, size, sha[:16]))
    if len(sys.argv) >= 3:
        b = load(sys.argv[2])
        print("== %s ==" % sys.argv[2])
        print("stage=%s features=%s" % (b.get("stage"), b.get("features")))
        mb = norm(b)
        for name in sorted(mb):
            m = mb[name]
            size = m.get("size") if isinstance(m, dict) else None
            sha = (m.get("sha256") if isinstance(m, dict) else None) or ""
            print("  %-16s %10s %s" % (name, size, sha[:16]))
        print("== DIFFS ==")
        for name in sorted(set(ma) | set(mb)):
            sa = (ma.get(name) or {}).get("sha256") if isinstance(ma.get(name), dict) else None
            sb = (mb.get(name) or {}).get("sha256") if isinstance(mb.get(name), dict) else None
            za = (ma.get(name) or {}).get("size") if isinstance(ma.get(name), dict) else None
            zb = (mb.get(name) or {}).get("size") if isinstance(mb.get(name), dict) else None
            if (sa, za) != (sb, zb):
                print("  CHANGED %-16s A=%s/%s B=%s/%s" % (name, za, (sa or "")[:16], zb, (sb or "")[:16]))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
