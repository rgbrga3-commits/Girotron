/* player.c - leitor de audio do GiroTron
 *
 * Toca ficheiros WAV (RIFF/WAVE, PCM) em /dev/audio. Recebe por argumentos um
 * ficheiro, uma pasta (toca todos os .wav la dentro) ou nada (usa
 * /desktop/sons). Publica o estado em /var/run/girotron-player.state e aceita
 * comandos por /var/run/girotron-player.cmd, que e o que o programa "Player"
 * do dock usa para os botoes, a barra de progresso e o volume.
 *
 * Desenho obrigatorio: este programa NUNCA toca no framebuffer nem no input.
 * A interface do player vive no desktop (girotron_desktop.c), que so le o
 * ficheiro de estado e escreve comandos no fifo -- nada de I/O bloqueante no
 * ciclo de desenho.
 *
 * Uso:
 *   player [--once] [--list] [--volume N] [ficheiro|pasta ...]
 *
 * Comandos aceites no fifo:
 *   play | pause | stop | next | prev | vol N | seek N | load <caminho> | quit
 */

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/ioctl.h>
#include <sys/ioc_sound.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

#include <minix/sound.h>

#define STATUS_PATH "/var/run/girotron-player.state"
#define CMD_PATH "/var/run/girotron-player.cmd"
#define REQUEST_PATH "/var/run/girotron-player.request"
#define SONS_DIR "/desktop/sons"
#define MAX_TRACKS 64
#define PATH_MAX_LEN 192
#define FRAG_MAX 32768

typedef struct {
    char path[PATH_MAX_LEN];
    unsigned int rate;
    unsigned int channels;
    unsigned int bits;
    unsigned int data_offset;
    unsigned int data_length;      /* bytes de dados PCM */
    unsigned int duration_ms;
} track_t;

static track_t tracks[MAX_TRACKS];
static int track_count;
static int track_index;
static int audio_fd = -1;
static int mixer_fd = -1;
/* Formato a que o canal esta afinado (para nao reabrir /dev/audio sem
 * necessidade, que o driver recusa enquanto o fecho anterior nao acaba). */
static int audio_ready;
static unsigned int audio_rate;
static unsigned int audio_channels;
static int frag_size = 4096;
static int volume = 70;
static int muted;
static int paused;
static int stopped;
static int quit_requested;
static int seek_ms;
static unsigned int played_ms;
/* Contador de diagnostico: fragmentos ja escritos em /dev/audio. */
static unsigned int chunks_written;
static int cmd_fd = -1;
static volatile sig_atomic_t signal_seen;
/* 1 quando nao ha nada para tocar (o player fica a espera de comandos). */
static int idle = 1;
/* 1 quando a faixa pedida com "once" deve tocar so uma vez. */
static int once_request;

static const char *state_name(void)
{
    if (track_count == 0 || track_index < 0 || track_index >= track_count)
        return "-";
    return tracks[track_index].path;
}

/* Ultimo estado publicado. Guarda-se para o poder reemitir quando so o volume
 * muda: sem isso o desktop continuava a ler o volume antigo do ficheiro de
 * estado e a barra "voltava atras" (o bug do volume a oscilar). */
static char current_state[20] = "parado";

/* Escreve o estado numa linha, para o desktop ler (sem bloquear). */
static void state_write(const char *state)
{
    FILE *file;

    snprintf(current_state, sizeof(current_state), "%s", state);
    file = fopen(STATUS_PATH, "w");
    if (file == NULL)
        return;
    fprintf(file, "%s|%d|%d|%u|%u|%d|%d|%s\n", state, track_index,
        track_count, played_ms,
        (track_count > 0 && track_index >= 0 && track_index < track_count) ?
            tracks[track_index].duration_ms : 0,
        volume, muted, state_name());
    fclose(file);
}

static void say(const char *text)
{
    fprintf(stderr, "player: %s\n", text);
}

