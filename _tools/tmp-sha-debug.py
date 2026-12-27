#!/usr/bin/env python3
"""Depura o SHA-256 do desktop: compara W[] e o estado inicial com Python."""
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / "minix/commands/girotron/girotron_desktop.c"
source = SRC.read_text(encoding="utf-8", errors="replace")
start = source.index("#define PASS_RECORD_MAGIC")
end = source.index("static uint32_t pass_crc32")
block = source[start:end]

prog = r"""
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdio.h>
%s
int main(void)
{
    int i;
    for (i = 0; i < 64; i++) printf("%%d %%08x\n", i, pass_sha_k[i]);
    return 0;
}
""" % block
Path("/tmp/sha_dbg.c").write_text(prog, encoding="utf-8")
subprocess.run(["gcc", "-O0", "-o", "/tmp/sha_dbg", "/tmp/sha_dbg.c"],
               check=True)
out = subprocess.run(["/tmp/sha_dbg"], capture_output=True, text=True,
                     check=True).stdout.split()
got = [int(out[i * 2 + 1], 16) for i in range(64)]
# Constantes oficiais: raizes cubicas dos 64 primeiros primos.
primes = []
n = 2
while len(primes) < 64:
    if all(n % p for p in primes):
        primes.append(n)
    n += 1
want = []
for p in primes:
    frac = (p ** (1.0 / 3.0)) % 1.0
    want.append(int(frac * (2 ** 32)) & 0xFFFFFFFF)
bad = [(i, hex(got[i]), hex(want[i])) for i in range(64) if got[i] != want[i]]
print("K diferentes:", bad[:10])
print("sha256(abc) C:", subprocess.run(
    ["/tmp/pass_crypto_test", "sha", "abc"], capture_output=True, text=True
).stdout.strip() if Path("/tmp/pass_crypto_test").exists() else "(sem exe)")