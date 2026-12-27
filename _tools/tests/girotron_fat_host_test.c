/* Teste host da biblioteca FAT do GiroTron (Linux/WSL, nao corre no MINIX).
 *
 * Uso: fat_test <imagem>
 *
 * Monta a imagem, percorre a raiz, le um ficheiro conhecido e exercita o
 * caminho de escrita (criar, escrever no meio, truncar, renomear, apagar,
 * criar pasta). A consistencia final e validada pelo script com fsck.vfat.
 */
#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "girotron_fat.h"

static int failures;
static int checks;

static void check(int condition, const char *what)
{
    checks++;
    if (condition)
        printf("ok    %s\n", what);
    else {
        printf("FALHA %s\n", what);
        failures++;
    }
}

static int open_image(const char *path)
{
    int fd = open(path, O_RDWR);

    if (fd < 0) {
        perror(path);
        exit(2);
    }
    return fd;
}

/* ------------------- Poke de baixo nivel (disco avariado) ----------------- */
/* O teste escreve diretamente no ficheiro-imagem para criar os defeitos que o
 * gfat_repair tem de encontrar: e o unico sítio onde se pode partir o volume de
 * proposito. */

static int poke(int fd, uint64_t offset, const void *bytes, size_t length)
{
    return pwrite(fd, bytes, length, (off_t)offset) == (ssize_t)length ? 0 : -1;
}

static int peek(int fd, uint64_t offset, void *bytes, size_t length)
{
    return pread(fd, bytes, length, (off_t)offset) == (ssize_t)length ? 0 : -1;
}

/* Escreve a entrada `cluster` da FAT `fat_index` (0 = FAT#0, 1 = FAT#1). */
static int poke_fat_entry(int fd, const gfat_t *fs, int fat_index,
    uint32_t cluster, uint32_t value)
{
    uint8_t buffer[512];
    uint64_t lba;
    uint32_t offset;

    if (fs->bytes_per_sector > sizeof(buffer))
        return -1;
    if (fs->fat_bits == 32) {
        lba = fs->fat_lba + (uint64_t)fat_index * fs->fat_sectors +
            (uint64_t)(cluster * 4) / fs->bytes_per_sector;
        offset = (cluster * 4) % fs->bytes_per_sector;
        if (peek(fd, lba * fs->bytes_per_sector, buffer,
                fs->bytes_per_sector) != 0)
            return -1;
        buffer[offset] = (uint8_t)(value & 0xFF);
        buffer[offset + 1] = (uint8_t)((value >> 8) & 0xFF);
        buffer[offset + 2] = (uint8_t)((value >> 16) & 0xFF);
        buffer[offset + 3] = (uint8_t)((value >> 24) & 0xFF);
    } else if (fs->fat_bits == 16) {
        lba = fs->fat_lba + (uint64_t)fat_index * fs->fat_sectors +
            (uint64_t)(cluster * 2) / fs->bytes_per_sector;
        offset = (cluster * 2) % fs->bytes_per_sector;
        if (peek(fd, lba * fs->bytes_per_sector, buffer,
                fs->bytes_per_sector) != 0)
            return -1;
        buffer[offset] = (uint8_t)(value & 0xFF);
        buffer[offset + 1] = (uint8_t)((value >> 8) & 0xFF);
    } else
        return -1;                   /* FAT12: o par de 1.5 bytes fica de fora */
    return poke(fd, lba * fs->bytes_per_sector, buffer, fs->bytes_per_sector);
}