/* Le o cabecalho WAV. Devolve 0 em sucesso. So PCM. */
static int wav_info(const char *path, track_t *track)
{
    unsigned char header[12];
    unsigned char chunk[8];
    FILE *file = fopen(path, "rb");
    unsigned int channels = 0;
    unsigned int rate = 0;
    unsigned int bits = 0;
    unsigned int format = 0;
    unsigned int data_offset = 0;
    unsigned int data_length = 0;
    int have_fmt = 0;

    if (file == NULL)
        return -1;
    if (fread(header, 1, sizeof(header), file) != sizeof(header) ||
        memcmp(header, "RIFF", 4) != 0 || memcmp(header + 8, "WAVE", 4) != 0) {
        fclose(file);
        return -1;
    }
    while (fread(chunk, 1, sizeof(chunk), file) == sizeof(chunk)) {
        unsigned int length = (unsigned int)chunk[4] |
            ((unsigned int)chunk[5] << 8) | ((unsigned int)chunk[6] << 16) |
            ((unsigned int)chunk[7] << 24);
        long position = ftell(file);

        if (memcmp(chunk, "fmt ", 4) == 0) {
            unsigned char fmt[16];

            if (length < 16 || fread(fmt, 1, sizeof(fmt), file) !=
                sizeof(fmt)) {
                break;
            }
            format = (unsigned int)fmt[0] | ((unsigned int)fmt[1] << 8);
            channels = (unsigned int)fmt[2] | ((unsigned int)fmt[3] << 8);
            rate = (unsigned int)fmt[4] | ((unsigned int)fmt[5] << 8) |
                ((unsigned int)fmt[6] << 16) | ((unsigned int)fmt[7] << 24);
            bits = (unsigned int)fmt[14] | ((unsigned int)fmt[15] << 8);
            have_fmt = 1;
        } else if (memcmp(chunk, "data", 4) == 0) {
            data_offset = (unsigned int)position;
            data_length = length;
        }
        /* Saltar para o fim do chunk (word-aligned). */
        if (fseek(file, position + (long)length + (long)(length & 1),
            SEEK_SET) != 0)
            break;
        if (have_fmt && data_offset != 0)
            break;
    }
    fclose(file);

    if (!have_fmt || data_offset == 0 || data_length == 0 || format != 1 ||
        channels == 0 || channels > 2 || (bits != 8 && bits != 16) ||
        rate < 8000 || rate > 192000)
        return -1;

    snprintf(track->path, sizeof(track->path), "%s", path);
    track->rate = rate;
    track->channels = channels;
    track->bits = bits;
    track->data_offset = data_offset;
    track->data_length = data_length;
    /* Duracao: bytes / (rate * canais * bytes por amostra). */
    {
        unsigned int frame = channels * (bits / 8);

        track->duration_ms = frame ? (data_length / frame) * 1000 / rate : 0;
    }
    return 0;
}

static int has_wav_suffix(const char *name)
{
    size_t length = strlen(name);

    if (length < 5)
        return 0;
    return strcasecmp(name + length - 4, ".wav") == 0;
}

static int compare_tracks(const void *left, const void *right)
{
    const track_t *a = (const track_t *)left;
    const track_t *b = (const track_t *)right;

    return strcmp(a->path, b->path);
}

/* Acrescenta um ficheiro ou todos os .wav de uma pasta. */
static void add_path(const char *path)
{
    struct stat info;

    if (stat(path, &info) != 0) {
        say("caminho inexistente");
        return;
    }
    if (S_ISDIR(info.st_mode)) {
        DIR *directory = opendir(path);
        struct dirent *entry;

        if (directory == NULL) {
            say("pasta ilegivel");
            return;
        }
        while ((entry = readdir(directory)) != NULL) {
            char full[PATH_MAX_LEN];

            if (entry->d_name[0] == '.' || !has_wav_suffix(entry->d_name))
                continue;
            if (track_count >= MAX_TRACKS)
                break;
            snprintf(full, sizeof(full), "%s/%s", path, entry->d_name);
            if (wav_info(full, &tracks[track_count]) == 0)
                track_count++;
        }
        closedir(directory);
        return;
    }
    if (track_count < MAX_TRACKS && wav_info(path, &tracks[track_count]) == 0)
        track_count++;
}

/* ------------------------------- Audio ----------------------------------- */

static void mixer_apply(void)
{
    struct volume_level level;

    if (mixer_fd < 0)
        return;
    level.device = Dac;
    /* O mixer do MINIX usa 0..31; o player expoe 0..100. */
    level.left = level.right = muted ? 0 : (volume * 31 + 50) / 100;
    (void)ioctl(mixer_fd, MIXIOSETVOLUME, &level);
}

