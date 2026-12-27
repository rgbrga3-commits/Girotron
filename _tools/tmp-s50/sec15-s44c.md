### 15.5 Ensaio S50 (QEMU do Windows, `-smp 1`, NIC e1000)

Imagem de ensaio refeita com `_tools/tmp-s48-netdiag.py` a partir da
entregavel S50; QEMU com `_tools/tmp-s50/run-qemu.ps1` (`-OutDir
_tools/tmp-s50/qwin-s50 -Port 5625`), serial em
`_tools/tmp-s50/qwin-s50/ser.txt`.  Log do netinit:

```
a testar /service/rtl8169
up rtl8169: /bin/service up /service/rtl8169 -label rtl8169_0 -args instance=0 -period 5HZ
driver rtl8169: exit=0
inet.conf: eth0 rtl8169 0 { default; };
comando: /bin/service up /service/inet -dev /dev/ip exit=0
inet ativo com rtl8169 (tentativa 1)
DL_CONF: hostaddr ficou pendurado no NWIOGETHSTAT (sem DL_CONF)
DRIVER-FALHOU driver=rtl8169 (dl falhou, exit=0)
derrubar rtl8169: service down rtl8169_0 exit=124
mensagens depois de derrubar rtl8169:
  rtl8169: DL_CONF recebido
  rtl8169#0: sem placa (re_seen=0) -> DL_CONF ENXIO
  SYSTEM: denied request 53 from 163887.
a testar /service/e1000
...
comando: /bin/service up /service/inet -dev /dev/ip exit=0
inet ativo com e1000 (tentativa 1)
DL_CONF: hostaddr respondeu (52:54:00:12:34:56)
driver=e1000 VALIDADO (DL_CONF ok)
RESUMO: rtl8169=nao(dl=0) e1000=OK
dhcpd lancado (pid 1073, -d1)
/dev/eth0: Got a DHCP OFFER from 10.0.2.2
/dev/eth0: Got a DHCP ACK from 10.0.2.2
/dev/ip0: Address set to 10.0.2.15/24
estado: CONFIGURADO driver=e1000 ip=10.0.2.15 internet=nao
```

1. o `inet` sobe **sem `-c`** e o netinit fecha o DHCP como antes (o
   `internet=nao` e' so' a prova de conectividade: `ping` nao existe);
2. o veredicto novo aparece: `rtl8169=nao(dl=0)` (passo `dl`) e
   `DRIVER-FALHOU driver=rtl8169 (dl falhou, exit=0)`;
3. o `denied request 53` que sobra (1 por netinit, 2 s) mantem-se e continua
   a nao ser dos drivers (o `rtl8169` desta imagem ja' nao chama `exit()`):
   aparece 12 s depois do `ENXIO`, dentro da janela do `hostaddr`;
4. `derrubar rtl8169: service down rtl8169_0 exit=124` (o RS nao respondeu em
   2 s) -- cosmetico: o `derrubar_driver` dos candidatos seguintes limpa.

### 15.6 Prova do retry (simulacao no WSL, `_tools/tmp-s50/gen-sim.py`)

O `inet_apontar` real, extraido do netinit, contra um `service` falso que
falha com `exit=22` ("/service/inet: Invalid argument" + "couldn't get stat
binary") nas duas primeiras chamadas:

```
comando: .../fake-service up /service/inet -dev /dev/ip exit=22
INET-TENTATIVA 1/3 falhou (exit=22) com e1000
comando: .../fake-service up /service/inet -dev /dev/ip exit=22
INET-TENTATIVA 2/3 falhou (exit=22) com e1000
comando: .../fake-service up /service/inet -dev /dev/ip exit=0
inet ativo com e1000 (tentativa 3)
RESULT=0   (e o marcador /var/run/girotron-inet.started e' criado)
```

Num arranque em que o `service` responde a' 1.a, o log fica
`inet ativo com e1000 (tentativa 1)` -- como no QEMU (15.5).
