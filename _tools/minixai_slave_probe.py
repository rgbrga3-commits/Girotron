#!/usr/bin/env python3
"""Slave de prova do ai_netd (protocolo binario do minixai) falado de fora.

Liga-se ao Master por TCP puro e faz o que um Slave do cluster faz:

    HELLO            -> HELLO_ACK
    WEIGHTS_CHUNK    -> (le o bloco de pesos)
    BARRIER          -> GRAD_CHUNK (mesmo numero de bytes) + DONE (perda)

E a prova de que a rede do GiroTron (driver + inet/lwIP) e o TCP 8080 estao a
funcionar de ponta a ponta: nao ha nada de MINIX neste cliente.

Uso:
    python minixai_slave_probe.py 127.0.0.1 8080 [--retry 300] [--rounds 50]
"""

from __future__ import annotations

import argparse
import socket
import struct
import sys
import time

MAGIC = 0x4D584149
VERSION = 2

MSG_HELLO = 0
MSG_HELLO_ACK = 1
MSG_WEIGHTS_CHUNK = 2
MSG_STATE_SYNC = 3
MSG_GRAD_CHUNK = 4
MSG_BARRIER = 5
MSG_DONE = 6
MSG_QUIT = 7

ROLE_SLAVE = 2

# magic, version, type, flags, tensor_id, quant_mode, seq, dst_offset,
# payload_len, arg  -- 42 bytes, igual ao minixai_wire_hdr_t (packed).
HEADER = struct.Struct("<IHHHHHIQQQ")
# role, ncpus, arena_bytes, rank, host[32]
HELLO = struct.Struct("<IIII32s")


class Slave:
    def __init__(self, host: str, port: int, retry: float, rounds: int) -> None:
        self.host = host
        self.port = port
        self.retry = retry
        self.rounds = rounds
        self.sock = None
        self.rounds_done = 0
        self.weights_bytes = 0
        self.ack = None

    def connect(self) -> bool:
        deadline = time.time() + self.retry
        attempt = 0
        while time.time() < deadline:
            attempt += 1
            try:
                sock = socket.create_connection((self.host, self.port), 5)
                sock.settimeout(180)
                self.sock = sock
                print(f"ligado a {self.host}:{self.port} (tentativa {attempt})",
                      flush=True)
                return True
            except OSError as error:
                if attempt == 1 or attempt % 10 == 0:
                    print(f"  {self.host}:{self.port} ainda nao aceita "
                          f"({error}); a repetir", flush=True)
                time.sleep(2)
        return False

    def send(self, msg_type: int, seq: int, payload: bytes = b"",
             arg: int = 0, tensor_id: int = 0, flags: int = 0,
             quant: int = 0, dst: int = 0) -> None:
        header = HEADER.pack(MAGIC, VERSION, msg_type, flags, tensor_id, quant,
                             seq, dst, len(payload), arg)
        self.sock.sendall(header + payload)

    def recv_exact(self, count: int) -> bytes:
        data = bytearray()
        while len(data) < count:
            chunk = self.sock.recv(count - len(data))
            if not chunk:
                raise ConnectionError("o Master fechou a ligacao")
            data.extend(chunk)
        return bytes(data)

    def recv(self):
        raw = self.recv_exact(HEADER.size)
        (magic, version, msg_type, _flags, _tensor, _quant, seq, _dst,
         payload_len, arg) = HEADER.unpack(raw)
        if magic != MAGIC:
            raise ConnectionError(f"cabecalho invalido (magic=0x{magic:08x})")
        if version != VERSION:
            raise ConnectionError(f"versao {version} != {VERSION}")
        payload = self.recv_exact(payload_len) if payload_len else b""
        if msg_type == MSG_WEIGHTS_CHUNK:
            self.weights_bytes = payload_len
        return msg_type, seq, arg, payload

    def hello(self) -> bool:
        body = HELLO.pack(ROLE_SLAVE, 1, 1 << 20, 1, b"windows-10-cliente")
        self.send(MSG_HELLO, 0, body)
        msg_type, _seq, _arg, payload = self.recv()
        if msg_type != MSG_HELLO_ACK:
            print(f"esperava HELLO_ACK, recebi {msg_type}", flush=True)
            return False
        role, ncpus, arena, rank, host = HELLO.unpack(
            payload[:HELLO.size].ljust(HELLO.size, b"\0"))
        self.ack = (role, ncpus, arena, rank,
                    host.split(b"\0")[0].decode("latin-1"))
        print(f"HELLO_ACK: papel={role} ncpus={ncpus} arena={arena} "
              f"rank={rank} host={self.ack[4]}", flush=True)
        return True
def run(self) -> int:
        last_loss = 0.0
        while True:
            msg_type, seq, arg, payload = self.recv()
            if msg_type == MSG_WEIGHTS_CHUNK:
                continue
            if msg_type == MSG_BARRIER:
                # Devolver um bloco de gradientes do tamanho que o Master
                # mandou (o conteudo nao interessa para provar a rede).
                self.send(MSG_GRAD_CHUNK, seq, b"\0" * self.weights_bytes,
                          flags=0x0001)
                last_loss = struct.unpack("<f", struct.pack(
                    "<f", 0.0))[0]
                self.send(MSG_DONE, seq,
                          arg=struct.unpack("<I", struct.pack("<f", 0.0))[0])
                self.rounds_done += 1
                if self.rounds_done == 1 or self.rounds_done % 10 == 0:
                    print(f"ronda {self.rounds_done}: bloco de pesos "
                          f"{self.weights_bytes} B, gradientes devolvidos",
                          flush=True)
                if self.rounds and self.rounds_done >= self.rounds:
                    print("rondas pedidas cumpridas", flush=True)
                    return 0
                continue
            if msg_type == MSG_QUIT:
                print("Master pediu QUIT", flush=True)
                return 0
            print(f"mensagem {msg_type} (seq {seq}) ignorada", flush=True)


def main(argv) -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("host", nargs="?", default="127.0.0.1")
    parser.add_argument("port", nargs="?", type=int, default=8080)
    parser.add_argument("--retry", type=float, default=300.0)
    parser.add_argument("--rounds", type=int, default=0,
                        help="parar depois de N rondas (0 = ate ao QUIT)")
    args = parser.parse_args(argv[1:])

    slave = Slave(args.host, args.port, args.retry, args.rounds)
    if not slave.connect():
        print("FALHA: nunca consegui ligar (rede ou ai_netd em baixo)",
              flush=True)
        return 2
    try:
        if not slave.hello():
            return 3
        return slave.run()
    except (ConnectionError, OSError) as error:
        print(f"FALHA a meio da sessao: {error}", flush=True)
        return 4
    finally:
        if slave.sock is not None:
            slave.sock.close()
        print(f"resumo: rondas={slave.rounds_done} "
              f"bloco={slave.weights_bytes} B ack={slave.ack}", flush=True)


if __name__ == "__main__":
    sys.exit(main(sys.argv))