#!/usr/bin/env python3
"""Print all top-level keys and non-module metadata of a GiroTron manifest."""
import json
import sys


def main():
    with open(sys.argv[1], "r", encoding="utf-8") as fh:
        data = json.load(fh)
    for k, v in data.items():
        if k in ("modules", "MODULES"):
            continue
        s = json.dumps(v)
        if len(s) > 400:
            s = s[:400] + " ...(%d chars)" % len(json.dumps(v))
        print("%-22s = %s" % (k, s))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