/* Primeiro cluster livre da FAT#0 (o que se vai marcar como perdido). */
static int find_free_cluster(int fd, const gfat_t *fs, uint32_t *found)
{
    uint8_t buffer[512];
    uint32_t cluster;

    if (fs->bytes_per_sector > sizeof(buffer))
        return -1;
    for (cluster = 2; cluster <= fs->max_cluster; cluster++) {
        uint64_t lba;
        uint32_t offset;
        uint32_t value;

        if (fs->fat_bits == 32) {
            lba = fs->fat_lba + (uint64_t)(cluster * 4) / fs->bytes_per_sector;
            offset = (cluster * 4) % fs->bytes_per_sector;
        } else if (fs->fat_bits == 16) {
            lba = fs->fat_lba + (uint64_t)(cluster * 2) / fs->bytes_per_sector;
            offset = (cluster * 2) % fs->bytes_per_sector;
        } else
            return -1;
        if (peek(fd, lba * fs->bytes_per_sector, buffer,
                fs->bytes_per_sector) != 0)
            return -1;
        if (fs->fat_bits == 32)
            value = (uint32_t)buffer[offset] |
                ((uint32_t)buffer[offset + 1] << 8) |
                ((uint32_t)buffer[offset + 2] << 16) |
                ((uint32_t)buffer[offset + 3] << 24);
        else
            value = (uint32_t)buffer[offset] |
                ((uint32_t)buffer[offset + 1] << 8);
        if (value == 0) {
            *found = cluster;
            return 0;
        }
    }
    return -1;
}

static void dump_dir(gfat_t *fs, uint32_t cluster, const char *title)
{
    gfat_dir_t dir;
    gfat_dirent_t entry;
    int result;

    printf("conteudo de %s (cluster %u):\n", title, cluster);
    result = gfat_dir_open(fs, cluster, &dir);
    if (result != 0) {
        printf("  FALHA abrir (erro %d)\n", result);
        failures++;
        return;
    }
    for (;;) {
        result = gfat_dir_next(&dir, &entry);
        if (result < 0) {
            printf("  FALHA listar (erro %d)\n", result);
            failures++;
            return;
        }
        if (result == 0)
            break;
        printf("  %c [%s] curto=[%s] %u bytes\n",
            (entry.attr & GFAT_ATTR_DIRECTORY) ? 'd' : '-', entry.name,
            entry.short_name, entry.size);
    }
}

static void dump_root(gfat_t *fs)
{
    gfat_dir_t dir;
    gfat_dirent_t entry;
    int result;

    result = gfat_dir_open(fs, GFAT_ROOT, &dir);
    if (result != 0) {
        printf("FALHA abrir a raiz (erro %d)\n", result);
        failures++;
        return;
    }
    for (;;) {
        result = gfat_dir_next(&dir, &entry);
        if (result < 0) {
            printf("FALHA listar a raiz (erro %d)\n", result);
            failures++;
            return;
        }
        if (result == 0)
            break;
        printf("  %c %-30s %8u  curto=%s\n",
            (entry.attr & GFAT_ATTR_DIRECTORY) ? 'd' : '-', entry.name,
            entry.size, entry.short_name);
    }
}

static int read_whole(gfat_t *fs, const gfat_dirent_t *entry, char *buffer,
    size_t capacity)
{
    int bytes = gfat_read(fs, entry, 0, buffer, (uint32_t)(capacity - 1));

    if (bytes < 0)
        return bytes;
    buffer[bytes] = '\0';
    return bytes;
}

