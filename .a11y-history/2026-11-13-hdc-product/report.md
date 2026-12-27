# Web Accessibility Audit

An audit of web content, run on 2026-11-13. Read the executive summary for the verdict, the priorities section for what to do first, and the findings tables for detail.

## Metadata

What was audited, with what, and under which settings.

| Field | Value |
|---|---|
| Date | 2026-11-13 |
| Scope | 2 items |
| Skills run | desktop-a11y-specialist |
| Tooling | node v22.13.1, a11y-mcp-server 7.1.0 |
| Scan configuration | defaults, no config file found |
| Checks counted | 10 |

Audited:

- `C:\Users\Windows\Downloads\projetos\girotron-minix\minix\commands\girotron\girotron_desktop.c`
- `C:\Users\Windows\Downloads\projetos\girotron-minix\minix\commands\girotron\girotron_desktop.h`

## Executive summary

Fail. Critical or serious findings must be fixed before this ships.

The headline numbers for this run.

| Measure | Value |
|---|---|
| Score | 79 out of 100 |
| Grade | C |
| Findings | 3 |
| Blocking (critical plus serious) | 2 |
| Verdict | Fail |

## Severity breakdown

Counts by severity, highest impact first.

| Severity | Count | What it means |
|---|---:|---|
| critical | 0 | Blocks a person from completing the task |
| serious | 2 | Major barrier with a difficult workaround |
| moderate | 1 | Real friction, workaround exists |
| minor | 0 | Noticeable but rarely blocking |

## Findings

3 findings, ordered by severity then by rule.

### Serious (2)

Each row names the rule, the criterion it fails, where it is, and what to change.

| Rule | WCAG | Location | Problem | Fix |
|---|---|---|---|---|
| `DESKTOP-AT-001` | 4.1.2 A | girotron_desktop.c:165-202, 347-370, 437-454 | The custom-drawn memory and disk controls expose no accessible names, roles, values, or states to assistive technology. | Expose the input, actions, selected memory mode, disk status, and confirmation through a supported accessibility interface or a synchronized semantic interface. |
| `DESKTOP-KEYBOARD-001` | 2.1.1 A | girotron_desktop.c:546-580, 865-881, 916-940 | The memory and disk workflows cannot be opened from the desktop using only the keyboard. | Add keyboard navigation and activation for the dock, with a visible focus indicator, so users can open the Memory and Persistencia HDC windows without a mouse. |

### Moderate (1)

Each row names the rule, the criterion it fails, where it is, and what to change.

| Rule | WCAG | Location | Problem | Fix |
|---|---|---|---|---|
| `DESKTOP-STATE-001` | 1.4.1 A | girotron_desktop.c:356-370, 959-967 | After a memory action, the result replaces the text explaining the current mode, leaving mode selection indicated only by button color. | Keep a textual BUSCAR/APRENDER mode indicator visible alongside results, and identify which mode produced each result. |

## Remediation priorities

Then the 2 remaining blocking findings, in this order:

1. `DESKTOP-AT-001` at girotron_desktop.c:165-202, 347-370, 437-454. Expose the input, actions, selected memory mode, disk status, and confirmation through a supported accessibility interface or a synchronized semantic interface.
2. `DESKTOP-KEYBOARD-001` at girotron_desktop.c:546-580, 865-881, 916-940. Add keyboard navigation and activation for the dock, with a visible focus indicator, so users can open the Memory and Persistencia HDC windows without a mouse.

The remaining 1 moderate and minor findings can follow in normal work.

## Next steps

1. Fix the 2 blocking findings above, starting with any repeated component.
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
    "C:\\Users\\Windows\\Downloads\\projetos\\girotron-minix\\minix\\commands\\girotron\\girotron_desktop.c",
    "C:\\Users\\Windows\\Downloads\\projetos\\girotron-minix\\minix\\commands\\girotron\\girotron_desktop.h"
  ],
  "findings": [
    {
      "rule": "DESKTOP-AT-001",
      "wcag": "4.1.2 A",
      "severity": "serious",
      "confidence": "medium",
      "location": "girotron_desktop.c:165-202, 347-370, 437-454",
      "summary": "The custom-drawn memory and disk controls expose no accessible names, roles, values, or states to assistive technology.",
      "fix": "Expose the input, actions, selected memory mode, disk status, and confirmation through a supported accessibility interface or a synchronized semantic interface.",
      "evidence": "Controls and labels are painted as pixels with draw_text/draw_button; click handling uses coordinate ranges, and the scoped header exposes only girotron_desktop().",
      "foundBy": [
        "desktop-a11y-specialist"
      ]
    },
    {
      "rule": "DESKTOP-KEYBOARD-001",
      "wcag": "2.1.1 A",
      "severity": "serious",
      "location": "girotron_desktop.c:546-580, 865-881, 916-940",
      "summary": "The memory and disk workflows cannot be opened from the desktop using only the keyboard.",
      "fix": "Add keyboard navigation and activation for the dock, with a visible focus indicator, so users can open the Memory and Persistencia HDC windows without a mouse.",
      "evidence": "Dock apps open only in handle_click; handle_key ignores input when there is no active window, and the startup window is APP_HOME.",
      "foundBy": [
        "desktop-a11y-specialist"
      ]
    },
    {
      "rule": "DESKTOP-STATE-001",
      "wcag": "1.4.1 A",
      "severity": "moderate",
      "location": "girotron_desktop.c:356-370, 959-967",
      "summary": "After a memory action, the result replaces the text explaining the current mode, leaving mode selection indicated only by button color.",
      "fix": "Keep a textual BUSCAR/APRENDER mode indicator visible alongside results, and identify which mode produced each result.",
      "evidence": "draw_memory displays mode instructions only when result is empty; Tab changes memory_learn_mode without clearing the prior result.",
      "foundBy": [
        "desktop-a11y-specialist"
      ]
    }
  ],
  "passed": [],
  "notes": [],
  "counts": {
    "critical": 0,
    "serious": 2,
    "moderate": 1,
    "minor": 0
  },
  "components": [],
  "score": 79,
  "grade": "C",
  "penalty": 10.5,
  "checks": 10,
  "generated": "2026-11-13",
  "template": "web"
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