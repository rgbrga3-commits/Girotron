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

Pass. No critical or serious findings.

The headline numbers for this run.

| Measure | Value |
|---|---|
| Score | 92 out of 100 |
| Grade | A |
| Findings | 2 |
| Blocking (critical plus serious) | 0 |
| Verdict | Pass |

## Severity breakdown

Counts by severity, highest impact first.

| Severity | Count | What it means |
|---|---:|---|
| critical | 0 | Blocks a person from completing the task |
| serious | 0 | Major barrier with a difficult workaround |
| moderate | 2 | Real friction, workaround exists |
| minor | 0 | Noticeable but rarely blocking |

## Findings

2 findings, ordered by severity then by rule.

### Moderate (2)

Each row names the rule, the criterion it fails, where it is, and what to change.

| Rule | WCAG | Location | Problem | Fix |
|---|---|---|---|---|
| `DESKTOP-API-001` | 4.1.3 AA | girotron_desktop.c:659-675 | The changing mouse state and event count are drawn only as framebuffer pixels, so assistive technology cannot discover or receive updates to this status. | Expose the status through an accessibility API supported by the target platform, with programmatically available mouse state and event count; announce meaningful state changes without moving focus. |
| `DESKTOP-TEXT-001` | 1.4.4 AA | girotron_desktop.c:659-675 | The fixed-size status text is not resizable and can be clipped at the supported minimum screen width. | Support user-adjustable text scaling and ensure the complete status remains available at larger text sizes and narrow resolutions, for example by wrapping or providing a separately navigable status view. |

## Remediation priorities

The remaining 2 moderate and minor findings can follow in normal work.

## What passed

1 checks ran and found nothing.

- The wording distinguishes mouse descriptor-open state from the separately labeled received-event count.

## Needs a human

Items a skill could not decide, or could not check automatically.

- **desktop-a11y-specialist**: Static source review only; runtime testing with a screen reader or magnifier was not performed.

## Next steps

1. Keep the current checks in continuous integration so this does not regress.
2. Re-audit when the interface changes materially, or quarterly.
3. Confirm the automated result with a manual screen reader and keyboard pass.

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
      "rule": "DESKTOP-API-001",
      "wcag": "4.1.3 AA",
      "severity": "moderate",
      "location": "girotron_desktop.c:659-675",
      "summary": "The changing mouse state and event count are drawn only as framebuffer pixels, so assistive technology cannot discover or receive updates to this status.",
      "fix": "Expose the status through an accessibility API supported by the target platform, with programmatically available mouse state and event count; announce meaningful state changes without moving focus.",
      "evidence": "draw_desktop() formats status_line and passes it to draw_text(); no accessible status interface is exposed.",
      "foundBy": [
        "desktop-a11y-specialist"
      ]
    },
    {
      "rule": "DESKTOP-TEXT-001",
      "wcag": "1.4.4 AA",
      "severity": "moderate",
      "location": "girotron_desktop.c:659-675",
      "summary": "The fixed-size status text is not resizable and can be clipped at the supported minimum screen width.",
      "fix": "Support user-adjustable text scaling and ensure the complete status remains available at larger text sizes and narrow resolutions, for example by wrapping or providing a separately navigable status view.",
      "evidence": "The status uses scale 1 bitmap text and has no wrapping; the default line is about 86 characters, or 516 pixels at 6 pixels per character, exceeding the 480-pixel minimum display width.",
      "foundBy": [
        "desktop-a11y-specialist"
      ]
    }
  ],
  "passed": [
    "The wording distinguishes mouse descriptor-open state from the separately labeled received-event count."
  ],
  "notes": [
    {
      "skill": "desktop-a11y-specialist",
      "note": "Static source review only; runtime testing with a screen reader or magnifier was not performed."
    }
  ],
  "counts": {
    "critical": 0,
    "serious": 0,
    "moderate": 2,
    "minor": 0
  },
  "components": [],
  "score": 92,
  "grade": "A",
  "penalty": 4,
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