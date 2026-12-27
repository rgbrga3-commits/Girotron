#!/bin/sh
# Porte do llama2 (llama2.c) para o GiroTron: prepara o modulo binario
# independente (estilo KolibriOS) em minix/commands/girotron_llm/.
#
#   1. cria a pasta do modulo
#   2. copia as camadas ja existentes (UP de IA no girotron)
#   3. baixa o run.c do llama2.c (karpathy)
#   4. normaliza tudo para LF (o nbmake do MINIX nao aceita CRLF)
set -eu

SRC='/mnt/c/Users/Windows/Documents/para IA no Minix/UP de IA no girotron/UP de IA no girotron'
DST='/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/commands/girotron_llm'

mkdir -p "$DST"

cp "$SRC/girotron_attention.h" \
   "$SRC/girotron_llm.h" \
   "$SRC/girotron_llm_client.c" \
   "$SRC/girotron_llm_hdc_context.h" \
   "$SRC/girotron_llm_sampler.h" \
   "$SRC/girotron_llm_service.c" \
   "$SRC/Makefile.girotron_llm" \
   "$SRC/PLANO-LLM.md" \
   "$DST/"

if [ ! -f "$DST/run.c" ]; then
    curl -fsSL https://raw.githubusercontent.com/karpathy/llama2.c/master/run.c \
        -o "$DST/run.c"
fi

for f in "$DST"/*.h "$DST"/*.c "$DST"/*.md; do
    sed -i 's/\r$//' "$f"
done

echo "== conteudo do modulo =="
ls -l "$DST"
echo "== run.c =="
sha256sum "$DST/run.c"