/* Abre /dev/audio, ajusta o formato e fixa o tamanho do fragmento. Segue a
 * ordem do playwave do MINIX (DSPIOMAX -> DSPIOSIZE -> estereo/rate/bits/sign),
 * que e a que o framework de audio aceita, e abre em O_RDWR.
 *
 * O driver NAO aceita duas aberturas do sub-device de reproducao em simultaneo
 * ("Sub device 0 is already opened") e o fecho anterior pode ainda estar a ser
 * processado quando se tenta a seguinte: por isso o canal fica aberto entre
 * faixas (so se reabre quando o formato muda) e ha uma pequena retentativa. */
static int audio_setup(unsigned int rate, unsigned int channels)
{
    unsigned int max_frag = 0;
    unsigned int bits = 16;
    unsigned int stereo = channels;
    unsigned int sign = 1;              /* WAV PCM de 16 bits e com sinal */
    int fragment = 4096;
    int attempt;

    if (audio_fd >= 0 && audio_ready && audio_rate == rate &&
        audio_channels == channels)
        return 0;                       /* ja esta no formato certo */
    if (audio_fd >= 0) {
        close(audio_fd);
        audio_fd = -1;
        audio_ready = 0;
    }
    for (attempt = 0; attempt < 5 && audio_fd < 0; attempt++) {
        audio_fd = open("/dev/audio", O_RDWR);
        if (audio_fd < 0 && attempt < 4)
            usleep(200000);
    }
    if (audio_fd < 0) {
        say("/dev/audio indisponivel");
        return -1;
    }
    if (ioctl(audio_fd, DSPIOMAX, &max_frag) == 0 && max_frag >= 512) {
        unsigned int size = max_frag;

        fragment = (int)max_frag;
        if (fragment > FRAG_MAX)
            fragment = FRAG_MAX;
        size = (unsigned int)fragment;
        /* O fragmento tem de dividir o DMA do driver, por isso usa-se o que
         * o proprio driver reporta em DSPIOMAX. */
        (void)ioctl(audio_fd, DSPIOSIZE, &size);
    }
    (void)ioctl(audio_fd, DSPIOSTEREO, &stereo);
    (void)ioctl(audio_fd, DSPIORATE, &rate);
    (void)ioctl(audio_fd, DSPIOBITS, &bits);
    (void)ioctl(audio_fd, DSPIOSIGN, &sign);
    if (mixer_fd < 0)
        mixer_fd = open("/dev/mixer", O_RDWR);
    mixer_apply();
    frag_size = fragment;
    audio_rate = rate;
    audio_channels = channels;
    audio_ready = 1;
    return 0;
}

static void audio_close(void)
{
    if (audio_fd >= 0) {
        close(audio_fd);
        audio_fd = -1;
    }
    audio_ready = 0;
    if (mixer_fd >= 0) {
        close(mixer_fd);
        mixer_fd = -1;
    }
}

/* Ganho de software, usado so quando nao ha /dev/mixer. */
static short apply_gain(short sample)
{
    long scaled;

    if (muted)
        return 0;
    if (mixer_fd >= 0)
        return sample;
    scaled = (long)sample * volume / 100;
    if (scaled > 32767)
        scaled = 32767;
    if (scaled < -32768)
        scaled = -32768;
    return (short)scaled;
}


/* ---------------------------- Reproducao --------------------------------- */

/*
 * Le um fragmento do ficheiro, converte-o para PCM 16 bits estereo e
 * escreve-o em /dev/audio. O buffer de silencio no fim e obrigatorio: o
 * framework de audio do MINIX so aceita writes do tamanho exato do fragmento.
 */
