#!/usr/bin/env python3
"""S50 (2026-12-24): o netinit do HP -- o `inet` que nao subia (VFS EINVAL).

Sonda do HP com o S49 (`x:/sonda-1.md`, 2026-12-24 18:46, depois do `rede`):

  inet.conf: eth0 rtl8139 0 { default; };
  /service/inet: Invalid argument
  /bin/service: couldn't get stat binary
  /etc/girotron-netinit: cannot create /tmp/girotron-bounded.864: error 22
  comando: /bin/service -c up /service/inet -dev /dev/ip tempo esgotado (8s); a seguir
  INET-FALHOU: o inet nao subiu com rtl8139
  DRIVER-FALHOU driver=rtl8139 (DL_CONF nao fechou)

O `stat("/service/inet")` do proprio `service` (commands/service/service.c:270)
recebeu **EINVAL** do VFS, e no mesmo instante o subshell do `bounded` tambem
nao conseguia criar `/tmp/girotron-bounded.<pid>`.  Nos dois casos o EINVAL vem
de `servers/vfs/utility.c: fetch_name()`, que converte QUALQUER falha do
`sys_datacopy_wrapper` (copiar o caminho do chamador para o VFS) em EINVAL
(`servers/vfs/main.c` -> `servers/vm` `handle_memory_step`).  Ou seja: e' o
sistema, nao o driver -- e como o `inet` nao subia, o `dl_conf_probe` nunca
corria e o log culpava o driver.

O que este patch muda (so' o script):

  1. `inet_apontar`: `service up /service/inet -dev /dev/ip` **sem `-c`**
     (RSS_COPY: o RS le' o ficheiro inteiro, 464 KB, pelo VFS) e ate' **3
     tentativas** com 1 s (o EINVAL e' transitorio; a tentativa que falha no
     `stat` nao lanca nada, logo repetir e' seguro).  16 (EBUSY) = ja' corre.
  2. `bounded`: se o filho morrer SEM escrever o status (o EINVAL do VFS a
     criar o ficheiro), sai-se logo com **125** em vez de esperar o tecto todo
     (eram 8 s por candidato) e sem mandar SIGKILL a um pid ja' morto.
  3. `tentar_candidato` + `candidato_com_repeticao`: o veredicto diz QUAL o
     passo que falhou (`up`/`inet`/`dl`) e, se foi o `inet`, repete-se o mesmo
     candidato uma vez (no HP o `inet` falhou nos tres candidatos e o netinit
     andou a descarta-los por causa disso).

Idempotente (marca GT-S50).  Escreve sempre com LF (o /bin/sh do MINIX
engasga-se com `\r`).
"""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
NETINIT = ROOT / "minix/releasetools/girotron-netinit.sh"
MARK = "GT-S50"

CHANGES = []

# 1. bounded: sai quando o filho morreu sem status
CHANGES.append((
    "bounded: nao espera o tecto quando o filho morre sem status",
    "    elapsed=0\n"
    "    while [ \"$elapsed\" -lt \"$limit\" ]; do\n"
    "        if [ -s \"$bounded_status\" ]; then\n"
    "            break\n"
    "        fi\n"
    "        sleep 1\n"
    "        elapsed=$((elapsed + 1))\n"
    "    done\n",
    "    elapsed=0\n"
    "    while [ \"$elapsed\" -lt \"$limit\" ]; do\n"
    "        if [ -s \"$bounded_status\" ]; then\n"
    "            break\n"
    "        fi\n"
    "        # " + MARK + ": o filho pode ter morrido SEM conseguir escrever o\n"
    "        # status -- no HP o VFS recusa com EINVAL a criacao de\n"
    "        # /tmp/girotron-bounded.<pid> (\"cannot create ... error 22\", sonda\n"
    "        # de 2026-12-24 18:46).  Sem isto ficava-se aqui os `limit` segundos\n"
    "        # todos (8 s por candidato) e o fim mandava SIGKILL a um pid que\n"
    "        # ja' nao existia.\n"
    "        if ! kill -0 \"$command_pid\" 2>/dev/null; then\n"
    "            sleep 1\n"
    "            break\n"
    "        fi\n"
    "        sleep 1\n"
    "        elapsed=$((elapsed + 1))\n"
    "    done\n",
))

