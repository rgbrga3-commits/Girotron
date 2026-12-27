# Interface do GiroTron: dock A–Z, ALT+TAB e modal de reinício

Documenta as alterações de interface de 2026-11-29 em
`minix/commands/girotron/girotron_desktop.c`. Nenhuma delas toca no kernel:
são todas no processo do desktop, que corre em user space.

---

## 1. ALT+TAB só entre programas ativos

**Antes:** `cycle_window()` percorria `z_order` inteiro, incluindo janelas
minimizadas com F5. Permutar podia "ressuscitar" uma janela que o utilizador
tinha recolhido, e a janela ativa podia mudar para algo invisível.

**Agora:** percorre `z_order` para trás e salta tudo o que tenha
`minimized != 0`. Só janelas abertas e visíveis são destinos válidos.

```c
for (step = 1; step <= z_count; step++) {
    int candidate = current - step;

    while (candidate < 0)
        candidate += z_count;
    if (!windows[z_order[candidate]].minimized) {
        raise_window(z_order[candidate]);
        return;
    }
}
```

**E não é capturado no Eolita:** o ALT+TAB é tratado em `handle_key()` antes
de qualquer encaminhamento para janelas, e o ramo do Eolita (`APP_FILES`) só
responde ao TAB quando `alt_down == 0`. O TAB continua a ser do explorador;
o ALT+TAB é sempre do gestor de janelas.

---

## 2. Dock de letras A–Z com submenu para cima

### Catálogo único

Os três vectores paralelos que existiam (`dock_apps`, `dock_labels`,
`dock_colors`) foram substituídos por um catálogo só:

```c
struct app_descriptor {
    enum app_kind kind;
    const char *title;
    char letter;        /* inicial mostrada no botão */
    uint32_t color;
};

static const struct app_descriptor app_catalog[APP_KIND_COUNT] = {
    { APP_HOME,     "GiroTron",           'G', 0x2563eb },
    { APP_MEMORY,   "Memoria HDC",        'M', 0x7c3aed },
    { APP_FILES,    "Eolita (Ficheiros)", 'E', 0x16a34a },
    { APP_TERMINAL, "Terminal",           'T', 0x475569 },
    { APP_STORAGE,  "Persistencia HDC",   'P', 0x0f766e }
};
```

O `app_title()` passou a ler deste catálogo, pelo que o título da janela e a
letra do dock nunca podem divergir.

### "De A a Z conforme existam programas"

`dock_rebuild_letters()` monta a faixa com **uma letra por inicial existente
no catálogo** — não há botões para letras sem programa. A ordem é:

1. **uso decrescente** (soma dos contadores dos programas dessa inicial);
2. empate → **ordem alfabética**.

Com os contadores a zero (primeiro arranque) a faixa sai alfabética:
`E G M P T`.

### Submenu vertical para cima

Clicar (ou ENTER sobre) uma letra abre um painel **acima** da faixa, com uma
linha por programa dessa inicial, **ordenada por uso**, com o contador de
usos à direita. Cada linha é clicável para abrir o programa. `ENTER` abre a
linha realçada, `↑`/`↓` movem, `ESC` fecha, clicar fora fecha.

A geometria vive em `dock_menu_box()`, usada pelo desenho **e** pelo clique —
é a mesma função que responde aos dois, pelo que os píxeis desenhados e os
píxeis clicáveis não podem divergir.

### Setas "<" e ">" nas laterais

Deslocam a faixa de letras (`dock_page_by()`), ficando apagadas quando não há
para onde ir. O teclado acompanha: ao mover o foco com TAB ou setas, a página
é ajustada por `dock_focus_visible()` para a letra focada estar sempre
visível.

---

## 3. `use_count` por programa (novo)

Não existia. Passa a existir em `dock_use[APP_KIND_COUNT]`, contado em
**dois** sítios que juntos cobrem todos os caminhos:

| Caminho | Onde conta |
|---|---|
| abrir uma janela nova (rato, teclado, dock) | `open_window()` |
| restaurar uma janela minimizada com F5 | `dock_open_app()` |

Cada um conta **uma vez**; `dock_open_app()` já não conta antes de chamar
`open_window()` (contava duas).

### Persistência

`/var/run/girotron-dock-usage`, gravado só quando muda, fora do caminho do
desenho:

```
# girotron dock usage v1 (indice usos letra)
0 7 G
1 3 M
2 12 E
3 9 T
4 1 P
```

A chave é o índice do catálogo (estável); a letra vai atrás para o ficheiro
se poder ler a olho. **Limitação honesta:** neste momento `/var/run` é RAM no
root do arranque, pelo que a ordem se mantém dentro da sessão; entre
arranques só persiste se `/var` estiver num volume gravável.

---

## 4. Ícone "֍" ao lado da resolução

A barra superior deixou de mostrar o contador de teclas (`TECLADO:N`) — era
ruído e não ajudava. **O contador continua a contar e continua publicado na
sonda e no registo de arranque**; apenas deixou de ser desenhado.

No lugar dele, imediatamente à esquerda de `VBE WxH`, está o botão "֍"
(sinal da eternidade). O glifo é desenhado a primitivas
(`draw_eternity_icon()`: oito pétalas em volta de um miolo vazado) porque a
fonte 5x7 não tem este símbolo. Clicar nele abre o modal que reinicia ou
desliga.

`eternity_button_box()` é a única função que calcula a posição — o desenho e
o teste de clique usam a mesma caixa.

---

## 5. Contador do modal de reinício (defeito corrigido)