static int play_chunk(FILE *file, const track_t *track, long *remaining)
{
    static unsigned char raw[FRAG_MAX];
    static short out[FRAG_MAX / 2];
    unsigned int frame_bytes = track->channels * (track->bits / 8);
    int out_frames = frag_size / 4;                 /* amostras estereo */
    int in_bytes = out_frames * (int)frame_bytes;
    int got = 0;
    int index;

    if (frame_bytes == 0 || in_bytes <= 0 || in_bytes > FRAG_MAX)
        return -1;
    if (*remaining > 0) {
        got = (int)fread(raw, 1, (size_t)in_bytes, file);
        if (got < 0)
            got = 0;
    }
    if (got < in_bytes) {
        memset(raw + got, 0, (size_t)(in_bytes - got));
        *remaining = 0;
    } else {
        *remaining -= got;
    }
    for (index = 0; index < out_frames; index++) {
        const unsigned char *sample = raw + (index * (int)frame_bytes);
        short left;
        short right;

        if (track->bits == 16) {
            left = (short)(sample[0] | (sample[1] << 8));
            right = track->channels == 2 ?
                (short)(sample[2] | (sample[3] << 8)) : left;
        } else {
            left = (short)((sample[0] - 128) << 8);
            right = track->channels == 2 ?
                (short)((sample[1] - 128) << 8) : left;
        }
        out[index * 2] = apply_gain(left);
        out[index * 2 + 1] = apply_gain(right);
    }
    if (write(audio_fd, out, (size_t)frag_size) < 0) {
        say("escrita em /dev/audio falhou");
        return -1;
    }
    played_ms += (unsigned int)(((unsigned long)out_frames * 1000) /
        (track->rate ? track->rate : 48000));
    chunks_written++;
    return 0;
}

/* ------------------------- Comandos e estado ----------------------------- */

/* O volume vive em /var/run/girotron-som.volume, partilhado com o desktop. */
static void shared_volume_load(void);
static void shared_volume_save(void);

/* Aplica um comando vindo do fifo (o que o programa Player do dock envia). */
static void cmd_apply(char *line)
{
    char *argument = strchr(line, ' ');

    if (argument != NULL) {
        *argument = '\0';
        argument++;
        while (*argument == ' ')
            argument++;
    }
    if (strcmp(line, "play") == 0) {
        paused = 0;
        stopped = 0;
        idle = 0;
    } else if (strcmp(line, "pause") == 0) {
        paused = !paused;
    } else if (strcmp(line, "stop") == 0) {
        stopped = 1;
        paused = 0;
        idle = 1;
        state_write("parado");
    } else if (strcmp(line, "next") == 0) {
        if (track_count > 0) {
            track_index = (track_index + 1) % track_count;
            stopped = 0;
            paused = 0;
            idle = 0;
            seek_ms = 0;
        }
    } else if (strcmp(line, "prev") == 0) {
        if (track_count > 0) {
            track_index = (track_index + track_count - 1) % track_count;
            stopped = 0;
            paused = 0;
            idle = 0;
            seek_ms = 0;
        }
    } else if (strcmp(line, "vol") == 0 && argument != NULL) {
        int value = atoi(argument);

        if (value < 0)
            value = 0;
        if (value > 100)
            value = 100;
        volume = value;
        muted = 0;
        mixer_apply();
        /* Publicar o volume: o desktop le o estado a cada 200 ms e sem esta
         * reemissao lia o valor antigo e a barra voltava atras. */
        shared_volume_save();
        state_write(current_state);
    } else if (strcmp(line, "mute") == 0) {
        muted = !muted;
        mixer_apply();
        shared_volume_save();
        state_write(current_state);
    } else if (strcmp(line, "seek") == 0 && argument != NULL) {
        int value = atoi(argument);

        if (value < 0)
            value = 0;
        seek_ms = value;
    } else if (strcmp(line, "load") == 0 && argument != NULL) {
        track_count = 0;
        track_index = 0;
        add_path(argument);
        qsort(tracks, (size_t)track_count, sizeof(tracks[0]), compare_tracks);
        stopped = 0;
        paused = 0;
        idle = 0;
        seek_ms = 0;
    } else if (strcmp(line, "once") == 0 && argument != NULL) {
        /* Toca so uma vez (som de abertura e clique numa faixa): carga o
         * ficheiro e para no fim, deixando o player vivo a espera. */
        track_count = 0;
        track_index = 0;
        add_path(argument);
        qsort(tracks, (size_t)track_count, sizeof(tracks[0]), compare_tracks);
        stopped = 0;
        paused = 0;
        once_request = 1;
        idle = 0;
        seek_ms = 0;
    } else if (strcmp(line, "quit") == 0) {
        quit_requested = 1;
    }
}