CHANGES.append((
    "bounded: 125 = terminou sem status (em vez de 124/tecto)",
    "    case \"$result\" in\n"
    "    ''|*[!0-9]*)\n"
    "        # Tecto esgotado: o filho ainda nao escreveu o status. Mata-se e\n"
    "        # SEGUE-SE -- e' o que impede o estado \"A-LIGAR\" eterno quando o\n"
    "        # `service -c up` fica bloqueado no IPC do RS.\n"
    "        kill -TERM \"$command_pid\" 2>/dev/null || true\n"
    "        kill -KILL \"$command_pid\" 2>/dev/null || true\n"
    "        result=124\n"
    "        echo \"comando: $* tempo esgotado (${limit}s); a seguir\"\n"
    "        ;;\n",
    "    case \"$result\" in\n"
    "    ''|*[!0-9]*)\n"
    "        if kill -0 \"$command_pid\" 2>/dev/null; then\n"
    "            # Tecto esgotado: o filho ainda nao escreveu o status. Mata-se e\n"
    "            # SEGUE-SE -- e' o que impede o estado \"A-LIGAR\" eterno quando o\n"
    "            # `service -c up` fica bloqueado no IPC do RS.\n"
    "            kill -TERM \"$command_pid\" 2>/dev/null || true\n"
    "            kill -KILL \"$command_pid\" 2>/dev/null || true\n"
    "            result=124\n"
    "            echo \"comando: $* tempo esgotado (${limit}s); a seguir\"\n"
    "        else\n"
    "            # " + MARK + ": o filho terminou e o status perdeu-se no VFS\n"
    "            # (EINVAL).  125 = correu, mas o exit nao chegou.\n"
    "            result=125\n"
    "            echo \"comando: $* terminou sem status (VFS EINVAL?); sem esperar o tecto\"\n"
    "        fi\n"
    "        ;;\n",
))

# 2. try_driver: 125 nao dispara a 2.a tentativa com -c
CHANGES.append((
    "try_driver: 125 nao repete com -c",
    "    if [ \"$cand_exit\" != 0 ] && [ \"$cand_exit\" != 16 ] && [ \"$cand_exit\" != 124 ]; then\n",
    "    if [ \"$cand_exit\" != 0 ] && [ \"$cand_exit\" != 16 ] && \\\n"
    "            [ \"$cand_exit\" != 124 ] && [ \"$cand_exit\" != 125 ]; then\n",
))
# 3. inet_apontar: sem -c, 3 tentativas
CHANGES.append((
    "inet_apontar: sem -c, 3 tentativas",
    "    # TECTO CURTO (2026-12-20): 8 s (era 15) para o rato nao ficar preso no VFS.\n"
    "    if ! bounded 8 /bin/service -c up /service/inet -dev /dev/ip; then\n"
    "        echo \"INET-FALHOU: o inet nao subiu com $inet_drv\"\n"
    "        return 1\n"
    "    fi\n"
    "    : >/var/run/girotron-inet.started\n"
    "    echo \"inet ativo com $inet_drv\"\n"
    "    return 0\n"
    "}\n",
    "    # TECTO CURTO (2026-12-20): 8 s (era 15) para o rato nao ficar preso no VFS.\n"
    "    #\n"
    "    # " + MARK + " (sonda do HP, 2026-12-24 18:46): o `inet` NAO subia --\n"
    "    #   /service/inet: Invalid argument\n"
    "    #   /bin/service: couldn't get stat binary\n"
    "    #   /etc/girotron-netinit: cannot create /tmp/girotron-bounded.<pid>: error 22\n"
    "    # E' o `stat()` do proprio `service` a receber EINVAL do VFS\n"
    "    # (`servers/vfs/utility.c: fetch_name()` converte qualquer falha do\n"
    "    # `sys_datacopy_wrapper` em EINVAL) e no mesmo instante o subshell do\n"
    "    # `bounded` tambem nao conseguia criar o ficheiro do status.  E' o\n"
    "    # sistema, nao o driver.  Logo:\n"
    "    #   1. SEM `-c` (RSS_COPY): o `inet` tem 464 KB e o RS le o ficheiro\n"
    "    #      inteiro pelo VFS (servidor unico) para o copiar; o /etc/usr/rc do\n"
    "    #      MINIX tambem nao usa `-c` (`up inet -script /etc/rs.inet -dev\n"
    "    #      /dev/ip`);\n"
    "    #   2. ate' 3 tentativas com 1 s: o EINVAL e' transitorio e a tentativa\n"
    "    #      que falha no `stat` nao chega a lancar nada (repetir e' seguro);\n"
    "    #      16 (EBUSY) = o inet ja' esta' a correr = sucesso.\n"
    "    tentativa=1\n"
    "    inet_rc=1\n"
    "    while [ \"$tentativa\" -le 3 ]; do\n"
    "        bounded 8 /bin/service up /service/inet -dev /dev/ip\n"
    "        inet_rc=$?\n"
    "        case \"$inet_rc\" in\n"
    "        0|16)\n"
    "            inet_rc=0\n"
    "            break\n"
    "            ;;\n"
    "        esac\n"
    "        echo \"INET-TENTATIVA $tentativa/3 falhou (exit=$inet_rc) com $inet_drv\"\n"
    "        sleep 1\n"
    "        tentativa=$((tentativa + 1))\n"
    "    done\n"
    "    cand_exit=$inet_rc\n"
    "    if [ \"$inet_rc\" != 0 ]; then\n"
    "        echo \"INET-FALHOU: o inet nao subiu com $inet_drv (3 tentativas, exit=$inet_rc)\"\n"
    "        return 1\n"
    "    fi\n"
    "    : >/var/run/girotron-inet.started\n"
    "    echo \"inet ativo com $inet_drv (tentativa $tentativa)\"\n"
    "    return 0\n"
    "}\n",
))

