/*
 * girotron_pkgin - binario standalone do gestor de pacotes do GiroTron.
 *
 * Reutiliza o nucleo embutido (girotron_pkg.c: http + tar/gzip, sem TLS,
 * sem scripts +INSTALL) com a CLI do pkgsrc/pkgin. Como binario proprio,
 * pode correr:
 *   - na Shell colorida (canal capturado ou PTY byte-a-byte),
 *   - a partir do Eolita (associacao por extensao),
 *   - directamente no console (`pkgin update` etc.).
 *
 * Configuracao: /etc/girotron/pkgin.conf  (repositorio http://..., prefixo)
 * Rede continua MANUAL: e' preciso `inet`/`rede` antes de update/install.
 */
#include <stdio.h>

#include "girotron_pkg.h"

int main(int argument_count, char **arguments)
{
    return gpkgin_main(argument_count, arguments, stdout);
}
