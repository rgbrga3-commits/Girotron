#!/bin/sh
# Sonda o teste host do llama2: processos, endpoint e RESPOSTA.TXT.
echo "== PROC =="
ps -ef | grep girotron_llm_host | grep -v grep
echo "== ENDPOINT =="
ls -l /var/run/girotron-llm.endpoint 2>/dev/null
echo "== RESPOSTA.TXT =="
MTOOLS_SKIP_CHECK=1 mtype -i /tmp/giro-llm-part.img ::RESPOSTA.TXT 2>/dev/null ||
    echo "sem_resposta"