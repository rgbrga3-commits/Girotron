/*
 * Gestor de pacotes do GiroTron — o que o comando `pkgin` do terminal executa
 * quando nao existe um pkgin externo.
 *
 * Porque nao e o pkgin do pkgsrc: o pkgin verdadeiro precisa de SQLite e de um
 * repositorio com pacotes MINIX, que nao existem. O que existe (e o que aqui se
 * usa) e o formato de pacote que o pkgsrc tambem usa: um tar+gzip. Este gestor
 * descarrega, descomprime, extrai e regista o que instalou; nao corre scripts
 * de instalacao (+INSTALL) — isso esta dito na saida do comando para ninguem
 * pensar que um pacote fez mais do que aquilo.
 *
 * Configuracao: /etc/girotron/pkgin.conf
 *     repositorio http://maquina/pasta      (obrigatorio; so http, sem TLS)
 *     prefixo /usr/pkg                      (opcional, por omissao /usr/pkg)
 *
 * Indice (o ficheiro que o `update` descarrega):
 *     # comentario
 *     nome versao tamanho ficheiro
 * Pode ser gerado a partir de uma arvore de pacotes com duas linhas de shell.
 */
#ifndef GIROTRON_PKG_H
#define GIROTRON_PKG_H

#include <stdio.h>

/* Corre um subcomando (update, list, search, install, remove, installed).
 * Escreve a saida em `out`. Devolve 0 em sucesso. */
int gpkgin_main(int argument_count, char **arguments, FILE *out);

#endif /* GIROTRON_PKG_H */