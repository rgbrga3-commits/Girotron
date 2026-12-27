#!/usr/bin/env python3
"""Verifica a criptografia do registo da senha (SHA-256, KDF iterado e CRC32)
contra hashlib/zlib do Python.

Extrai o bloco `PASS_RECORD_MAGIC`..`pass_kdf` de girotron_desktop.c, compila
com o gcc do host e compara as saidas com as bibliotecas de Python.

Uso: python3 _tools/tmp-test-pass-crypto.py
"""
import hashlib
import subprocess
import sys
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / "minix/commands/girotron/girotron_desktop.c"
TMP = Path("/tmp/pass_crypto_test.c")
EXE = Path("/tmp/pass_crypto_test")

HARNESS = r"""
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdio.h>

%s

static int hexval(int c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

int main(int argc, char **argv)
{
    if (argc >= 3 && strcmp(argv[1], "sha") == 0) {
        struct pass_sha256 ctx;
        unsigned char out[32];
        int i;
        pass_sha256_init(&ctx);
        pass_sha256_update(&ctx, argv[2], strlen(argv[2]));
        pass_sha256_final(&ctx, out);
        for (i = 0; i < 32; i++) printf("%%02x", out[i]);
        printf("\n");
        return 0;
    }
    if (argc >= 5 && strcmp(argv[1], "kdf") == 0) {
        unsigned char salt[PASS_SALT_LEN], out[PASS_HASH_LEN];
        unsigned int iters = (unsigned int)atoi(argv[4]);
        int i;
        for (i = 0; i < PASS_SALT_LEN; i++) {
            int hi = hexval(argv[3][i * 2]), lo = hexval(argv[3][i * 2 + 1]);
            salt[i] = (unsigned char)((hi << 4) | lo);
        }
        pass_kdf(argv[2], salt, (unsigned short)iters, out);
        for (i = 0; i < PASS_HASH_LEN; i++) printf("%%02x", out[i]);
        printf("\n");
        return 0;
    }
    if (argc >= 3 && strcmp(argv[1], "crc") == 0) {
        printf("%%08x\n", pass_crc32((const unsigned char *)argv[2],
            (size_t)strlen(argv[2])));
        return 0;
    }
    return 2;
}
"""


def kdf(password, salt, iters):
    out = hashlib.sha256(salt + password.encode()).digest()
    for _ in range(1, iters):
        out = hashlib.sha256(out + salt).digest()
    return out.hex()


def main():
    source = SRC.read_text(encoding="utf-8", errors="replace")
    start = source.index("#define PASS_RECORD_MAGIC")
    end = source.index("static const char *const pass_devices")
    block = source[start:end]
    TMP.write_text(HARNESS % block, encoding="utf-8")
    subprocess.run(["gcc", "-O2", "-o", str(EXE), str(TMP), "-Wno-unused"],
                   check=True)
    failures = 0
    for text in ["abc", "", "a" * 200, "senha-do-girotron-123",
                 "x" * 55, "y" * 56, "z" * 64]:
        got = subprocess.run([str(EXE), "sha", text], capture_output=True,
                             text=True, check=True).stdout.strip()
        want = hashlib.sha256(text.encode()).hexdigest()
        if got != want:
            print("SHA256 FALHOU para %r: %s != %s" % (text, got, want))
            failures += 1
    salt = bytes(range(16))
    for password, iters in [("abc", 1), ("abc", 2), ("girotron", 1000),
                            ("P@ssw0rd!", 250)]:
        got = subprocess.run([str(EXE), "kdf", password, salt.hex(),
                              str(iters)], capture_output=True, text=True,
                             check=True).stdout.strip()
        want = kdf(password, salt, iters)
        if got != want:
            print("KDF FALHOU (%s, %d): %s != %s" % (password, iters, got,
                                                     want))
            failures += 1
    for text in ["123456789", "GTPASS01", "registo de senha"]:
        got = subprocess.run([str(EXE), "crc", text], capture_output=True,
                             text=True, check=True).stdout.strip()
        want = "%08x" % (zlib.crc32(text.encode()) & 0xFFFFFFFF)
        if got != want:
            print("CRC32 FALHOU para %r: %s != %s" % (text, got, want))
            failures += 1
    # 2026-12-21: o monitor de arranque (boot2.c) passou a confirmar a senha
    # com o mesmo KDF; valida-se a copia do monitor contra hashlib outra vez.
    boot2_src = (ROOT / "sys/arch/i386/stand/boot/boot2.c").read_text(
        encoding="utf-8", errors="replace")
    bstart = boot2_src.index("#define GIROTRON_PASS_MAGIC")
    bend = boot2_src.index("/* Parametros do registo lido")
    bharness = (HARNESS
        .replace("pass_sha256", "girotron_sha256")
        .replace("pass_kdf", "girotron_pass_kdf")
        .replace("pass_crc32", "girotron_crc32")
        .replace("PASS_SALT_LEN", "GIROTRON_PASS_SALT_LEN")
        .replace("PASS_HASH_LEN", "GIROTRON_PASS_HASH_LEN"))
    TMP.write_text(bharness % boot2_src[bstart:bend], encoding="utf-8")
    subprocess.run(["gcc", "-O2", "-o", str(EXE), str(TMP), "-Wno-unused"],
                   check=True)
    for text in ["abc", "", "a" * 200, "senha-do-girotron-123"]:
        got = subprocess.run([str(EXE), "sha", text], capture_output=True,
                             text=True, check=True).stdout.strip()
        want = hashlib.sha256(text.encode()).hexdigest()
        if got != want:
            print("SHA256 boot2 FALHOU para %r: %s != %s" % (text, got, want))
            failures += 1
    for password, iters in [("abc", 1), ("abc", 2), ("girotron", 1000),
                            ("P@ssw0rd!", 250)]:
        got = subprocess.run([str(EXE), "kdf", password, salt.hex(),
                              str(iters)], capture_output=True, text=True,
                             check=True).stdout.strip()
        want = kdf(password, salt, iters)
        if got != want:
            print("KDF boot2 FALHOU (%s, %d): %s != %s" % (password, iters,
                                                           got, want))
            failures += 1
    for text in ["123456789", "GTPASS01", "registo de senha"]:
        got = subprocess.run([str(EXE), "crc", text], capture_output=True,
                             text=True, check=True).stdout.strip()
        want = "%08x" % (zlib.crc32(text.encode()) & 0xFFFFFFFF)
        if got != want:
            print("CRC32 boot2 FALHOU para %r: %s != %s" % (text, got, want))
            failures += 1
    print("crypto: %s" % ("OK" if failures == 0 else "%d falhas" % failures))
    return 0 if failures == 0 else 1


if __name__ == "__main__":
    sys.exit(main())