# 4. tentar_candidato + candidato_com_repeticao (antes de `drv=`)
CHANGES.append((
    "tentar_candidato + candidato_com_repeticao",
    "drv=\n"
    "if [ -r /var/run/girotron-net.driver ]; then\n",
    "# " + MARK + ": os tres passos de um candidato, dizendo QUAL falhou.\n"
    "#   passo_falhou = up | inet | dl   (vazio quando o candidato passa)\n"
    "#   cand_exit    = o exit do passo que falhou\n"
    "# Antes o log dizia sempre \"(DL_CONF nao fechou)\", mesmo quando o que\n"
    "# falhou foi o `inet` (sonda do HP, S50).\n"
    "tentar_candidato()\n"
    "{\n"
    "    passo_falhou=up\n"
    "    try_driver \"$1\" || return 1\n"
    "    passo_falhou=inet\n"
    "    inet_apontar \"$1\" || return 1\n"
    "    passo_falhou=dl\n"
    "    cand_exit=0\n"
    "    dl_conf_probe || return 1\n"
    "    passo_falhou=\n"
    "    return 0\n"
    "}\n"
    "\n"
    "# " + MARK + ": se o passo que falhou foi o `inet`, repete-se o MESMO\n"
    "# candidato uma vez (o driver nao teve culpa).  Deixa `passo_falhou` e\n"
    "# `cand_exit` do ultimo passo.\n"
    "candidato_com_repeticao()\n"
    "{\n"
    "    tent=1\n"
    "    while :; do\n"
    "        if tentar_candidato \"$1\"; then\n"
    "            return 0\n"
    "        fi\n"
    "        if [ \"$passo_falhou\" != inet ] || [ \"$tent\" -ge 2 ]; then\n"
    "            return 1\n"
    "        fi\n"
    "        echo \"candidato $1: o inet falhou (tentativa $tent/2); repetir\"\n"
    "        tent=$((tent + 1))\n"
    "        derrubar_driver \"$1\"\n"
    "    done\n"
    "}\n"
    "\n"
    "drv=\n"
    "if [ -r /var/run/girotron-net.driver ]; then\n",
))
CHANGES.append((
    "1a. candidato conhecido usa candidato_com_repeticao",
    "    if try_driver \"$drv\" && inet_apontar \"$drv\" && dl_conf_probe; then\n"
    "        net_driver=$drv\n"
    "        resumo=\"$resumo $drv=OK\"\n"
    "    else\n"
    "        resumo=\"$resumo $drv=nao(up=$cand_exit)\"\n"
    "        echo \"DRIVER-FALHOU driver=$drv (DL_CONF nao fechou)\"\n",
    "    if candidato_com_repeticao \"$drv\"; then\n"
    "        net_driver=$drv\n"
    "        resumo=\"$resumo $drv=OK\"\n"
    "    else\n"
    "        resumo=\"$resumo $drv=nao($passo_falhou=$cand_exit)\"\n"
    "        echo \"DRIVER-FALHOU driver=$drv ($passo_falhou falhou, exit=$cand_exit)\"\n",
))

CHANGES.append((
    "1b. lista cega usa candidato_com_repeticao",
    "        if try_driver \"$cand\" && inet_apontar \"$cand\" && dl_conf_probe; then\n"
    "            net_driver=$cand\n"
    "            resumo=\"$resumo $cand=OK\"\n"
    "            break\n"
    "        fi\n"
    "        resumo=\"$resumo $cand=nao(up=$cand_exit)\"\n"
    "        echo \"DRIVER-FALHOU driver=$cand (DL_CONF nao fechou)\"\n"
    "        derrubar_driver \"$cand\"\n",
    "        if candidato_com_repeticao \"$cand\"; then\n"
    "            net_driver=$cand\n"
    "            resumo=\"$resumo $cand=OK\"\n"
    "            break\n"
    "        fi\n"
    "        resumo=\"$resumo $cand=nao($passo_falhou=$cand_exit)\"\n"
    "        echo \"DRIVER-FALHOU driver=$cand ($passo_falhou falhou, exit=$cand_exit)\"\n"
    "        derrubar_driver \"$cand\"\n",
))


def main():
    raw = NETINIT.read_bytes()
    if MARK.encode() in raw:
        print("netinit ja' tem o %s; nada a fazer" % MARK)
        return 0
    if b"\r\n" in raw:
        print("AVISO: o netinit tinha CRLF; a normalizar para LF")
        raw = raw.replace(b"\r\n", b"\n")
        NETINIT.write_bytes(raw)
    text = raw.decode("utf-8")
    for what, old, new in CHANGES:
        n = text.count(old)
        if n != 1:
            print("FALHOU %s: esperava 1 ocorrencia, achei %d" % (what, n))
            return 1
        text = text.replace(old, new)
        print("OK", what)
    if "\r" in text:
        print("AVISO: ficou um CR no texto; a remover")
        text = text.replace("\r", "")
    NETINIT.write_bytes(text.encode("utf-8"))
    data = NETINIT.read_bytes()
    print("netinit gravado:", len(data), "bytes; CRLF:", data.count(b"\r\n"))
    return 0


if __name__ == "__main__":
    sys.exit(main())
