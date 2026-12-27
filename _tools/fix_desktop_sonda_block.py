"""Corrige o bloco `sonda` do console no girotron_desktop.c.

Problemas encontrados na revisao (2026-12-18):
  * os textos usavam "\\\\n" (barra invertida literal) em vez de "\\n";
  * o filho nao redireccionava stdout/stderr para o ficheiro do slot, logo a
    saida da sonda nunca aparecia no console (console_poll le esse ficheiro);
  * o filho nao ficava em window->console_pid, logo nunca era recolhido por
    console_reap (ficava zombie) e o console_running nao era ligado.

O bloco novo usa o mesmo mecanismo dos comandos externos: output_path/exit_path
do slot, fork, redireccao no filho, execl("/usr/bin/sonda") e recolha por
waitpid(WNOHANG) no ciclo principal. O console_probe embutido (botao PROBE)
nao e' tocado.
"""
from pathlib import Path

PATH = Path(r"C:\Users\Windows\Downloads\projetos\girotron-minix\minix"
            r"\commands\girotron\girotron_desktop.c")

text = PATH.read_text(encoding="utf-8", errors="replace")
crlf = "\r\n" in text
text = text.replace("\r\n", "\n")

start_marker = ('    /* Comando embutido: a sonda agora e\' um binario '
                'independente /usr/bin/sonda')
start = text.find(start_marker)
assert start != -1, "comentario inicial do bloco sonda nao encontrado"

tail_marker = "\n    }\n    /* ping / corrigir / formate: tambem embutidos"
tail = text.find(tail_marker, start)
assert tail != -1, "fim do bloco sonda nao encontrado"
end = tail + len("\n    }\n")

replacement = '''    /* Sonda: binario independente /usr/bin/sonda (minix/commands/girotron_sonda)
     * que so' le os registos de /var/run e escreve o relatorio no clipboard.
     * O console lanca-o como os comandos externos: a saida vai para o ficheiro
     * do slot (console_poll le-o) e o filho e' recolhido por console_reap com
     * waitpid(WNOHANG) -- o ciclo da interface nunca espera por ele. */
    if (strcmp(command, "sonda") == 0) {
        console_output_paths(slot, output_path, sizeof(output_path),
            exit_path, sizeof(exit_path));
        unlink(output_path);
        unlink(exit_path);
        child = fork();
        if (child < 0) {
            console_text_append_text(slot,
                "\\n[sonda] erro: nao foi possivel criar processo\\n");
            snprintf(window->result, sizeof(window->result),
                "Falha ao lancar /usr/bin/sonda (errno %d).", errno);
            dirty = 1;
            return;
        }
        if (child == 0) {
            int console_out;

            console_out = open(output_path, O_WRONLY | O_CREAT | O_TRUNC,
                0644);
            if (console_out >= 0) {
                dup2(console_out, STDOUT_FILENO);
                dup2(console_out, STDERR_FILENO);
                close(console_out);
            }
            execl("/usr/bin/sonda", "sonda", (char *)NULL);
            _exit(127);
        }
        window->console_pid = child;
        window->console_running = 1;
        window->console_read_offset = 0;
        window->console_scroll = 0;
        window->console_input[0] = '\\0';
        window->console_input_length = 0;
        window->console_args[0] = '\\0';
        window->console_args_length = 0;
        window->console_line = 0;
        console_text_append_text(slot,
            "\\n$ sonda (binario /usr/bin/sonda, leitura de /var/run)\\n");
        snprintf(window->result, sizeof(window->result),
            "Sonda a correr (pid %d). O relatorio fica em "
            "/var/run/girotron-clipboard.txt.", (int)child);
        dirty = 1;
        return;
    }
'''

text = text[:start] + replacement + text[end:]
if crlf:
    text = text.replace("\n", "\r\n")
PATH.write_text(text, encoding="utf-8", newline="")
print("bloco sonda do console corrigido")