/*
 * player.c — player de audio INDEPENDENTE do GiroTron (desmembrado do desktop).
 *
 * Le os parametros da linha de inicializacao:
 *   girotron_player                 lista a pasta de sons (/desktop/sons)
 *   girotron_player <pasta>         lista os *.wav e *.mp3 dessa pasta
 *   girotron_player <ficheiro.wav>  toca o WAV em /dev/audio
 *   girotron_player <ficheiro.mp3>  lista-o (sem descodificador nesta versao)
 *   girotron_player -h|--help       ajuda
 *
 * Nao abre /dev/audio no processo do desktop: e' um binario a parte, no espirito
 * do desmembramento (um utilitario por funcao, como no KolibriOS).
 */
#define _POSIX_C_SOURCE 200809L

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define PLAYER_LIBRARY "/desktop/sons"
#define PLAYER_BUF 65536

static int has_suffix(const char *name, const char *suffix)
{
    size_t n = strlen(name);
    size_t s = strlen(suffix);
    size_t i;

    if (n < s)
        return 0;
    for (i = 0; i < s; i++) {
        if (tolower((unsigned char)name[n - s + i]) !=
            tolower((unsigned char)suffix[i]))
            return 0;
    }
    return 1;
}

static int list_directory(const char *dir)
{
    DIR *d = opendir(dir);
    struct dirent *entry;
    int count = 0;

    if (d == NULL) {
        fprintf(stderr, "player: opendir %s: %s\n", dir, strerror(errno));
        return 1;
    }
    printf("Audio em %s:\n", dir);
    while ((entry = readdir(d)) != NULL) {
        if (has_suffix(entry->d_name, ".wav") ||
            has_suffix(entry->d_name, ".mp3")) {
            printf("  %-40s %s\n", entry->d_name,
                has_suffix(entry->d_name, ".mp3") ? "[MP3]" : "[WAV]");
            count++;
        }
    }
    closedir(d);
    printf("%d ficheiro(s) de audio.\n", count);
    return 0;
}

/* Toca um WAV canonico (RIFF/WAVE, PCM 8/16 bits) escrevendo os dados PCM em
 * /dev/audio. Se o cabeçalho nao for reconhecido, avisa e sai sem bloquear. */
static int play_wav(const char *path)
{
    unsigned char header[44];
    FILE *file = fopen(path, "rb");
    unsigned char *buffer;
    long data_bytes;
    int fd;

    if (file == NULL) {
        fprintf(stderr, "player: %s: %s\n", path, strerror(errno));
        return 1;
    }
    if (fread(header, 1, sizeof header, file) != sizeof header ||
        memcmp(header, "RIFF", 4) != 0 || memcmp(header + 8, "WAVE", 4) != 0) {
        fprintf(stderr, "player: %s nao e' um WAV canonico\n", path);
        fclose(file);
        return 1;
    }
    data_bytes = (long)header[40] | ((long)header[41] << 8) |
                 ((long)header[42] << 16) | ((long)header[43] << 24);
    if (data_bytes <= 0) {
        /* Alguns WAVs trazem o tamanho real no fim: usa o resto do ficheiro. */
        data_bytes = -1;
    }
    fd = open("/dev/audio", O_WRONLY);
    if (fd < 0) {
        fprintf(stderr, "player: /dev/audio: %s\n", strerror(errno));
        fclose(file);
        return 1;
    }
    buffer = (unsigned char *)malloc(PLAYER_BUF);
    if (buffer == NULL) {
        close(fd);
        fclose(file);
        return 1;
    }
    for (;;) {
        size_t got = fread(buffer, 1, PLAYER_BUF, file);
        size_t put = 0;
        if (got == 0)
            break;
        while (put < got) {
            ssize_t written = write(fd, buffer + put, got - put);
            if (written <= 0) {
                fprintf(stderr, "player: escrita em /dev/audio falhou: %s\n",
                    strerror(errno));
                free(buffer);
                close(fd);
                fclose(file);
                return 1;
            }
            put += (size_t)written;
        }
    }
    free(buffer);
    close(fd);
    fclose(file);
    printf("player: %s reproduzido\n", path);
    return 0;
}

static void usage(void)
{
    fprintf(stderr,
        "girotron_player — player de audio independente (GiroTron)\n"
        "uso:\n"
        "  girotron_player                  lista /desktop/sons\n"
        "  girotron_player <pasta>          lista os WAV/MP3 da pasta\n"
        "  girotron_player <ficheiro.wav>   toca o WAV\n"
        "  girotron_player <ficheiro.mp3>   lista o MP3 (sem descodificador)\n");
}

int main(int argc, char *argv[])
{
    struct stat st;

    if (argc < 2) {
        list_directory(PLAYER_LIBRARY);
        return 0;
    }
    if (strcmp(argv[1], "-h") == 0 || strcmp(argv[1], "--help") == 0) {
        usage();
        return 0;
    }
    if (stat(argv[1], &st) == 0 && S_ISDIR(st.st_mode))
        return list_directory(argv[1]);

    if (has_suffix(argv[1], ".wav"))
        return play_wav(argv[1]);
    if (has_suffix(argv[1], ".mp3")) {
        printf("player: %s (MP3): sem descodificador nesta versao; "
               "ficheiro reconhecido/listado.\n", argv[1]);
        return 0;
    }
    usage();
    return 2;
}
