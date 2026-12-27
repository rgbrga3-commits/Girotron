/*
 * Teste de hospedeiro da biblioteca NTFS do GiroTron (fases 1-3 + leitura).
 *
 * Uso:
 *   ntfs_host_test <imagem> <pasta-das-fontes> <numero-de-ficheiros-esperado>
 *
 * O teste exige que a imagem tenha sido criada pelo script
 * _tools/Test-Girotron-Ntfs.sh, que semeia ficheiros conhecidos com mkntfs +
 * ntfscp. Verifica: deteccao e geometria, listagem da raiz (com filtro de nomes
 * DOS 8.3), leitura de ficheiros residentes e non-residentes (sequencial e em
 * deslocamento), comparando sempre com o ficheiro original no disco do host.
 */

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "girotron_ntfs.h"

#define CHUNK 4096

static int failures;

static void
check(int condition, const char *what)
{
    printf("%s %s\n", condition ? "ok   " : "FALHA", what);
    if (!condition)
        failures++;
}

/* Variante com o valor devolvido: sem isto, "FALHA" nao diz se o erro foi
 * -ENOSPC, -ENOTSUP ou outra coisa. */
static void
check_value(int got, int want, const char *what)
{
    if (got == want) {
        printf("ok    %s\n", what);
        return;
    }
    printf("FALHA %s (devolveu %d, esperado %d)\n", what, got, want);
    failures++;
}

/* Compara o conteudo de um ficheiro da imagem com o original no host. */
static void
compare_file(gntfs_t *fs, const char *volume_name, const char *host_dir,
    const char *host_name)
{
    gntfs_dirent_t entry;
    char path[1024];
    uint8_t image_chunk[CHUNK], host_chunk[CHUNK];
    uint64_t offset = 0;
    int fd;
    int r;

    snprintf(path, sizeof(path), "%s/%s", host_dir, host_name);
    r = gntfs_dir_find(fs, GNTFS_ROOT_RECORD, volume_name, &entry);
    if (r != 1) {
        printf("FALHA %s: nao encontrado (retorno %d)\n", volume_name, r);
        failures++;
        return;
    }
    fd = open(path, O_RDONLY);
    if (fd < 0) {
        printf("FALHA %s: original ilegivel: %s\n", host_name, strerror(errno));
        failures++;
        return;
    }
    for (;;) {
        uint32_t want;
        ssize_t got = read(fd, host_chunk, sizeof(host_chunk));

        if (got < 0) {
            printf("FALHA %s: leitura do original\n", host_name);
            failures++;
            close(fd);
            return;
        }
        if (got == 0)
            break;
        want = (uint32_t)got;
        r = gntfs_read(fs, &entry, offset, image_chunk, want);
        if (r != (int)want) {
            printf("FALHA %s: gntfs_read devolveu %d (esperado %u) em %llu\n",
                volume_name, r, want, (unsigned long long)offset);
            failures++;
            close(fd);
            return;
        }
        if (memcmp(image_chunk, host_chunk, want) != 0) {
            printf("FALHA %s: conteudo diferente em %llu\n", volume_name,
                (unsigned long long)offset);
            failures++;
            close(fd);
            return;
        }
        offset += want;
    }
    close(fd);
    /* Uma leitura no fim tem de dar 0: prova que o $DATA e respeitado. */
    if (gntfs_read(fs, &entry, offset, image_chunk, sizeof(image_chunk)) != 0) {
        printf("FALHA %s: leitura no fim devia dar 0\n", volume_name);
        failures++;
        return;
    }
    check(entry.size == offset, "tamanho de $DATA igual ao do original");
    printf("ok    %s: %llu bytes iguais\n", volume_name,
        (unsigned long long)offset);
}

/* Leitura num deslocamento a meio (exercita runlists com varios clusters). */
static void
compare_middle(gntfs_t *fs, const char *volume_name, const char *host_dir,
    const char *host_name)
{
    gntfs_dirent_t entry;
    char path[1024];
    uint8_t image_chunk[512], host_chunk[512];
    uint64_t offset;
    int fd, r;

    snprintf(path, sizeof(path), "%s/%s", host_dir, host_name);
    r = gntfs_dir_find(fs, GNTFS_ROOT_RECORD, volume_name, &entry);
    if (r != 1 || entry.size < 2000) {
        printf("FALHA %s: ficheiro grande nao encontrado\n", volume_name);
        failures++;
        return;
    }
    offset = entry.size / 3;
    fd = open(path, O_RDONLY);
    if (fd < 0) {
        failures++;
        return;
    }
    if (pread(fd, host_chunk, sizeof(host_chunk), (off_t)offset) !=
            (ssize_t)sizeof(host_chunk)) {
        printf("FALHA %s: pread do original\n", volume_name);
        failures++;
        close(fd);
        return;
    }
    close(fd);
    r = gntfs_read(fs, &entry, offset, image_chunk, sizeof(image_chunk));
    if (r != (int)sizeof(image_chunk) ||
        memcmp(image_chunk, host_chunk, sizeof(image_chunk)) != 0) {
        printf("FALHA %s: leitura no deslocamento %llu\n", volume_name,
            (unsigned long long)offset);
        failures++;
        return;
    }
    printf("ok    %s: 512 bytes no deslocamento %llu iguais\n", volume_name,
        (unsigned long long)offset);
}