/* Le tudo o que estiver no fifo (nunca bloqueia: O_NONBLOCK). */
static void cmd_poll(void)
{
    static char pending[1024];
    static size_t pending_length;
    char buffer[256];
    ssize_t got;

    if (cmd_fd < 0)
        return;
    got = read(cmd_fd, buffer, sizeof(buffer) - 1);
    if (got <= 0)
        return;
    if (pending_length + (size_t)got >= sizeof(pending))
        pending_length = 0;
    memcpy(pending + pending_length, buffer, (size_t)got);
    pending_length += (size_t)got;
    pending[pending_length] = '\0';
    for (;;) {
        char *newline = strchr(pending, '\n');
        size_t length;

        if (newline == NULL)
            break;
        *newline = '\0';
        length = strlen(pending);
        while (length > 0 && pending[length - 1] == '\r')
            pending[--length] = '\0';
        if (length > 0)
            cmd_apply(pending);
        memmove(pending, newline + 1,
            pending_length - (size_t)(newline + 1 - pending));
        pending_length -= (size_t)(newline + 1 - pending);
        pending[pending_length] = '\0';
    }
}


/*
 * Aplica os comandos que o desktop deixou em /var/run/girotron-player.request
 * quando o player ainda nao existia (por exemplo, "play" na janela do Player
 * depois de uma reproducao anterior ter terminado). O ficheiro e apagado
 * depois de lido: cada pedido e aplicado uma so vez.
 */
static void apply_pending_requests(void)
{
    FILE *file = fopen(REQUEST_PATH, "r");
    char line[256];

    if (file == NULL)
        return;
    while (fgets(line, sizeof(line), file) != NULL) {
        size_t length = strlen(line);

        while (length > 0 && (line[length - 1] == '\n' ||
                line[length - 1] == '\r'))
            line[--length] = '\0';
        if (length > 0)
            cmd_apply(line);
    }
    fclose(file);
    unlink(REQUEST_PATH);
}

/* ------------------------- Laco de reproducao ---------------------------- */

static void play_tracks(int once)
{
    for (;;) {
        track_t *track;
        FILE *file;
        long remaining;
        int wanted_index;
        int failed;

        if (quit_requested || stopped || track_count == 0)
            break;
        if (track_index < 0 || track_index >= track_count)
            track_index = 0;
        track = &tracks[track_index];
        if (audio_setup(track->rate, track->channels == 2 ? 2 : 1) != 0) {
            state_write("erro");
            break;
        }
        file = fopen(track->path, "rb");
        if (file == NULL || fseek(file, (long)track->data_offset, SEEK_SET)
            != 0) {
            if (file != NULL)
                fclose(file);
            say("nao consegui abrir a faixa");
            track_index = (track_index + 1) % track_count;
            continue;
        }
        remaining = (long)track->data_length;
        played_ms = 0;
        state_write("tocando");
        wanted_index = track_index;
        failed = 0;
        while (remaining > 0 && !quit_requested && !stopped && !signal_seen) {
            if (paused) {
                state_write("pausa");
                usleep(60000);
                cmd_poll();
                if (track_index != wanted_index)
                    break;
                continue;
            }
            if (seek_ms > 0) {
                unsigned int frame = track->channels * (track->bits / 8);
                long byte = (long)(((unsigned long)seek_ms *
                    track->rate / 1000) * frame);

                if (byte > (long)track->data_length)
                    byte = (long)track->data_length;
                if (fseek(file, (long)track->data_offset + byte,
                        SEEK_SET) != 0)
                    break;
                remaining = (long)track->data_length - byte;
                played_ms = seek_ms;
                seek_ms = 0;
            }
            if (play_chunk(file, track, &remaining) != 0) {
                failed = 1;
                break;
            }
            state_write("tocando");
            cmd_poll();
            if (track_index != wanted_index)
                break;                      /* o utilizador mudou de faixa */
        }
        fclose(file);
        if (failed) {
            /* Escrita recusada pelo /dev/audio: o estado diz "erro" para a
             * janela do Player mostrar exatamente isso (nao "fim"). */
            state_write("erro");
            break;
        }
        if (quit_requested || stopped)
            break;
        if (once || once_request) {
            once_request = 0;
            break;
        }
        track_index = (track_index + 1) % track_count;
    }
    idle = 1;
    {
        /* Diagnostico legivel na janela do Player: motivo do fim + fragmentos
         * escritos. "fim:0" significa que o laco terminou sem escrever nada
         * (sinal ou paragem), "fim:33" que tocou 33 fragmentos. */
        char final_state[24];

        /* Estado final legivel na janela do Player: motivo + fragmentos
         * escritos (0 = nao chegou a tocar nada). */
        snprintf(final_state, sizeof(final_state), "%s:%u",
            stopped ? "parado" : "fim", chunks_written);
        state_write(final_state);
    }
}

