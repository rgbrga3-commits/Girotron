from pathlib import Path

P = Path('/mnt/c/Users/Windows/Downloads/projetos/girotron-minix')

# 1) Servico: caminho local (RAM-root/memory) primeiro + nome por omissao.
m = P / 'minix/commands/girotron_llm/girotron_llm_main.c'
s = m.read_text()
s = s.replace('stories15M.bin', 'TinyChat15M.bin')
if 'char local[192];' not in s:
    block = (
        '    char local[192];\n'
        '\n'
        '    /* Modelo embutido na RAM-root (memory): usado directamente, sem\n'
        '     * copia para /tmp nem leitura da FAT. E o caminho por omissao. */\n'
        '    snprintf(local, sizeof local, "/usr/bin/%s", name);\n'
        '    if (stat(local, &st) == 0 && S_ISREG(st.st_mode)) {\n'
        '        if (stat(tok, &st) != 0)\n'
        '            tok = "/tmp/girotron-llm/tokenizer.bin";\n'
        '        fprintf(stderr,\n'
        '            "girotron_llm: modelo embutido %s (tokenizer %s)\\n",\n'
        '            local, tok);\n'
        '        return serve(local, (char *)tok);\n'
        '    }\n'
        '\n'
    )
    anchor = '    mkdir("/tmp/girotron-llm", 0700);'
    s = s.replace(anchor, block + anchor, 1)
m.write_text(s)

# 2) Desktop: nome do modelo por omissao.
d = P / 'minix/commands/girotron/girotron_desktop.c'
t = d.read_text()
t = t.replace('stories15M.bin', 'TinyChat15M.bin')
d.write_text(t)

# 3) Make-Llama2Image.sh: embutir o modelo na RAM-root.
mi = P / '_tools/Make-Llama2Image.sh'
mi_text = mi.read_text()
if 'TinyChat15M.bin' not in mi_text:
    step = (
        'MODEL=$T/models/TinyChat15M.bin\n'
        'if [ -f "$MODEL" ]; then\n'
        '    echo "== embutir TinyChat15M.bin (/usr/bin/TinyChat15M.bin) =="\n'
        '    python3 Patch-GiroTron-RamRootFile.py --add "$CUR" \\\n'
        '        usr/bin/TinyChat15M.bin "$MODEL" /tmp/llama-root-model.mfs 644\n'
        '    CUR=/tmp/llama-root-model.mfs\n'
        'fi\n'
        '\n'
    )
    anchor2 = 'echo "== substituir o modulo de memoria e gravar a imagem =="'
    mi_text = mi_text.replace(anchor2, step + anchor2, 1)
    mi.write_text(mi_text)

print('TINYCHAT PATCH OK')