/*
 * Ronda de escrita da fase 6.
 *
 * Cria um ficheiro residente, cria um ficheiro com clusters proprios,
 * cresce-o com um segundo pedaco, substitui um ficheiro pelo mesmo nome, apaga
 * e confirma tudo pela leitura da propria biblioteca. O que aqui sai e depois
 * cruzado pelo shell com o ntfsls/ntfscat/ntfsfix (implementacao independente)
 * e pelo banco de imagens com o ntfscmp, antes e depois da escrita.
 */
static void
write_round(gntfs_t *fs, int fd)
{
    static uint8_t big[300 * 1024];
    static uint8_t more[200 * 1024];
    static uint8_t buffer[4096];
    const char *text = "criado pela biblioteca NTFS do GiroTron\n";
    const char *primeira = "primeira versao\n";
    const char *segunda = "segunda versao, um pouco maior\n";
    gntfs_dirent_t entry;
    uint64_t free_before = 0, free_after = 0, offset;
    uint64_t total = sizeof(big) + sizeof(more);
    int r;

    printf("\n-- fase 6: escrita --\n");
    gntfs_unmount(fs);
    r = gntfs_mount_rw(fs, fd, 0);
    if (r != 0) {
        printf("FALHA gntfs_mount_rw devolveu %d (%s)\n", r,
            strerror(r < 0 ? -r : r));
        failures++;
        return;
    }
    check(1, "gntfs_mount_rw monta para escrita");
    check(gntfs_free_clusters(fs, &free_before) == 0, "contar clusters livres");

    for (offset = 0; offset < sizeof(big); offset++)
        big[offset] = (uint8_t)(offset * 7 + 1);
    memset(more, 0x5A, sizeof(more));

    /* 1. Residente (nome com espacos) e 2. com clusters proprios. */
    r = gntfs_write_file(fs, GNTFS_ROOT_RECORD, "criado pela biblioteca.txt", 0,
        text, (uint32_t)strlen(text), 1, &entry);
    check_value(r, (int)strlen(text), "criar ficheiro residente");
    r = gntfs_write_file(fs, GNTFS_ROOT_RECORD, "grande da biblioteca.bin", 0,
        big, sizeof(big), 1, &entry);
    check_value(r, (int)sizeof(big), "criar ficheiro com clusters");
    r = gntfs_write_file(fs, GNTFS_ROOT_RECORD, "grande da biblioteca.bin",
        sizeof(big), more, sizeof(more), 0, &entry);
    if (r == -ENOTSUP) {
        /* A alocacao nova nao encostava a primeira corrida: o escritor recusa
         * em vez de gravar um runlist de varias corridas (o ntfs-3g ainda o
         * recusa; e o proximo passo). O ficheiro fica com o tamanho inicial. */
        printf("ok    crescer recusado (ficaria com mais de uma corrida)\n");
        total = sizeof(big);
    } else {
        check_value(r, (int)sizeof(more), "crescer o ficheiro num segundo pedaco");
    }

    /* 3. Ler de volta tudo o que foi escrito. */
    r = gntfs_dir_find(fs, GNTFS_ROOT_RECORD, "grande da biblioteca.bin",
        &entry);
    check(r == 1 && entry.size == total, "tamanho final do ficheiro");
    if (r == 1) {
        int ok = 1;

        for (offset = 0; offset < total && ok; offset += sizeof(buffer)) {
            uint32_t take = (uint32_t)(total - offset);
            uint32_t i;

            if (take > sizeof(buffer))
                take = (uint32_t)sizeof(buffer);
            if (gntfs_read(fs, &entry, offset, buffer, take) != (int)take) {
                ok = 0;
                break;
            }
            for (i = 0; i < take; i++) {
                uint8_t want = offset + i < sizeof(big) ? big[offset + i] :
                    (uint8_t)0x5A;

                if (buffer[i] != want) {
                    ok = 0;
                    break;
                }
            }
        }
        check(ok, "conteudo lido de volta igual ao escrito");
    }
    r = gntfs_dir_find(fs, GNTFS_ROOT_RECORD, "criado pela biblioteca.txt",
        &entry);
    if (r == 1) {
        r = gntfs_read(fs, &entry, 0, buffer, sizeof(buffer) - 1);
        if (r > 0)
            buffer[r] = '\0';
        check(r == (int)strlen(text) && strcmp((char *)buffer, text) == 0,
            "conteudo do ficheiro residente");
    } else {
        check(0, "ficheiro residente encontrado");
    }

    /* 4. Substituir pelo mesmo nome (apagar + criar). */
    r = gntfs_write_file(fs, GNTFS_ROOT_RECORD, "substituido.txt", 0, primeira,
        (uint32_t)strlen(primeira), 1, &entry);
    check(r == (int)strlen(primeira), "criar ficheiro para substituir");
    r = gntfs_write_file(fs, GNTFS_ROOT_RECORD, "substituido.txt", 0, segunda,
        (uint32_t)strlen(segunda), 1, &entry);
    check(r == (int)strlen(segunda), "substituir o ficheiro (mesmo nome)");
    if (gntfs_dir_find(fs, GNTFS_ROOT_RECORD, "substituido.txt", &entry) == 1) {
        r = gntfs_read(fs, &entry, 0, buffer, sizeof(buffer) - 1);
        if (r > 0)
            buffer[r] = '\0';
        check(r == (int)strlen(segunda) &&
            strcmp((char *)buffer, segunda) == 0, "ler a versao substituida");
    }

    /* 5. Apagar e confirmar que o nome sai da lista. */
    r = gntfs_delete_file(fs, GNTFS_ROOT_RECORD, "criado pela biblioteca.txt");
    check(r == 0, "apagar o ficheiro residente");
    check(gntfs_dir_find(fs, GNTFS_ROOT_RECORD, "criado pela biblioteca.txt",
            &entry) == 0, "o ficheiro apagado ja nao aparece");

    /* 6. Criar uma pasta, escrever la dentro e encontra-la na listagem. */
    {
        gntfs_dirent_t folder;

        memset(&folder, 0, sizeof(folder));
        r = gntfs_create_dir(fs, GNTFS_ROOT_RECORD, "pasta da biblioteca",
            &folder);
        check(r == 0, "criar pasta");
        check(gntfs_dir_find(fs, GNTFS_ROOT_RECORD, "pasta da biblioteca",
                &entry) == 1 && entry.is_dir, "a pasta aparece como pasta");
        r = gntfs_write_file(fs, folder.mft_ref, "dentro.txt", 0, (const void *)
            primeira, (uint32_t)strlen(primeira), 1, &entry);
        check(r == (int)strlen(primeira), "criar ficheiro dentro da pasta");
        if (gntfs_dir_find(fs, folder.mft_ref, "dentro.txt", &entry) == 1) {
            r = gntfs_read(fs, &entry, 0, buffer, sizeof(buffer) - 1);
            if (r > 0)
                buffer[r] = '\0';
            check(r == (int)strlen(primeira) &&
                strcmp((char *)buffer, primeira) == 0,
                "ler o ficheiro que esta dentro da pasta");
        }
    }
    /* O ficheiro grande fica no volume (o shell confirma-o com o ntfscat). Aqui
     * exige-se que o $Bitmap tenha ficado coerente: menos clusters livres do que
     * no inicio e, quando o crescimento nao foi recusado, pelo menos os clusters
     * que o ficheiro ocupa. (O $MFT pode ter crescido pelo caminho.) */
    {
        uint64_t used_by_big = (total + fs->cluster_bytes - 1) / fs->cluster_bytes;

        check(gntfs_free_clusters(fs, &free_after) == 0 &&
            free_after < free_before &&
            free_after + used_by_big <= free_before + 4,
            "os clusters livres batem com o ficheiro que ficou");
        printf("     clusters livres antes=%llu depois=%llu (o ficheiro grande "
            "ocupa %llu)\n", (unsigned long long)free_before,
            (unsigned long long)free_after, (unsigned long long)used_by_big);
    }
}

