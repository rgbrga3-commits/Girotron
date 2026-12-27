#!/usr/bin/env python3
"""S50: gera tmp-s50/sim.sh (LF) -- simulacao do EINVAL do VFS no HP.

Corre o `inet_apontar` real do netinit (extraido do script) contra um
`service` falso que falha com exit=22 ("/service/inet: Invalid argument")
nas duas primeiras chamadas e responde 0 na terceira -- e' o caminho que o
HP precisa de fazer (sonda-1: stat -> EINVAL, 3 vezes).
"""
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
NETINIT = ROOT / "minix/releasetools/girotron-netinit.sh"

TEXT = r"""#!/bin/sh
# S50: prova o retry do inet_apontar (EINVAL do VFS nas 2 primeiras vezes).
set -u
SIM=/tmp/s50sim
rm -rf "$SIM"
mkdir -p "$SIM/run" "$SIM/etc"
cat > "$SIM/fake-service" <<'EOF'
#!/bin/sh
n=$(cat /tmp/s50sim/n 2>/dev/null || echo 0)
n=$((n+1))
echo "$n" > /tmp/s50sim/n
echo "fake-service $* (chamada $n)"
if [ "$n" -le 2 ]; then
    echo "/service/inet: Invalid argument" >&2
    echo "/bin/service: couldn't get stat binary" >&2
    exit 22
fi
exit 0
EOF
chmod +x "$SIM/fake-service"
cat > "$SIM/t.sh" <<EOF
net_status=$SIM/run/girotron-net.status
net_console() { :; }
EOF
sed -n '/^bounded()/,/^}/p' __NETINIT__ |
    sed -e "s#/bin/service#$SIM/fake-service#g" \
        -e "s#/etc/inet.conf#$SIM/etc/inet.conf#g" \
        -e "s#/var/run/#$SIM/run/#g" \
        -e "s#/tmp/girotron-bounded#$SIM/bounded#g" >> "$SIM/t.sh"
sed -n '/^inet_apontar()/,/^}/p' __NETINIT__ |
    sed -e "s#/bin/service#$SIM/fake-service#g" \
        -e "s#/etc/inet.conf#$SIM/etc/inet.conf#g" \
        -e "s#/var/run/#$SIM/run/#g" \
        -e "s#/tmp/girotron-bounded#$SIM/bounded#g" >> "$SIM/t.sh"
cat >> "$SIM/t.sh" <<'EOF'
inet_apontar e1000
echo "RESULT=$?"
if [ -f "$SIM/run/girotron-inet.started" ]; then
    echo "MARCADOR=sim"
else
    echo "MARCADOR=nao"
fi
echo "--- segunda volta (service ja' bom logo na 1.a) ---"
inet_apontar e1000
echo "RESULT2=$?"
EOF
sh "$SIM/t.sh"
"""


def main():
    wsl = str(NETINIT).replace("\\", "/")
    if len(wsl) > 1 and wsl[1] == ":":
        wsl = "/mnt/" + wsl[0].lower() + wsl[2:]
    text = TEXT.replace("__NETINIT__", wsl)
    out = HERE / "sim.sh"
    out.write_bytes(text.encode("utf-8"))
    print("escrito:", out, out.stat().st_size, "bytes LF:",
          b"\r" not in out.read_bytes())
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
