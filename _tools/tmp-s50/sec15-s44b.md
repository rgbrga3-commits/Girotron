### 15.3 Correcoes (S50)

**Drivers** (`_tools/tmp-s50-drivers-patch.py`, marca GT-S50, WSL non-PAE,
`/root/obj.i386-nonpae/nbmake-i386`; o `libsys.a` do link continua o do S44T,
sha `acd02a12...`): SIGTERM sem `exit()` em `e1000` (`e1000_stop`), `rtl8139`
e `virtio_net` -- igual ao `rtl8169` do S48.  O handler so' reinicia/para a
placa e volta; o RS mata com SIGKILL.

| ficheiro | antes | agora |
|---|---|---|
| `service/e1000` | 62 300 B `f8698596...` (S49, com BAM) | 62 300 B `b18d7743...` |
| `service/rtl8139` | 68 412 B `a47e6f35...` | 68 348 B `b274512b...` |
| `service/virtio_net` | 66 826 B `d01f767d...` | 66 794 B `167af229...` |

**netinit** (`_tools/tmp-s50-netinit-patch.py`, so' o script;
`etc/girotron-netinit` 36 846 B sha `4324de91...`):

- `inet_apontar`: `bounded 8 /bin/service up /service/inet -dev /dev/ip`
  **sem `-c`** (RSS_COPY: com `-c` o RS lia os 464 KB do `inet` pelo VFS, o
  servidor unico -- o `/etc/usr/rc` do MINIX tambem nao usa `-c`:
  `up inet -script /etc/rs.inet -dev /dev/ip`), com ate' **3 tentativas** de
  1 s (`INET-TENTATIVA n/3 falhou (exit=N) com <drv>`); 0 ou 16 (EBUSY, ja'
  esta' a correr) = sucesso; `inet ativo com <drv> (tentativa N)`;
- `bounded`: `kill -0` no filho dentro do laco -> se o filho morreu sem
  escrever o status sai logo com **125** (`comando: ... terminou sem status
  (VFS EINVAL?); sem esperar o tecto`) em vez de esperar os `limit` s; o 125
  nao dispara a 2.a tentativa com `-c`;
- `tentar_candidato` + `candidato_com_repeticao`: o veredicto passou de
  `nao(up=N)` para **`nao(<passo>=<exit>)`** com passo `up`, `inet` ou `dl`;
  um falhanco no `inet` repete o **mesmo** candidato uma vez
  (`candidato <cand>: o inet falhou (tentativa 1/2); repetir`), em vez de o
  descartar e passar ao seguinte (no HP o `inet` falhou nos tres).

**Testes** (`_tools/tests/test_girotron_netinit.py`, 3 novos:
`test_s50_inet_without_c_and_with_retries`,
`test_s50_verdict_names_the_failed_step`,
`test_s50_bounded_does_not_wait_for_the_ceiling_when_child_died`; os contratos
antigos ajustados: `-c up /service/inet`, `try_driver "$drv"` e
`resumo ... nao(up=...)` deixaram de existir): **31 OK** no WSL
(`test_girotron_netinit` + `test_girotron_net_pci` + `test_girotron_blindagem_usb`).

### 15.4 Entregavel (S50)

- imagem `_tools/downloads/girotron-15b-llama2-final-menu7-model.img`
  (396 361 728 B) sha256
  `6d660e025827060b1f20aa7232e5f8eb1eb83a30a549594f79e192197fd6dd72`
  (backup `.img.s50-bak` = `8f59b0b2...` do S49);
- rebuild `_tools/tmp-s50-img.py`; `Verify-GiroTron-Final-Image.sh <img>` ->
  `VERIFICACAO: OK`; os `*.mfs` temporarios de `_tools/tmp-s50` apagados.
