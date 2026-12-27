#!/usr/bin/env python3
"""Prepara o som de abertura do GiroTron em /desktop/sons/girotron-startup.wav.

Sem origem, gera um acorde ascendente curto (C5-E5-G5-C6) em PCM 16 bits -- o
som de abertura proprio do projeto, sem depender de rede nem de licencas.

Com origem (2.o argumento), copia um WAV existente **desde que o player o saiba
tocar**: PCM (format 1), 8 ou 16 bits, 1 ou 2 canais, 8000..192000 Hz. Se nao
estiver nesse formato, a conversao e recusada em vez de gerar um ficheiro que
depois nao toca.

Uso:
    python3 Make-GiroTron-StartupSound.py <saida.wav> [origem.wav]
"""

import math
import shutil
import struct
import sys
import wave

RATE = 44100
CHANNELS = 1
WIDTH = 2           # 16 bits
NOTES = (523.25, 659.25, 783.99, 1046.50)   # C5 E5 G5 C6
NOTE_SECONDS = 0.42
GAP_SECONDS = 0.06
PLAYER_MIN_RATE = 8000
PLAYER_MAX_RATE = 192000


def note_samples(freq, seconds, amplitude):
    """Uma nota com ataque curto, decaimento e um leve 2.o harmonico."""
    total = int(RATE * seconds)
    out = []
    for index in range(total):
        t = index / RATE
        # Envelope: ataque de 12 ms, decaimento exponencial.
        attack = min(1.0, t / 0.012)
        decay = math.exp(-2.6 * t / seconds)
        envelope = attack * decay
        value = (math.sin(2 * math.pi * freq * t) +
                 0.28 * math.sin(4 * math.pi * freq * t))
        sample = amplitude * envelope * value
        if sample > 1.0:
            sample = 1.0
        if sample < -1.0:
            sample = -1.0
        out.append(int(sample * 32767))
    return out


def generate(path):
    frames = []
    for freq in NOTES:
        frames.extend(note_samples(freq, NOTE_SECONDS, 0.55))
        frames.extend([0] * int(RATE * GAP_SECONDS))
    # Duas notas finais mais suaves para fechar.
    frames.extend(note_samples(NOTES[-1], 0.30, 0.35))
    frames.extend(note_samples(NOTES[0] * 2, 0.45, 0.30))

    with wave.open(path, "wb") as output:
        output.setnchannels(CHANNELS)
        output.setsampwidth(WIDTH)
        output.setframerate(RATE)
        output.writeframes(struct.pack("<{}h".format(len(frames)), *frames))
    print("gerado: {} ({} amostras, {:.2f} s)".format(
        path, len(frames), len(frames) / RATE))


def check_playable(path):
    """Valida que o WAV esta no formato que o player (PCM) sabe tocar."""
    with wave.open(path, "rb") as handle:
        channels = handle.getnchannels()
        width = handle.getsampwidth()
        rate = handle.getframerate()
        frames = handle.getnframes()
    if channels not in (1, 2):
        raise SystemExit("{}: {} canais (o player so toca 1 ou 2)".format(
            path, channels))
    if width not in (1, 2):
        raise SystemExit("{}: {}-bit (o player so toca 8 ou 16 bits)".format(
            path, width * 8))
    if not PLAYER_MIN_RATE <= rate <= PLAYER_MAX_RATE:
        raise SystemExit("{}: {} Hz fora de {}-{}".format(
            path, rate, PLAYER_MIN_RATE, PLAYER_MAX_RATE))
    return channels, rate, width * 8, frames / rate if rate else 0


def main(argv):
    if len(argv) < 2:
        print(__doc__)
        return 2
    target = argv[1]
    if len(argv) > 2:
        channels, rate, bits, seconds = check_playable(argv[2])
        shutil.copyfile(argv[2], target)
        print("copiado: {} -> {} ({} canais, {} Hz, {}-bit, {:.2f} s)".format(
            argv[2], target, channels, rate, bits, seconds))
    else:
        generate(target)
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))