/* ------------------------------- main ------------------------------------ */

static void on_signal(int signo)
{
    (void)signo;
    signal_seen = 1;
}

/* O volume e partilhado com o desktop: /var/run/girotron-som.volume. */
static void shared_volume_load(void)
{
    FILE *file = fopen("/var/run/girotron-som.volume", "r");
    int value = -1;
    int mute = 0;

    if (file == NULL)
        return;
    if (fscanf(file, "%d %d", &value, &mute) >= 1 && value >= 0 &&
        value <= 100) {
        volume = value;
        muted = mute != 0;
    }
    fclose(file);
}

static void shared_volume_save(void)
{
    FILE *file = fopen("/var/run/girotron-som.volume", "w");

    if (file == NULL)
        return;
    fprintf(file, "%d %d\n", volume, muted ? 1 : 0);
    fclose(file);
}

static void usage(void)
{
    printf("uso: player [--once] [--list] [--volume N] [ficheiro|pasta ...]\n"
        "  sem argumentos: toca os .wav de %s\n"
        "  fifo de comandos: %s\n", SONS_DIR, CMD_PATH);
}

int main(int argc, char **argv)
{
    int index;
    int once = 0;
    int list = 0;
    struct stat info;

    signal(SIGTERM, on_signal);
    signal(SIGINT, on_signal);
    signal(SIGPIPE, SIG_IGN);

    shared_volume_load();
    for (index = 1; index < argc; index++) {
        if (strcmp(argv[index], "--once") == 0)
            once = 1;
        else if (strcmp(argv[index], "--list") == 0)
            list = 1;
        else if (strcmp(argv[index], "--volume") == 0 && index + 1 < argc)
            volume = atoi(argv[++index]);
        else if (argv[index][0] == '-' && argv[index][1] == '-') {
            usage();
            return 2;
        } else
            add_path(argv[index]);
    }
    if (track_count == 0)
        add_path(SONS_DIR);
    qsort(tracks, (size_t)track_count, sizeof(tracks[0]), compare_tracks);

    if (list) {
        for (index = 0; index < track_count; index++)
            printf("%2d  %s  (%u Hz, %u canais, %u bits, %u ms)\n",
                index + 1, tracks[index].path, tracks[index].rate,
                tracks[index].channels, tracks[index].bits,
                tracks[index].duration_ms);
        if (track_count == 0)
            printf("sem faixas de audio\n");
        return 0;
    }
    if (track_count == 0) {
        say("sem faixas de audio (nem em " SONS_DIR ")");
        state_write("vazio");
        if (once)
            return 1;
    }
    /* FIFO de comandos: abre sem bloquear (o desktop pode ainda nao existir). */
    unlink(CMD_PATH);
    if (mkfifo(CMD_PATH, 0666) == 0)
        cmd_fd = open(CMD_PATH, O_RDONLY | O_NONBLOCK);
    if (stat(SONS_DIR, &info) == 0)
        (void)info;
    /* Pedidos deixados pelo desktop antes de este player existir. */
    apply_pending_requests();

    play_tracks(once);
    if (!once) {
        /*
         * Player residente: depois de tocar, fica a espera de comandos do
         * desktop (fifo) em vez de terminar. E o que permite o som de abertura
         * e o botao PLAY usarem o MESMO processo -- o driver de audio nao
         * aceita duas aberturas de /dev/audio ao mesmo tempo.
         */
        for (;;) {
            if (idle) {
                cmd_poll();
                if (quit_requested || signal_seen)
                    break;
                usleep(100000);
                continue;
            }
            play_tracks(0);
            if (quit_requested || signal_seen)
                break;
        }
    }
    audio_close();
    if (cmd_fd >= 0)
        close(cmd_fd);
    unlink(CMD_PATH);
    shared_volume_save();
    printf("player: fim (%d faixas)\n", track_count);
    return 0;
}