# Markdown Accessibility Audit

An audit of markdown documentation, run on 2026-11-14. Read the executive summary for the verdict, the priorities section for what to do first, and the findings tables for detail.

## Metadata

What was audited, with what, and under which settings.

| Field | Value |
|---|---|
| Date | 2026-11-14 |
| Scope | 1 item |
| Skills run | desktop-a11y-specialist |
| Tooling | node v22.13.1, a11y-mcp-server 7.1.0 |
| Scan configuration | defaults, no config file found |
| Checks counted | 10 |

Audited:

- `C:\Users\Windows\Downloads\projetos\girotron-minix\minix\commands\girotron\girotron_desktop.c`

## Executive summary

Fail. Critical or serious findings must be fixed before this ships.

The headline numbers for this run.

| Measure | Value |
|---|---|
| Score | 83 out of 100 |
| Grade | B |
| Findings | 3 |
| Blocking (critical plus serious) | 1 |
| Verdict | Fail |

## Severity breakdown

Counts by severity, highest impact first.

| Severity | Count | What it means |
|---|---:|---|
| critical | 0 | Blocks a person from completing the task |
| serious | 1 | Major barrier with a difficult workaround |
| moderate | 2 | Real friction, workaround exists |
| minor | 0 | Noticeable but rarely blocking |

## Findings

3 findings, ordered by severity then by rule.

### Serious (1)

Each row names the rule, the criterion it fails, where it is, and what to change.

| Rule | WCAG | Location | Problem | Fix |
|---|---|---|---|---|
| `DESKTOP-KEYBOARD-001` | 2.1.1 A | girotron_desktop.c:1449-1457 | A runtime mouse read error exits the desktop even when the keyboard is available. | Treat mouse read errors as loss of an optional device: mark the mouse unavailable, close and disable its file descriptor, refresh the status display, and continue the keyboard event loop. |

### Moderate (2)

Each row names the rule, the criterion it fails, where it is, and what to change.

| Rule | WCAG | Location | Problem | Fix |
|---|---|---|---|---|
| `DESKTOP-FOCUS-001` | 2.4.7 AA | girotron_desktop.c:375-378, 1167-1178, 1227-1232 | The memory query accepts typing without a visible caret or distinct focused-field indicator. | Track query-field focus explicitly and render a clear focus indicator and caret while typing; make the control's focus state visually distinct from the mode toggle. |
| `DESKTOP-KEYBOARD-002` | 2.1.1 A | girotron_desktop.c:993-1015 | The window controls provide mouse-only minimize and maximize actions with no keyboard equivalent. | Provide keyboard-operable minimize and maximize/restore actions, expose them in the desktop's keyboard instructions, and show which action has focus. |

## Remediation priorities

Then the 1 remaining blocking findings, in this order:

1. `DESKTOP-KEYBOARD-001` at girotron_desktop.c:1449-1457. Treat mouse read errors as loss of an optional device: mark the mouse unavailable, close and disable its file descriptor, refresh the status display, and continue the keyboard event loop.

The remaining 2 moderate and minor findings can follow in normal work.

## What passed

2 checks ran and found nothing.

- Failure to open the mouse device at startup is non-fatal and the desktop continues with keyboard input.
- The dock can be traversed by keyboard and its selected item opened with Enter; Escape closes the active window.

## Needs a human

Items a skill could not decide, or could not check automatically.

- **desktop-a11y-specialist**: Static source review only; device-failure behavior was not runtime-tested.

## Next steps

1. Fix the 1 blocking findings above, starting with any repeated component.
2. Re-run this audit and check the delta section for regressions.
3. Wire the scan into continuous integration so the next regression is caught before review.

Automated checks find a minority of accessibility barriers. A passing score is a floor, not a guarantee.

## Findings data

The merged findings, embedded so the next run can compute a delta without parsing this document.

```json a11y-findings
{
  "skills": [
    "desktop-a11y-specialist"
  ],
  "scope": [
    "C:\\Users\\Windows\\Downloads\\projetos\\girotron-minix\\minix\\commands\\girotron\\girotron_desktop.c"
  ],
  "findings": [
    {
      "rule": "DESKTOP-KEYBOARD-001",
      "wcag": "2.1.1 A",
      "severity": "serious",
      "confidence": "high",
      "location": "girotron_desktop.c:1449-1457",
      "summary": "A runtime mouse read error exits the desktop even when the keyboard is available.",
      "fix": "Treat mouse read errors as loss of an optional device: mark the mouse unavailable, close and disable its file descriptor, refresh the status display, and continue the keyboard event loop.",
      "evidence": "The mouse read-error branch logs the error and executes break.",
      "foundBy": [
        "desktop-a11y-specialist"
      ]
    },
    {
      "rule": "DESKTOP-FOCUS-001",
      "wcag": "2.4.7 AA",
      "severity": "moderate",
      "confidence": "medium",
      "location": "girotron_desktop.c:375-378, 1167-1178, 1227-1232",
      "summary": "The memory query accepts typing without a visible caret or distinct focused-field indicator.",
      "fix": "Track query-field focus explicitly and render a clear focus indicator and caret while typing; make the control's focus state visually distinct from the mode toggle.",
      "evidence": "The query is drawn as text on a filled rectangle, while keyboard input appends to it whenever the memory window is active.",
      "foundBy": [
        "desktop-a11y-specialist"
      ]
    },
    {
      "rule": "DESKTOP-KEYBOARD-002",
      "wcag": "2.1.1 A",
      "severity": "moderate",
      "confidence": "high",
      "location": "girotron_desktop.c:993-1015",
      "summary": "The window controls provide mouse-only minimize and maximize actions with no keyboard equivalent.",
      "fix": "Provide keyboard-operable minimize and maximize/restore actions, expose them in the desktop's keyboard instructions, and show which action has focus.",
      "evidence": "click_window handles the title-bar minimize and maximize regions; handle_key has no corresponding actions.",
      "foundBy": [
        "desktop-a11y-specialist"
      ]
    }
  ],
  "passed": [
    "Failure to open the mouse device at startup is non-fatal and the desktop continues with keyboard input.",
    "The dock can be traversed by keyboard and its selected item opened with Enter; Escape closes the active window."
  ],
  "notes": [
    {
      "skill": "desktop-a11y-specialist",
      "note": "Static source review only; device-failure behavior was not runtime-tested."
    }
  ],
  "counts": {
    "critical": 0,
    "serious": 1,
    "moderate": 2,
    "minor": 0
  },
  "components": [],
  "score": 83,
  "grade": "B",
  "penalty": 8.4,
  "checks": 10,
  "generated": "2026-11-14",
  "template": "markdown"
}
```
---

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