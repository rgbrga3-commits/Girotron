#!/usr/bin/env python3
"""Auditoria FAT com as regras do Windows (FATGEN 1.03 + o que o chkdsk corrige).

O fsck.vfat e o mtools sao tolerantes em pontos que o Windows 10 nao e. Este
script percorre a imagem como o driver FAT do Windows faz e grita nos casos que
levam o chkdsk a "reparar" o volume (e a estragar o ficheiro que la esta):
BPB/FSInfo/backup do boot sector, FAT[0]/FAT[1] (media, EOC, flag de volume
sujo), entradas de diretorio (nomes 8.3, atributos, datas/horas), LFN (ordem,
checksum, orfaos), cadeias (tamanho vs clusters, EOC, ciclos, clusters
perdidos, cruzamentos) e a contagem de livres do FSInfo.

Uso: python fat_windows_audit.py imagem.img
Sai com 1 quando encontra pelo menos um problema.
"""

from __future__ import annotations

import struct
import sys
from pathlib import Path

EOC32 = 0x0FFFFFF8
BAD32 = 0x0FFFFFF7


def u16(data: bytes, offset: int) -> int:
    return struct.unpack_from("<H", data, offset)[0]


def u32(data: bytes, offset: int) -> int:
    return struct.unpack_from("<I", data, offset)[0]