**Sintoma:** o contador andava mas o reset nunca acontecia ao chegar ao fim.

**Causa:** o contador dependia **só** de `time()`:

```c
if (now != (time_t)-1) {           /* maquina sem RTC: nunca entra */
        remaining = restart_deadline - now;
        ...
        if (remaining == 0) desktop_reboot(RB_AUTOBOOT);
}
```

Sem RTC, `time()` devolve `(time_t)-1`, o bloco inteiro é saltado, a contagem
nunca chega a zero e o reinício automático nunca sai. O mesmo `time(NULL)`
alimentava o texto do modal, que ficava com um número absurdo.

**Correcção:** dois relógios, e uma só função que os combina
(`restart_seconds_left()`):

* **relógio de parede** — `restart_started_at` guarda `time()` no momento em
  que o modal abre (0 quando não há relógio);
* **relógio de recurso** — `restart_ticks_left`, decrementado a cada
  `select()` que expira (50 ms de relógio real) e nunca decrementado quando há
  entrada, pelo que o contador pode abrandar com teclado mas **nunca corre
  para trás nem pára**.

Quando a contagem chega a 0 o desktop executa a acção do botão com foco
(`RB_AUTOBOOT` ou `RB_POWERDOWN` por `restart_focus`), exactamente como o
`ENTER` do modal — antes era sempre `RB_AUTOBOOT`.

---

## 6. Verificação

| Passo | Comando | Resultado |
|---|---|---|
| Compilação cruzada | `_tools/tmp-build-desktop.sh` | `girotron` 416 KB, sem avisos |
| Imagem | `_tools/tmp-build-ui-image.sh` | `_tools/downloads/girotron-15b-ui-20261129.img` |

### Limitações

1. **Conter texto nas janelas** (paddings e scroll em áreas de texto) **não**
   está neste lote: são alterações a `draw_text()` e ao desenho de cada
   programa, e ficam para uma entrega própria para não misturar com o dock.
2. A ordem do dock só sobrevive ao arranque se `/var` for gravável.
3. Se mais do que um programa partilhar a mesma inicial, o botão da letra
   abre o submenu com as duas linhas — ordem por uso, que é o desejado.---

## AVISO CRÍTICO: `rc.local` das imagens (REGRA, 2026-12-14)

**O `rc.local` da RAM-root tem de ser, SEM EXCEPÇÃO, o da
`girotron-15b-eolita-noscan.img`** — `usr/etc/rc.local`, **109963 bytes**,
sha256 `10bf8f898e462fd3…` (verificado à parte com
`python3 _tools/tmp-dumpfile.py <root.mfs> usr/etc/rc.local /tmp/rc.local`).
É **este** o `rc` que monta as **partições reais do HD do HP EliteDesk 705 G1**.

**Qualquer alteração indevida que misture outro `rc` mais fraco quebra a montagem
das partições do HD real.** Já aconteceu: o agente substituiu o `rc.local` pelo
do projeto (`minix/releasetools/girotron_x86.rc`, **106106 bytes**, sha
`c92e5576…`) na montagem e **as unidades do HD desapareceram do Eolita**.

Regras obrigatórias:
- **NUNCA** substituir `usr/etc/rc.local` na camada llama2
  (`_tools/Make-Llama2Image.sh` não tem de o tocar).
- **NUNCA** acrescentar ao `rc` do arranque mounts novos (`procfs`, `devman`) nem
  subir `/service/devman` antes do `mount` — mexe no RS exactamente na fase em
  que o `at_wini`/`ahci` tomam o disco.
- **NUNCA** arrancar o `hdaudio` (ou outro serviço que morre) no arranque do
  desktop: coincide com a tomada do disco pelo `at_wini`/`ahci`.
- Antes de entregar: extrair o `rc.local` da imagem e confirmar **109963 bytes /
  sha `10bf8f898e462fd3…`**.---

## REGRA: som só DEPOIS de montar as partições (NUNCA no boot) — 2026-12-14

**O áudio só pode ser arrancado DEPOIS de as partições do HD estarem montadas.
NUNCA no arranque.** Arrancar o `hdaudio` (ou outro serviço de som) no arranque do
desktop coincide com a fase em que o `at_wini`/`ahci` tomam o disco e **parte as
unidades do HD real**.

Aplicação:
- `som_activate()`/o som é **a pedido** (clique/volume no desktop), depois do
  arranque e com as partições já montadas;
- **NUNCA** pôr som no `rc.local` nem no arranque do desktop;
- se o driver de som falhar, registar o estado em `/var/run/girotron-som.status`
  — não insistir nem reiniciar serviços de disco.---

## REGRA MASTER: LER o `.clinerules` ANTES de qualquer modificação no código — 2026-12-14

**LER o `.clinerules` INTEIRO antes de qualquer modificação no código.** Nenhuma
edição, build ou montagem de imagem começa sem rever o `.clinerules` e o
`INVENTARIO-SMP-NONPAE-LLAMA2-MENU7.md`. Em especial:
- `rc.local` = o da `girotron-15b-eolita-noscan.img` (109963 B, sha `10bf8f898e462fd3…`) — misturar outro `rc` parte as partições do HD real;
- USB/PS2: `girotron_usb_controller=ohci` **sem** `girotron_usb_legacy` em todas as opções (teclado/rato independentes da seleção);
- **som só depois de montar as partições** (nunca no boot);
- **rede a pedido** (`girotron-netinit` monta o procfs + refresca o `pci`, fora do arranque).