int main(int argc, char **argv)
{
    gfat_t fs;
    gfat_dirent_t entry;
    gfat_dirent_t probe;
    char buffer[4096];
    char label[64];
    uint64_t total = 0;
    uint64_t free_bytes = 0;
    int fd;
    int result;

    if (argc != 2) {
        fprintf(stderr, "uso: %s <imagem>\n", argv[0]);
        return 2;
    }
    fd = open_image(argv[1]);
    result = gfat_mount(&fs, fd, 1, 0);
    check(result == 0, "gfat_mount");
    if (result != 0) {
        printf("erro de montagem: %d\n", result);
        return 1;
    }
    printf("volume: %s  setor=%u  cluster=%u  fat_bits=%d  clusters=%u\n",
        gfat_type_name(&fs), fs.bytes_per_sector, fs.cluster_bytes,
        fs.fat_bits, fs.total_clusters);
    result = gfat_volume_info(&fs, label, sizeof(label), &total, &free_bytes);
    check(result == 0, "gfat_volume_info");
    printf("rotulo=\"%s\" total=%llu livres=%llu\n", label,
        (unsigned long long)total, (unsigned long long)free_bytes);
    check(total > 0, "tamanho do volume > 0");
    check(free_bytes > 0, "espaco livre > 0");

    printf("raiz antes:\n");
    dump_root(&fs);
    {
        int i;
        char boundary_name[64];
        for (i = 0; i < 24; i++) {
            snprintf(boundary_name, sizeof(boundary_name),
                "fronteira setor longo %02d.txt", i);
            check(gfat_create(&fs, GFAT_ROOT, boundary_name, 0, &probe) == 0,
                "criar LFN apos fronteira de setor");
        }
        for (i = 0; i < 24; i++) {
            snprintf(boundary_name, sizeof(boundary_name),
                "fronteira setor longo %02d.txt", i);
            check(gfat_dir_find(&fs, GFAT_ROOT, boundary_name, &probe) == 0,
                "LFN visivel sem ignorar marcador de fim");
        }
    }
    result = gfat_dir_find(&fs, GFAT_ROOT, "LEIAME.TXT", &entry);
    check(result == 0, "encontrar o ficheiro semeado LEIAME.TXT");
    if (result == 0) {
        int bytes = read_whole(&fs, &entry, buffer, sizeof(buffer));

        check(bytes > 0, "ler LEIAME.TXT");
        check(strstr(buffer, "GiroTron") != NULL, "conteudo de LEIAME.TXT");
        printf("  LEIAME.TXT -> \"%s\"\n", buffer);
    }
    result = gfat_dir_find(&fs, GFAT_ROOT, "pasta", &entry);
    check(result == 0, "encontrar o diretorio semeado pasta");

    /* Criar, escrever, ler de volta. */
    result = gfat_create(&fs, GFAT_ROOT, "Novo ficheiro de teste.txt", 0,
        &entry);
    check(result == 0, "gfat_create de ficheiro novo");
    if (result == 0) {
        const char *text = "linha um\nlinha dois\nlinha tres\n";
        int written = gfat_write(&fs, &entry, 0, text, (uint32_t)strlen(text));

        check(written == (int)strlen(text), "gfat_write inicial");
        result = gfat_dir_find(&fs, GFAT_ROOT, "Novo ficheiro de teste.txt",
            &probe);
        check(result == 0, "reencontrar o ficheiro novo");
        if (result == 0) {
            int bytes = read_whole(&fs, &probe, buffer, sizeof(buffer));

            check(bytes == (int)strlen(text), "tamanho apos escrita");
            check(strcmp(buffer, text) == 0, "conteudo apos escrita");
        }
        /* Escrita no meio: exercita ler-modificar-escrever do setor. */
        result = gfat_write(&fs, &entry, 9, "DOIS", 4);
        check(result == 4, "gfat_write no meio (offset 9)");
        result = gfat_dir_find(&fs, GFAT_ROOT, "Novo ficheiro de teste.txt",
            &probe);
        if (result == 0) {
            int bytes = read_whole(&fs, &probe, buffer, sizeof(buffer));

            check(bytes > 0 &&
                strcmp(buffer, "linha um\nDOISa dois\nlinha tres\n") == 0,
                "conteudo apos escrita parcial");
            printf("  apos patch -> \"%s\"\n", buffer);
        }
        /* Escrever alem do fim: exercita a alocacao de clusters. */
        result = gfat_write(&fs, &probe, 4096, "FIM", 3);
        check(result == 3, "gfat_write alem do fim");
        if (result == 3) {
            int bytes = gfat_read(&fs, &probe, 4096, buffer, 3);

            check(bytes == 3 && memcmp(buffer, "FIM", 3) == 0,
                "ler de volta os bytes no fim");
        }
        result = gfat_truncate(&fs, &probe);
        check(result == 0, "gfat_truncate");
        check(probe.size == 0, "tamanho a zero apos truncate");
        result = gfat_dir_find(&fs, GFAT_ROOT, "Novo ficheiro de teste.txt",
            &probe);
        check(result == 0 && probe.size == 0, "tamanho persistido a zero");
        result = gfat_rename(&fs, GFAT_ROOT, "Novo ficheiro de teste.txt",
            "Novo FICHEIRO de teste.txt");
        check(result == 0, "gfat_rename (mesmo nome 8.3)");
        check(gfat_dir_find(&fs, GFAT_ROOT, "Novo FICHEIRO de teste.txt",
            &probe) == 0, "nome novo visivel");
    }

    /* Renomear para um nome curto diferente e apagar. */
    result = gfat_rename(&fs, GFAT_ROOT, "Novo FICHEIRO de teste.txt",
        "outro nome completamente diferente.bin");
    check(result == 0, "gfat_rename (nome 8.3 novo)");
    check(gfat_dir_find(&fs, GFAT_ROOT,
        "outro nome completamente diferente.bin", &probe) == 0,
        "segundo nome novo visivel");
    result = gfat_remove(&fs, GFAT_ROOT,
        "outro nome completamente diferente.bin");
    check(result == 0, "gfat_remove de ficheiro");
    check(gfat_dir_find(&fs, GFAT_ROOT,
        "outro nome completamente diferente.bin", &probe) == -ENOENT,
        "ficheiro removido");

    /* Diretorios. */
    result = gfat_create(&fs, GFAT_ROOT, "Pasta Nova", 1, &entry);
    check(result == 0, "criar diretorio");
    if (result == 0) {
        uint32_t dirs = 0;
        uint32_t files = 0;

        check((entry.attr & GFAT_ATTR_DIRECTORY) != 0,
            "atributo de diretorio");
        result = gfat_create(&fs, entry.first_cluster, "dentro.txt", 0,
            &probe);
        check(result == 0, "criar ficheiro dentro da pasta");
        if (result != 0)
            printf("   [gfat_create dentro -> %d]\n", result);
        if (result == 0)
            check(gfat_write(&fs, &probe, 0, "abc", 3) == 3,
                "escrever dentro da pasta");
        result = gfat_dir_count(&fs, entry.first_cluster, &dirs, &files);
        check(result == 0 && files == 1, "contagem dentro da pasta = 1");
        /* O conteudo da pasta, enquanto ela existe (a variavel `entry` e
         * reutilizada mais adiante pelos ficheiros da sonda). */
        dump_dir(&fs, entry.first_cluster, "pasta criada");
        result = gfat_lookup(&fs, GFAT_ROOT, "Pasta Nova/dentro.txt", &probe);
        check(result == 0, "gfat_lookup com caminho");
        result = gfat_lookup(&fs, GFAT_ROOT, "Pasta Nova/..", &probe);
        check(result == 0 || result == -ENOENT, "gfat_lookup com \"..\"");
        result = gfat_remove(&fs, GFAT_ROOT, "Pasta Nova");
        check(result == -ENOTEMPTY, "recusar apagar pasta com conteudo");
        result = gfat_remove(&fs, entry.first_cluster, "dentro.txt");
        check(result == 0, "apagar ficheiro de dentro da pasta");
        result = gfat_remove(&fs, GFAT_ROOT, "Pasta Nova");
        check(result == 0, "apagar pasta vazia");
    }

    /* ------------------------------------------------------------------
     * Sonda GiroTron no FAT32: e o ficheiro que o utilizador leva para o
     * Windows. Grava-se em blocos de 4 kB (caminho antigo, em append) e de
     * uma so vez (caminho novo), e no fim compara-se byte a byte o que esta
     * no disco com o que se quis gravar. O fsck.vfat do script confirma o
     * resto: cadeia, tamanho no diretorio, FSInfo e FAT#1 == FAT#0.
     * ------------------------------------------------------------------ */
    {
        static char escrito[24576];
        static char lido[24576];
        size_t index;

        for (index = 0; index < sizeof(escrito); index++)
            escrito[index] = (index % 64) == 63 ? '\n' :
                (char)('a' + (index % 26));

        result = gfat_create(&fs, GFAT_ROOT, "sonda.txt", 0, &entry);
        check(result == 0, "criar sonda.txt");
        if (result == 0) {
            size_t offset;
            int ok = 1;

            for (offset = 0; offset < sizeof(escrito); offset += 4096) {
                if (gfat_write(&fs, &entry, offset, escrito + offset, 4096)
                        != 4096)
                    ok = 0;
            }
            check(ok, "escrever sonda.txt em blocos de 4 kB");
            check(entry.size == sizeof(escrito), "tamanho de sonda.txt");
            result = gfat_dir_find(&fs, GFAT_ROOT, "sonda.txt", &probe);
            check(result == 0 && probe.size == sizeof(escrito),
                "tamanho de sonda.txt persistido no diretorio");
            if (result == 0) {
                memset(lido, 0, sizeof(lido));
                result = gfat_read(&fs, &probe, 0, lido,
                    (uint32_t)sizeof(lido));
                check(result == (int)sizeof(lido) &&
                    memcmp(lido, escrito, sizeof(lido)) == 0,
                    "sonda.txt igual ao que foi escrito");
            }
        }
        result = gfat_create(&fs, GFAT_ROOT, "sonda-unico.txt", 0, &entry);
        check(result == 0, "criar sonda-unico.txt");
        if (result == 0) {
            check(gfat_write(&fs, &entry, 0, escrito, 20000) == 20000,
                "escrever sonda-unico.txt de uma so vez");
            result = gfat_dir_find(&fs, GFAT_ROOT, "sonda-unico.txt", &probe);
            check(result == 0 && probe.size == 20000,
                "tamanho de sonda-unico.txt persistido");
        }
        {
            char caminho[512];
            FILE *saida;

            snprintf(caminho, sizeof(caminho), "%s.esperado", argv[1]);
            saida = fopen(caminho, "wb");
            if (saida != NULL) {
                fwrite(escrito, 1, sizeof(escrito), saida);
                fclose(saida);
            }
        }
    }

    printf("raiz depois:\n");
    dump_root(&fs);
    check(gfat_sync(&fs) == 0, "gfat_sync");
    /*
     * Estado do volume como o Windows 10 o ve (o que faz correr o chkdsk):
     * tem de ficar limpo, com as FATs iguais, sem clusters perdidos, com todas
     * as cadeias do tamanho certo e o FSInfo a bater com a FAT.
     */
    {
        gfat_status_t status;

        memset(&status, 0, sizeof(status));
        check(gfat_status(&fs, &status) == 0, "gfat_status");
        check(status.files > 0, "gfat_status ve ficheiros");
        check(status.fats_differ == 0, "FAT#1 == FAT#0");
        check(status.lost_clusters == 0, "sem clusters perdidos");
        check(status.bad_chains == 0, "cadeias do tamanho dos ficheiros");
        check(status.free_fsinfo == 0xFFFFFFFFu ||
                status.free_fsinfo == status.free_fat,
            "FSInfo livre == FAT livre");
        check(gfat_mark_clean(&fs) == 0, "gfat_mark_clean");
        check(gfat_sync(&fs) == 0, "gfat_sync depois de marcar limpo");
        check(gfat_status(&fs, &status) == 0 && status.dirty == 0,
            "volume marcado limpo (sem chkdsk ao ligar ao Windows)");
    }
    /*
     * ===================== scandisk: sujar e corrigir =====================
     * E o que o `corrigir` do console e o botao CR do Eolita fazem: bits de
     * estado em FAT[1], espelho da FAT, clusters perdidos e FSInfo.
     */
    {
        gfat_status_t antes;
        gfat_status_t depois;
        gfat_repair_t reparacao;
        gfat_repair_t segundo;
        uint32_t estado = 0;             /* FAT[1] sem bits: sujo */
        uint32_t limpo = fs.fat_bits == 32 ? 0x0FFFFFFFu :
            (fs.fat_bits == 16 ? 0xFFFFu : 0xFFFu);
        uint32_t eoc = fs.fat_bits == 32 ? 0x0FFFFFFFu : 0xFFFFu;
        int fat_index;

        printf("\n== scandisk (gfat_repair) ==\n");
        memset(&antes, 0, sizeof(antes));
        check(gfat_status(&fs, &antes) == 0, "estado limpo antes de sujar");
        if (fs.fat_bits == 12) {
            /* No FAT12 o par de 1.5 bytes nao se escreve a mao: confirma-se so
             * que corrigir nao estraga um volume sao. */
            memset(&reparacao, 0, sizeof(reparacao));
            check(gfat_repair(&fs, &reparacao) == 0, "gfat_repair em FAT12");
            memset(&depois, 0, sizeof(depois));
            check(gfat_status(&fs, &depois) == 0 &&
                depois.lost_clusters == 0 && depois.fats_differ == 0,
                "FAT12 continua consistente");
        } else {
            uint32_t perdido = 0;

            /* 1. FAT[1] sem o bit de encerrado limpo e com o de erro posto */
            for (fat_index = 0; fat_index < (int)fs.num_fats; fat_index++)
                check(poke_fat_entry(fd, &fs, fat_index, 1, estado) == 0,
                    "escrever FAT[1] suja");
            /* 2. FAT#1 com outro valor: espelho quebrado */
            if (fs.num_fats > 1)
                check(poke_fat_entry(fd, &fs, 1, 1, estado | limpo) == 0,
                    "quebrar o espelho da FAT");
            /* 3. um cluster alocado que nenhuma cadeia usa */
            check(find_free_cluster(fd, &fs, &perdido) == 0,
                "encontrar um cluster livre para perder");
            for (fat_index = 0; fat_index < (int)fs.num_fats; fat_index++)
                check(poke_fat_entry(fd, &fs, fat_index, perdido, eoc) == 0,
                    "marcar o cluster como perdido");
            /* 4. FSInfo com a contagem errada (so a FAT32 tem FSInfo) */
            if (fs.fsinfo_lba >= 0) {
                uint8_t buraco[4];

                buraco[0] = 0x39;
                buraco[1] = 0x30;
                buraco[2] = 0x00;
                buraco[3] = 0x00;         /* 12345 livres: mentira */
                check(poke(fd, (uint64_t)fs.fsinfo_lba *
                        fs.bytes_per_sector + 488, buraco, 4) == 0,
                    "estragar a contagem do FSInfo");
            }
            memset(&antes, 0, sizeof(antes));
            check(gfat_status(&fs, &antes) == 0, "estado depois de sujar");
            check(antes.dirty == 1, "detecta o bit de encerrado limpo em falta");
            check(antes.fats_differ == 1, "detecta o espelho diferente");
            check(antes.lost_clusters == 1, "ve 1 cluster perdido");
            memset(&reparacao, 0, sizeof(reparacao));
            check(gfat_repair(&fs, &reparacao) == 0, "gfat_repair");
            check(reparacao.mirror_fixed == 1,
                "reparacao copiou a FAT#0 para a FAT#1");
            check(reparacao.clean_bit_fixed == 1,
                "reparacao pos o bit de encerrado limpo");
            check(reparacao.state_fixed == 1,
                "reparacao repoe FAT[1] no valor canonico");
            check(reparacao.freed_clusters == 1,
                "reparacao libertou o cluster perdido");
            check(reparacao.fsinfo_fixed == (fs.fsinfo_lba >= 0 ? 1 : 0),
                "reparacao corrigiu o FSInfo");
            memset(&depois, 0, sizeof(depois));
            check(gfat_status(&fs, &depois) == 0, "estado depois de corrigir");
            check(depois.dirty == 0, "volume limpo depois de corrigir");
            check(depois.fats_differ == 0, "espelho igual depois de corrigir");
            check(depois.lost_clusters == 0,
                "sem clusters perdidos depois de corrigir");
            check(depois.free_fsinfo == 0xFFFFFFFFu ||
                depois.free_fsinfo == depois.free_fat,
                "FSInfo a bater com a FAT depois de corrigir");
            memset(&segundo, 0, sizeof(segundo));
            check(gfat_repair(&fs, &segundo) == 0 &&
                segundo.mirror_fixed == 0 && segundo.freed_clusters == 0 &&
                segundo.fsinfo_fixed == 0,
                "corrigir outra vez nao faz mais nada");
        }
    }
    /*
     * ========================= formatar (gfat_format) =====================
     * Formata ficheiros novos e verifica o que ficou no disco. O fsck.vfat do
     * script confirma depois por fora -- e o que o Windows faria.
     */
    {
        static const struct {
            const char *nome;
            int pedido;          /* 0 = escolher pelo tamanho */
            uint64_t bytes;
            int esperado;
        } casos[] = {
            { "formatado-fat32.img", 32, (uint64_t)64 * 1024 * 1024, 32 },
            { "formatado-auto16.img", 0, (uint64_t)32 * 1024 * 1024, 16 },
            { "formatado-auto12.img", 0, (uint64_t)1 * 1024 * 1024, 12 }
        };
        size_t caso;

        printf("\n== formatar (gfat_format) ==\n");
        for (caso = 0; caso < sizeof(casos) / sizeof(casos[0]); caso++) {
            gfat_format_t options;
            gfat_t novo;
            gfat_dirent_t criado;
            gfat_status_t status;
            gfat_repair_t reparacao;
            char etiqueta[32];
            uint64_t total = 0;
            uint64_t livres = 0;
            int novo_fd;

            printf("-- %s --\n", casos[caso].nome);
            novo_fd = open(casos[caso].nome, O_RDWR | O_CREAT | O_TRUNC, 0644);
            check(novo_fd >= 0, "criar o ficheiro a formatar");
            if (novo_fd < 0)
                continue;
            check(ftruncate(novo_fd, (off_t)casos[caso].bytes) == 0,
                "dimensionar o volume de teste");
            memset(&options, 0, sizeof(options));
            options.fat_bits = casos[caso].pedido;
            snprintf(options.label, sizeof(options.label), "GIROTRON");
            check(gfat_format(novo_fd, casos[caso].bytes / 512, &options) == 0,
                "gfat_format");
            memset(&novo, 0, sizeof(novo));
            check(gfat_mount(&novo, novo_fd, 1, 0) == 0,
                "montar o volume formatado");
            check(novo.fat_bits == casos[caso].esperado, "tipo escolhido");
            etiqueta[0] = '\0';
            check(gfat_volume_info(&novo, etiqueta, sizeof(etiqueta), &total,
                    &livres) == 0, "volume_info do volume formatado");
            check(strcmp(etiqueta, "GIROTRON") == 0, "etiqueta GIROTRON");
            check(total > 0 && total <= casos[caso].bytes && livres > 0,
                "tamanho e espaco livre plausiveis");
            check(gfat_create(&novo, GFAT_ROOT, "novo.txt", 0, &criado) == 0,
                "criar ficheiro no volume formatado");
            check(gfat_write(&novo, &criado, 0, "abc", 3) == 3,
                "escrever no volume formatado");
            memset(&status, 0, sizeof(status));
            check(gfat_status(&novo, &status) == 0 &&
                status.lost_clusters == 0 && status.fats_differ == 0 &&
                status.dirty == 0, "volume recem-formatado consistente");
            /* O FSInfo so vai ao disco no sync: sem ele o estado que se le
             * ainda e o da formatacao. */
            check(gfat_sync(&novo) == 0, "sync do volume formatado");
            memset(&reparacao, 0, sizeof(reparacao));
            check(gfat_repair(&novo, &reparacao) == 0 &&
                reparacao.freed_clusters == 0 && reparacao.mirror_fixed == 0 &&
                reparacao.fsinfo_fixed == 0,
                "corrigir um volume novo nao muda nada");
            gfat_unmount(&novo);
            close(novo_fd);
        }
    }
    gfat_unmount(&fs);
    close(fd);

    printf("\n%d verificacoes, %d falhas -> %s\n", checks, failures,
        failures == 0 ? "TESTE_OK" : "TESTE_FALHOU");
    return failures == 0 ? 0 : 1;
}