class Audit:
    def __init__(self, path: Path) -> None:
        self.path = path
        self.data = path.read_bytes()
        self.problems: list[str] = []
        self.notes: list[str] = []
        self.allocated: set[int] = set()
        self.reachable: set[int] = set()
        self.owner: dict[int, str] = {}
        self.free_info = 0xFFFFFFFF

    def problem(self, message: str) -> None:
        self.problems.append(message)

    def note(self, message: str) -> None:
        self.notes.append(message)

    def sector(self, lba: int, count: int = 1) -> bytes:
        start = lba * getattr(self, "bps", 512)
        return self.data[start:start + count * getattr(self, "bps", 512)]

    # ------------------------------------------------------------------- boot
    def read_bpb(self) -> bool:
        boot = self.sector(0)
        if len(boot) < 512:
            self.problem("imagem menor que um setor")
            return False
        if boot[510] != 0x55 or boot[511] != 0xAA:
            self.problem("assinatura 0x55AA ausente no setor 0")
        self.bps = u16(boot, 11)
        self.spc = boot[13]
        self.rsvd = u16(boot, 14)
        self.numfats = boot[16]
        self.rootent = u16(boot, 17)
        self.tot16 = u16(boot, 19)
        self.fatsz16 = u16(boot, 22)
        self.tot32 = u32(boot, 32)
        self.fatsz32 = u32(boot, 36)
        self.extflags = u16(boot, 40)
        self.fsver = u16(boot, 42)
        self.rootclus = u32(boot, 44)
        self.fsinfo = u16(boot, 48)
        self.bkboot = u16(boot, 50)
        self.fatsz = self.fatsz16 or self.fatsz32
        self.total = self.tot16 or self.tot32
        self.rootdir_sectors = ((self.rootent * 32) + self.bps - 1) // self.bps
        self.fat_lba = self.rsvd
        self.data_lba = self.rsvd + self.numfats * self.fatsz + self.rootdir_sectors
        self.cluster_bytes = self.bps * self.spc
        self.total_clusters = (self.total - self.data_lba) // self.spc
        self.max_cluster = self.total_clusters + 1
        self.bits = 32 if self.fatsz16 == 0 else 16
        if self.bps not in (512, 1024, 2048, 4096):
            self.problem(f"BytsPerSec invalido: {self.bps}")
        if self.spc == 0 or self.spc & (self.spc - 1):
            self.problem(f"SecPerClus invalido: {self.spc}")
        if self.numfats < 1:
            self.problem(f"NumFATs invalido: {self.numfats}")
        if self.fatsz == 0:
            self.problem("FATSz=0")
        if self.total == 0:
            self.problem("TotSec=0")
        if self.bits == 32:
            if self.rootent != 0:
                self.problem(f"RootEntCnt={self.rootent} num volume FAT32")
            if self.fsver != 0:
                self.problem(f"FSVer != 0 ({self.fsver}) num volume FAT32")
            if self.rootclus < 2 or self.rootclus > self.max_cluster:
                self.problem(f"RootClus fora do intervalo: {self.rootclus}")
            if self.fsinfo not in (0, 1, 2, 3):
                self.problem(f"FSInfo={self.fsinfo} (o Windows usa 1)")
            if self.bkboot not in (0, 6):
                self.problem(f"BkBootSec={self.bkboot} (o Windows usa 6)")
        else:
            if self.rootent == 0:
                self.problem(f"FAT{self.bits} com RootEntCnt=0")
            if self.rootclus != 0:
                self.problem(f"RootClus={self.rootclus} num volume FAT{self.bits}")
        self.note(
            f"bps={self.bps} spc={self.spc} rsvd={self.rsvd} fats={self.numfats} "
            f"fatsz={self.fatsz} total={self.total} clusters={self.total_clusters} "
            f"FAT{self.bits} extflags=0x{self.extflags:04x}"
        )
        return True

    def check_backup(self) -> None:
        if self.bits != 32 or not self.bkboot:
            return
        main = self.sector(0)
        backup = self.sector(self.bkboot)
        if len(backup) < 512:
            self.problem("setor de boot de reserva fora da imagem")
            return
        if main[:510] != backup[:510]:
            diffs = [i for i in range(510) if main[i] != backup[i]]
            self.problem(
                "boot sector de reserva difere do principal nos bytes "
                + ",".join(str(i) for i in diffs[:12])
            )

    def check_fsinfo(self) -> None:
        if self.bits != 32 or not self.fsinfo:
            return
        info = self.sector(self.fsinfo)
        if u32(info, 0) != 0x41615252:
            self.problem("FSInfo: assinatura inicial (0x41615252) ausente")
        if u32(info, 484) != 0x61417272:
            self.problem("FSInfo: assinatura estrutural (0x61417272) ausente")
        self.free_info = u32(info, 488)
        self.next_info = u32(info, 492)
        if self.free_info != 0xFFFFFFFF and self.free_info > self.total_clusters:
            self.problem(
                f"FSInfo: livres={self.free_info} > clusters={self.total_clusters}"
            )
        if self.next_info != 0xFFFFFFFF and not (
            2 <= self.next_info <= self.max_cluster
        ):
            self.problem(f"FSInfo: next_free={self.next_info} fora do intervalo")

    # -------------------------------------------------------------------- FAT
    def fat_entry(self, cluster: int, table: int = 0) -> int:
        base = (self.fat_lba + table * self.fatsz) * self.bps
        if self.bits == 32:
            return u32(self.data, base + cluster * 4) & 0x0FFFFFFF
        if self.bits == 16:
            return u16(self.data, base + cluster * 2)
        offset = base + cluster + cluster // 2
        value = u16(self.data, offset)
        return (value >> 4) if cluster & 1 else (value & 0x0FFF)

    def chain_limit(self) -> tuple[int, int]:
        if self.bits == 32:
            return EOC32, BAD32
        if self.bits == 16:
            return 0xFFF8, 0xFFF7
        return 0xFF8, 0xFF7

    def check_fat_tables(self) -> None:
        media = {32: 0x0FFFFFF8, 16: 0xFFF8, 12: 0xFF8}[self.bits]
        first = self.fat_entry(0)
        if first != media:
            self.problem(f"FAT[0]=0x{first:x} (o Windows espera 0x{media:x})")
        second = self.fat_entry(1)
        if self.bits == 32:
            dirty = (second & 0x08000000) == 0
            hard = (second & 0x04000000) != 0
            self.note(f"FAT[1]=0x{second:08x} sujo={dirty} erro_grave={hard}")
            if dirty:
                self.problem(
                    "volume marcado SUJO (FAT[1] bit 27 a 0): o Windows corre o "
                    "chkdsk no proximo arranque"
                )
        if self.numfats > 1:
            span = self.fatsz * self.bps
            a = self.fat_lba * self.bps
            b = (self.fat_lba + self.fatsz) * self.bps
            if self.data[a:a + span] != self.data[b:b + span]:
                self.problem("FAT#1 difere da FAT#0 (o chkdsk pede reparacao)")
            else:
                self.note("FAT#1 == FAT#0")

    def walk_chain(self, cluster: int, label: str) -> int:
        limit, bad = self.chain_limit()
        count = 0
        seen: set[int] = set()
        while 2 <= cluster <= self.max_cluster:
            if cluster in seen:
                self.problem(f"{label}: ciclo na cadeia no cluster {cluster}")
                break
            seen.add(cluster)
            self.reachable.add(cluster)
            if cluster in self.owner:
                self.problem(
                    f"{label}: cluster {cluster} ja usado por {self.owner[cluster]}"
                )
            else:
                self.owner[cluster] = label
            count += 1
            value = self.fat_entry(cluster)
            if value == bad:
                self.problem(f"{label}: cluster {cluster} marcado mau")
                break
            if value >= limit:
                break
            cluster = value
        return count

    # ------------------------------------------------------------------- dirs
    def dir_entries(self, offset: int, size: int):
        for index in range(0, size, 32):
            yield offset + index, self.data[offset + index:offset + index + 32]

    def walk_dir(self, cluster: int, path: str, depth: int = 0) -> None:
        if depth > 16:
            self.problem(f"{path}: profundidade de pastas excessiva")
            return
        if cluster == 0 and self.bits != 32:
            start = (self.data_lba - self.rootdir_sectors) * self.bps
            length = self.rootdir_sectors * self.bps
        else:
            start = (self.data_lba + (cluster - 2) * self.spc) * self.bps
            length = self.cluster_bytes
            self.walk_chain(cluster, f"pasta {path}")
        lfn_sum = None
        lfn_expected = 0
        for _offset, raw in self.dir_entries(start, length):
            if len(raw) < 32:
                break
            if raw[0] == 0x00:
                break
            if raw[0] == 0xE5:
                lfn_sum, lfn_expected = None, 0
                continue
            attr = raw[11]
            if attr == 0x0F:
                order = raw[0]
                index = order & 0x1F
                if index == 0:
                    self.problem(f"{path}: LFN com ordem 0")
                if lfn_sum is None:
                    lfn_sum = raw[13]
                    lfn_expected = index
                elif raw[13] != lfn_sum:
                    self.problem(f"{path}: LFN com checksums diferentes")
                if index != lfn_expected:
                    self.problem(
                        f"{path}: LFN fora de ordem (esperado {lfn_expected}, "
                        f"lido {index})"
                    )
                lfn_expected = index - 1
                continue
            short = raw[0:11]
            name = self.short_name(short)
            full = f"{path}/{name}"
            self.check_dirent(full, raw, path)
            if lfn_sum is not None:
                if lfn_sum != self.checksum(short):
                    self.problem(
                        f"{full}: LFN checksum 0x{lfn_sum:02x} != "
                        f"0x{self.checksum(short):02x} (o Windows mostra o nome "
                        "8.3 e chama orfao ao LFN)"
                    )
                if lfn_expected != 0:
                    self.problem(f"{full}: LFN incompleto ({lfn_expected} em falta)")
            lfn_sum, lfn_expected = None, 0
            if attr & 0x10 and name not in (".", ".."):
                if self.bits == 32:
                    child = u16(raw, 26) | (u16(raw, 20) << 16)
                else:
                    child = u16(raw, 26)
                if child >= 2:
                    self.walk_dir(child, full, depth + 1)
                else:
                    self.problem(f"{full}: pasta sem cluster ({child})")

    @staticmethod
    def short_name(short: bytes) -> str:
        base = short[0:8].decode("latin-1").rstrip()
        ext = short[8:11].decode("latin-1").rstrip()
        return f"{base}.{ext}" if ext else base

    @staticmethod
    def checksum(short: bytes) -> int:
        total = 0
        for byte in short:
            total = (((total & 1) << 7) + (total >> 1) + byte) & 0xFF
        return total

    def check_dirent(self, full: str, raw: bytes, path: str) -> None:
        attr = raw[11]
        allowed = set("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789$%'-_@~`!(){}^#&")
        base = raw[0:8].decode("latin-1")
        ext = raw[8:11].decode("latin-1")
        for ch in base.rstrip() + ext.rstrip():
            if ch not in allowed:
                self.problem(f"{full}: caracter invalido no nome 8.3: {ch!r}")
        if base[0] == " ":
            self.problem(f"{full}: nome 8.3 comeca por espaco")
        if attr & 0xC0:
            self.problem(f"{full}: atributo com bits reservados (0x{attr:02x})")
        if attr & 0x08 and path != "":
            self.problem(f"{full}: etiqueta de volume fora da raiz")
        for time_value in (u16(raw, 14), u16(raw, 22)):
            hour = time_value >> 11
            minute = (time_value >> 5) & 0x3F
            second = (time_value & 0x1F) * 2
            if hour > 23 or minute > 59 or second > 59:
                self.problem(f"{full}: hora invalida 0x{time_value:04x}")
        for date in (u16(raw, 16), u16(raw, 18), u16(raw, 24)):
            month = (date >> 5) & 0x0F
            day = date & 0x1F
            if not (1 <= month <= 12) or not (1 <= day <= 31):
                self.problem(f"{full}: data invalida 0x{date:04x}")
        size = u32(raw, 28)
        if self.bits == 32:
            cluster = u16(raw, 26) | (u16(raw, 20) << 16)
        else:
            cluster = u16(raw, 26)
        if attr & 0x10:
            if size != 0:
                self.problem(f"{full}: pasta com tamanho {size}")
            return
        if size == 0:
            if cluster != 0:
                self.problem(f"{full}: ficheiro vazio com cluster {cluster}")
            return
        if cluster < 2:
            self.problem(f"{full}: ficheiro com {size} bytes e cluster {cluster}")
            return
        count = self.walk_chain(cluster, full)
        need = (size + self.cluster_bytes - 1) // self.cluster_bytes
        if count < need:
            self.problem(
                f"{full}: tamanho {size} precisa de {need} clusters e a cadeia "
                f"tem {count} (o chkdsk trunca o ficheiro)"
            )
        elif count > need:
            self.problem(f"{full}: cadeia com {count} clusters para {need} (a mais)")
        self.note(f"{full}: {size} bytes em {count} clusters")

    # ------------------------------------------------------------------- main
    def run(self) -> int:
        if not self.read_bpb():
            return 1
        self.check_backup()
        self.check_fsinfo()
        self.check_fat_tables()
        root = self.rootclus if self.bits == 32 else 0
        self.walk_dir(root, "")
        limit, bad = self.chain_limit()
        for cluster in range(2, self.max_cluster + 1):
            value = self.fat_entry(cluster)
            if 2 <= value < limit and value != bad:
                self.allocated.add(cluster)
        lost = self.allocated - self.reachable
        if lost:
            self.problem(
                f"{len(lost)} clusters perdidos (alocados fora de qualquer "
                "cadeia) -- o chkdsk converte-os em .CHK: "
                + ",".join(str(c) for c in sorted(lost)[:10])
            )
        free = self.total_clusters - len(self.reachable)
        if self.free_info not in (0xFFFFFFFF, free):
            self.problem(f"FSInfo diz {self.free_info} livres; a FAT diz {free}")
        for line in self.notes:
            print("nota  ", line)
        for line in self.problems:
            print("ERRO  ", line)
        print(f"{len(self.problems)} problema(s) encontrados")
        return 1 if self.problems else 0


def main(argv: list[str]) -> int:
    if len(argv) != 2:
        print(__doc__)
        return 2
    return Audit(Path(argv[1])).run()


if __name__ == "__main__":
    sys.exit(main(sys.argv))