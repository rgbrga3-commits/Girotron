#!/usr/bin/env python3
"""Servidor HTTP minimo para testar o cliente do GiroTron (sem internet).

Uso: serve_http_test.py <pasta> <ficheiro-da-porta>

Serve os ficheiros de <pasta> e, para os casos que o cliente tem de saber
tratar, responde:
  /redirect      302 para /pacote.tgz
  /chunked       o mesmo conteudo, em Transfer-Encoding: chunked
  /nao-existe    404 (o resto dos caminhos em falta tambem)
"""

import http.server
import os
import socketserver
import sys


class Handler(http.server.BaseHTTPRequestHandler):
    directory = "."

    def log_message(self, *args):
        pass

    def do_GET(self):
        if self.path == "/redirect":
            self.send_response(302)
            self.send_header("Location", "/pacote.tgz")
            self.end_headers()
            return
        if self.path == "/chunked":
            data = self.read_target()
            if data is None:
                return
            self.send_response(200)
            self.send_header("Content-Type", "application/octet-stream")
            self.send_header("Transfer-Encoding", "chunked")
            self.end_headers()
            for start in range(0, len(data), 1000):
                piece = data[start:start + 1000]
                self.wfile.write(("%x\r\n" % len(piece)).encode("ascii"))
                self.wfile.write(piece)
                self.wfile.write(b"\r\n")
            self.wfile.write(b"0\r\n\r\n")
            return
        name = self.path.lstrip("/")
        path = os.path.join(self.directory, name)
        if not os.path.isfile(path):
            self.send_response(404)
            self.send_header("Content-Length", "0")
            self.end_headers()
            return
        with open(path, "rb") as file:
            data = file.read()
        self.send_response(200)
        self.send_header("Content-Type", "application/octet-stream")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def read_target(self):
        path = os.path.join(self.directory, "pacote.tgz")
        if not os.path.isfile(path):
            self.send_response(404)
            self.send_header("Content-Length", "0")
            self.end_headers()
            return None
        with open(path, "rb") as file:
            return file.read()


def main():
    if len(sys.argv) != 3:
        raise SystemExit("uso: serve_http_test.py <pasta> <ficheiro-da-porta>")
    Handler.directory = os.path.abspath(sys.argv[1])
    with socketserver.TCPServer(("127.0.0.1", 0), Handler) as server:
        with open(sys.argv[2], "w", encoding="ascii") as file:
            file.write(str(server.server_address[1]))
        server.serve_forever()


if __name__ == "__main__":
    main()