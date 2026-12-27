# Logs reais (HP EliteDesk 705 G1)

Ficheiros trazidos do HP real pelo operador (pendrive), sem alterações.

| Ficheiro | Origem | O que é |
|---|---|---|
| `sonda-hp-2026-12-27.md` | F11 do Eolita → `sonda.md` (sonda das 11:22:39) | Relatório completo da sonda com a imagem **S60**: estados dos serviços, marcadores e os registos de `/var/run`. |
| `girotron-net-hp-2026-12-27.log` | `/var/run/girotron-net.log` | Diário da activação da rede (153 linhas) na mesma sessão. |

## O que estes logs provaram (sessão S61)

Do `girotron-net-hp-2026-12-27.log` (linhas 34–54, tal como estão no ficheiro;
o `\x01` é um byte de controle que o `config_read` imprime):

```
a testar /service/bcm5762
up bcm5762: /bin/service up /service/bcm5762 -label bcm5762_0 -args instance=0 -period 5HZ
driver bcm5762: exit=0
service(bcm5762) disse:
"/usr/pkg/etc/system.conf.d/bcm5762", line 1: parse error at '\x01'
/etc/girotron-netinit: cannot create /tmp/girotron-bounded.902: is a directory
comando: /bin/service up /service/bcm5762 -label bcm5762_0 -args instance=0 -period 5HZ exit=0
driver=bcm5762 anunciou-se (exit=0)
inet.conf: eth0 bcm5762 0 { default; };
...
inet ativo com bcm5762 (tentativa 3)
DL_CONF: hostaddr ficou pendurado no NWIOGETHSTAT (sem DL_CONF)
DRIVER-FALHOU driver=bcm5762 (dl falhou, exit=0)
```

E antes, com o rtl8169 (linhas 5–27):

```
a testar /service/rtl8169
up rtl8169: /bin/service up /service/rtl8169 -label rtl8169_0 -args instance=0 -period 5HZ
"/usr/pkg/etc/system.conf.d/inet", line 1: Invalid argument
/etc/girotron-netinit: cannot create /tmp/girotron-bounded.902: error 22
...
DL_CONF: o driver rtl8169 respondeu ENXIO (sem placa) em 1s
DRIVER-FALHOU driver=rtl8169 (dl falhou, exit=0)
```

E no fim de cada tentativa, no `/var/log/messages` (linhas 29–31 e 58–60):

```
Dec 27 11:16:49 minix kernel: VM: pagefault: SIGSEGV 163858 bad addr 0x0; err 0x4 nopage read
Dec 27 11:16:49 minix kernel: VM: pagefault: SIGSEGV 131091 bad addr 0x0; err 0x4 nopage read
```


Do `sonda-hp-2026-12-27.md`:

* `net  SEM-DRIVER (ver /var/run/girotron-net-pci.log)`.
* `/var/run/girotron-bcm5762.log` **vazio** e sem `acl entry=2 label=bcm5762_0`
  no rasto do PCI → **o driver nunca correu**.
* `rtl8169` a ver a placa: `probe: visivel devind=27 14e4:1687` (é a Broadcom
  BCM5762 do HP; o driver rtl8169 não é para ela).

Conclusão que gerou a correcção **GT-S61** (ver
[`../REDE-E-INTERNET.md`](../REDE-E-INTERNET.md)): o `service` morria no
`config_read` por causa do **EINVAL do VFS** no `fopen` de
`/usr/pkg/etc/system.conf.d/<label>`, e o `bounded` lia um **directório** como
ficheiro de status, dando `exit=0` falso.