int
main(int argc, char **argv)
{
    const char *image, *host_dir;
    int expected_files;
    uint8_t magic[4];
    uint16_t record_flags;
    uint32_t attributes;
    uint64_t data_size, total_bytes, used_bytes, size;
    char label[64];
    gntfs_t fs;
    gntfs_dir_t dir;
    gntfs_dirent_t entry;
    uint32_t directories = 0, files = 0, system_entries = 0, user_entries = 0;
    int data_resident, fd, r;
    int writable_fd = 0;
    int do_write, expect_dirty;

    if (argc != 4 && argc != 5) {
        fprintf(stderr, "uso: %s <imagem> <pasta-das-fontes> <n-ficheiros> "
            "[write|dirty]\n", argv[0]);
        return 2;
    }
    image = argv[1];
    host_dir = argv[2];
    expected_files = atoi(argv[3]);
    do_write = argc > 4 && strcmp(argv[4], "write") == 0;
    expect_dirty = argc > 4 && strcmp(argv[4], "dirty") == 0;

    fd = open(image, O_RDWR);
    if (fd >= 0) {
        writable_fd = 1;
    } else {
        fd = open(image, O_RDONLY);
        if (do_write)
            printf("aviso: %s so abriu para leitura: ronda de escrita saltada\n",
                image);
    }
    if (fd < 0) {
        fprintf(stderr, "nao abri %s: %s\n", image, strerror(errno));
        return 2;
    }
    size = (uint64_t)lseek(fd, 0, SEEK_END);

    /* Fase 1: deteccao e geometria */
    r = gntfs_mount(&fs, fd, size / 512);
    check(r == 0, "gntfs_mount identifica o volume");
    if (r != 0) {
        printf("     (retorno %d)\n", r);
        return 1;
    }
    printf("     tipo=%s versao=%d.%d bytes/setor=%u setores/cluster=%u\n",
        gntfs_type_name(&fs), fs.version_major, fs.version_minor,
        fs.bytes_per_sector, fs.sectors_per_cluster);
    printf("     cluster=%u registo=%u indice=%u clusters=%llu mft_lcn=%llu serial=%llx\n",
        fs.cluster_bytes, fs.record_bytes, fs.index_bytes,
        (unsigned long long)fs.total_clusters, (unsigned long long)fs.mft_lcn,
        (unsigned long long)fs.volume_serial);
    check(fs.mft_run_count > 0 && fs.mft_bytes > 0, "runlist do $MFT lido");
    check(fs.record_bytes >= 1024 && fs.record_bytes <= 4096,
        "tamanho de registo plausivel");

    r = gntfs_volume_info(&fs, label, sizeof(label), &total_bytes, &used_bytes);
    check(r == 0, "gntfs_volume_info le $Volume");
    printf("     label=\"%s\" total=%llu usados=%llu\n", label,
        (unsigned long long)total_bytes, (unsigned long long)used_bytes);
    if (expected_files > 0)
        check(strcmp(label, "GIROTRON") == 0, "rotulo do volume (GIROTRON)");
    else
        check(label[0] != '\0', "rotulo do volume lido");
    check(used_bytes > 0 && used_bytes < total_bytes,
        "$Bitmap da um uso plausivel");

    /* Fase 2: registos */
    r = gntfs_record_info(&fs, GNTFS_MFT_RECORD, magic, &record_flags,
        &attributes, &data_size, &data_resident);
    check(r == 0 && memcmp(magic, "FILE", 4) == 0, "registo 0 e um FILE");
    printf("     $MFT: flags=0x%04x atributos=%u data=%llu residente=%d\n",
        record_flags, attributes, (unsigned long long)data_size, data_resident);
    check(attributes >= 3 && !data_resident, "$MFT tem atributos e $DATA fora");

    /* Fase 3: listagem da raiz */
    r = gntfs_record_info(&fs, GNTFS_ROOT_RECORD, magic, &record_flags,
        &attributes, &data_size, &data_resident);
    printf("     raiz: registo 5 flags=0x%04x atributos=%u\n", record_flags,
        attributes);
    r = gntfs_dir_open(&fs, GNTFS_ROOT_RECORD, &dir);
    if (r != 0) {
        char dump[2048];

        printf("FALHA gntfs_dir_open na raiz devolveu %d (%s)\n", r,
            strerror(r < 0 ? -r : r));
        if (gntfs_record_attributes(&fs, GNTFS_ROOT_RECORD, dump,
                sizeof(dump)) == 0)
            printf("     atributos do registo 5:\n%s", dump);
        failures++;
        return 1;
    }
    check(1, "gntfs_dir_open na raiz");
    printf("     raiz:\n");
    for (;;) {
        r = gntfs_dir_next(&dir, &entry);
        if (r < 0) {
            printf("FALHA gntfs_dir_next devolveu %d\n", r);
            failures++;
            break;
        }
        if (r == 0)
            break;
        if (entry.is_system) {
            system_entries++;
            continue;
        }
        user_entries++;
        printf("       %s%s (%llu bytes, ref=%llu, ns=%u)\n",
            entry.is_dir ? "[D] " : "    ", entry.name,
            (unsigned long long)entry.size, (unsigned long long)entry.mft_ref,
            entry.namespace);
        if (strstr(entry.name, "~1") != NULL ||
            entry.namespace == GNTFS_NS_DOS) {
            printf("FALHA nome DOS 8.3 devolvido: %s\n", entry.name);
            failures++;
        }
    }
    if (dir.error != 0)
        printf("     aviso: o iterador registou o erro %d (%s)\n", dir.error,
            strerror(dir.error < 0 ? -dir.error : dir.error));
    gntfs_dir_close(&dir);
    printf("     entradas de utilizador=%u de sistema=%u\n", user_entries,
        system_entries);
    if (expected_files > 0)
        check((int)user_entries == expected_files,
            "todas as entradas de utilizador listadas (sem duplicados 8.3)");
    else
        check(1, "volume listado (modo verificacao de volume/particao)");
    check(system_entries >= 1, "metaficheiros marcados como sistema");

    r = gntfs_dir_count(&fs, GNTFS_ROOT_RECORD, &directories, &files);
    check(r == 0, "gntfs_dir_count percorre a raiz");
    printf("     contagem: %u pastas, %u ficheiros\n", directories, files);

    /* Leitura: texto pequeno (residente), grande (non-residente) e acentos.
     * Com n-ficheiros = 0 o teste e so de montagem/listagem (usado para
     * verificar uma particao NTFS cujo conteudo o script nao conhece). */
    if (expected_files > 0) {
        compare_file(&fs, "leia-me.txt", host_dir, "fonte-pequena.txt");
        compare_file(&fs, "C\xc3\xb3pia Acentuada.txt", host_dir,
            "fonte-acentuada.txt");
        compare_file(&fs, "Relatorio Final 2026.bin", host_dir,
            "fonte-grande.bin");
        compare_middle(&fs, "Relatorio Final 2026.bin", host_dir,
            "fonte-grande.bin");
    }

    /* Ler uma pasta tem de falhar com EISDIR */
    r = gntfs_dir_find(&fs, GNTFS_ROOT_RECORD, "leia-me.txt", &entry);
    if (r == 1) {
        entry.is_dir = 1;
        r = gntfs_read(&fs, &entry, 0, label, 1);
        check(r == -EISDIR, "gntfs_read numa pasta devolve EISDIR");
    }

    /* Um nome inexistente devolve 0 (nao e erro) */
    r = gntfs_dir_find(&fs, GNTFS_ROOT_RECORD, "nao-existe-mesmo.txt", &entry);
    check(r == 0, "gntfs_dir_find devolve 0 para nome inexistente");

    /*
     * Diagnostico da escrita: sem mount_rw a biblioteca recusa e tem de dizer
     * por que. Foi o que faltou no primeiro ensaio em disco real, em que o F8
     * "nao fazia nada" e nao havia forma de saber se o problema era o flag
     * dirty do $Volume, o $Bitmap ou o proprio dispositivo.
     */
    r = gntfs_create_dir(&fs, GNTFS_ROOT_RECORD, "nao-deve-aparecer", NULL);
    check(r == -EROFS, "sem mount_rw, criar pasta devolve EROFS");
    check(strstr(gntfs_last_error(&fs), "somente leitura") != NULL,
        "gntfs_last_error explica a recusa de escrita");

    {
        int dirty = -1;

        r = gntfs_volume_dirty(&fs, &dirty);
        check(r == 0, "gntfs_volume_dirty le o $Volume");
        check(dirty == (expect_dirty ? 1 : 0), expect_dirty ?
            "gntfs_volume_dirty ve o flag dirty posto" :
            "imagem limpa do mkntfs nao tem o flag dirty");
    }

    if (expect_dirty) {
        r = gntfs_mount_rw(&fs, fd, 0);
        check(r == -EROFS, "mount_rw recusa um volume sujo (EROFS)");
        check(strstr(gntfs_last_error(&fs), "sujo") != NULL,
            "o motivo da recusa fala do flag dirty");
        gntfs_unmount(&fs);
        close(fd);
        printf("\n%s\n", failures == 0 ? "NTFS_TESTE_OK" : "NTFS_TESTE_FALHOU");
        return failures == 0 ? 0 : 1;
    }

    if (do_write && writable_fd)
        write_round(&fs, fd);

    gntfs_unmount(&fs);
    close(fd);

    printf("\n%s\n", failures == 0 ? "NTFS_TESTE_OK" : "NTFS_TESTE_FALHOU");
    return failures == 0 ? 0 : 1;
}

