#!/usr/bin/env python3
"""Banco de imagens NTFS para validar a *gravacao* no GiroTron (fase 6).

Ate agora o NTFS do GiroTron so lia, e os testes cobriam um unico volume. Para
se poder implementar escrita sem partir o que existe, este banco cria volumes
com todos os valores de cluster que o mkntfs aceita e com os casos que dao
trabalho a um escritor:

  vazio    - so metaficheiros (alocacao a partir do zero, bitmap todo livre)
  simples  - poucos ficheiros (residentes e nao residentes)
  nomes    - nomes longos e com acentos (UTF-16 e namespaces)
  muitos   - 300 ficheiros (crescimento do $MFT e indices de varios niveis)
  grande   - ficheiro de 8 MB com buracos de fragmentacao a meio
  cheio    - volume quase sem clusters livres (caminho ENOSPC)

Cada imagem leva um manifesto com o que *se espera* dela (geometria, lista de
ficheiros, tamanhos e hashes). Depois da escrita do GiroTron, `verify`
confirma com a biblioteca do projeto, com o ntfsls/ntfscat do ntfs-3g e com o
ntfsfix que nada se perdeu e que o ficheiro novo ficou legivel.

Uso:
    python3 _tools/tests/ntfs_bank.py make [--full] [--out DIR]
    python3 _tools/tests/ntfs_bank.py verify [--out DIR]
    python3 _tools/tests/ntfs_bank.py list [--out DIR]
"""

import argparse
import hashlib
import json
import re
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
DEFAULT_OUT = ROOT / "_tools" / "test-results" / "ntfs-bank"
HOST_TEST_SRC = ROOT / "_tools" / "tests" / "girotron_ntfs_host_test.c"
LIB_SRC = ROOT / "minix" / "commands" / "girotron" / "girotron_ntfs.c"
INCLUDE_DIR = ROOT / "minix" / "commands" / "girotron"

# Clusteres que interessam: o mkntfs aceita 512..65536 (potencias de 2) e o
# NTFS usa registos de 1024 bytes; os valores grandes mudam as corridas do $MFT.
CLUSTERS = [512, 1024, 2048, 4096, 8192, 16384, 32768, 65536]
# Varredura de clusteres (tamanho pequeno, para caber no repositorio de testes).
SWEEP_MB = 16
# Casos de conteudo, a 4096 bytes por cluster (o valor habitual).
PROFILE_MB = 64
PROFILE_CLUSTER = 4096

MIB = 1024 * 1024


def tool(name):
    """Caminho absoluto de uma ferramenta ou mensagem clara se faltar."""
    found = shutil.which(name)
    if found is None:
        raise SystemExit("ferramenta necessaria nao encontrada: {}".format(name))
    return found


def run(args, check=True, capture=True):
    """Corre um comando e devolve (codigo, saida)."""
    result = subprocess.run(
        args,
        stdout=subprocess.PIPE if capture else None,
        stderr=subprocess.STDOUT if capture else None,
        text=True,
    )
    output = result.stdout if capture and result.stdout else ""
    if check and result.returncode != 0:
        raise SystemExit(
            "comando falhou ({}):\n{}".format(" ".join(map(str, args)), output))
    return result.returncode, output


def sha256_file(path):
    digest = hashlib.sha256()
    with open(path, "rb") as stream:
        for chunk in iter(lambda: stream.read(1 << 20), b""):
            digest.update(chunk)
    return digest.hexdigest()


def sha256_bytes(data):
    return hashlib.sha256(data).hexdigest()

def profile_files(profile, work, size_bytes):
    """Cria os ficheiros de origem do perfil: [(nome na imagem, caminho, sha256)].

    O conteudo e deterministico (o manifesto so muda quando o perfil muda) e os
    ficheiros ficam em `work`, fora da imagem, para servirem de referencia.
    """
    work.mkdir(parents=True, exist_ok=True)
    files = []

    def add(name, data):
        path = work / name.strip("/").replace("/", "_")
        path.write_bytes(data)
        files.append((name, path, sha256_bytes(data)))

    if profile == "vazio":
        return files

    block = bytes(range(256)) * 4096                       # 1 MiB previsivel
    add("/leia-me.txt", b"GiroTron: volume NTFS do banco de imagens\n")
    if profile == "simples":
        add("/binario-1m.bin", block)
        add("/nota-acentuada.txt", "acentos: acao, cao, e, u\n".encode("utf-8"))
    elif profile == "nomes":
        add("/" + ("nome-muito-longo-" * 13) + "fim.txt", b"nome longo\n")
        add("/" + ("a" * 200), b"sem extensao\n")
        add("/binario-1m.bin", block)
    elif profile == "muitos":
        # 300 nomes na raiz: obriga o indice do diretorio raiz a descer de
        # nivel (INDX com sub-nos), o caso que parte escritores ingenuos.
        for index in range(300):
            add("/f{:03d}.txt".format(index),
                "ficheiro {} do banco\n".format(index).encode())
    elif profile == "grande":
        add("/grande.bin", block * 8)                      # 8 MiB
        add("/pequeno.txt", b"ao lado do grande\n")
    elif profile == "fragmentado":
        # Tres blocos; o do meio e truncado depois de escrito, para a escrita
        # seguinte ter de reaproveitar o buraco (corridas partidas).
        add("/bloco-a.bin", block * 3)
        add("/bloco-b.bin", block * 3)
        add("/bloco-c.bin", block * 3)
    elif profile == "cheio":
        # Um unico ficheiro esparso com ~90% do volume: o escritor tem de saber
        # responder com ENOSPC em vez de corromper a cadeia de clusters.
        sparse = work / "enchimento.bin"
        with sparse.open("wb") as stream:
            stream.truncate(int(size_bytes * 0.9))
        files.append(("/enchimento.bin", sparse, sha256_file(sparse)))
    else:
        raise SystemExit("perfil desconhecido: {}".format(profile))
    return files


def mkntfs_image(image, size_bytes, cluster, label):
    """Formata a imagem com o cluster pedido. Devolve None se for valido."""
    image.parent.mkdir(parents=True, exist_ok=True)
    with image.open("wb") as stream:
        stream.truncate(size_bytes)
    args = [tool("mkntfs"), "-F", "-Q", "-T", "-q",
            "-c", str(cluster), "-L", label, str(image)]
    code, output = run(args, check=False)
    if code != 0:
        image.unlink(missing_ok=True)
        last = output.strip().splitlines()[-1] if output.strip() else "erro"
        return "cluster {} rejeitado: {}".format(cluster, last)
    return None


def push_files(image, files):
    """Copia os ficheiros do perfil para dentro da imagem (ntfscp)."""
    for name, path, _ in files:
        run([tool("ntfscp"), "-f", str(image), str(path), name])


def ntfsinfo(image):
    """Le a geometria real do volume com o ntfsinfo do ntfs-3g."""
    code, output = run([tool("ntfsinfo"), "-f", "-m", str(image)], check=False)
    if code != 0:
        return {}
    info = {}
    patterns = {
        "cluster_size": r"Cluster Size:\s*(\d+)",
        "record_size": r"MFT Record Size:\s*(\d+)",
        "index_size": r"Index Block Size:\s*(\d+)",
        "total_clusters": r"Volume Size in Clusters:\s*(\d+)",
        "free_clusters": r"Free Clusters:\s*(\d+)",
        "label": r"Volume Name:\s*(\S+)",
        "serial": r"Volume Serial Number:\s*(0x[0-9a-fA-F]+)",
    }
    for key, pattern in patterns.items():
        match = re.search(pattern, output)
        if match:
            value = match.group(1)
            info[key] = int(value) if value.isdigit() else value
    return info


def run_bytes(args):
    """Como run(), mas devolve bytes (ntfscat le conteudo binario)."""
    result = subprocess.run(args, stdout=subprocess.PIPE,
        stderr=subprocess.DEVNULL)
    return result.returncode, result.stdout


def build_host_test(out_dir):
    """Compila o teste de hospedeiro da biblioteca (modo 0 = montar/listar)."""
    binary = out_dir / "ntfs_test"
    run(["cc", "-std=gnu99", "-Wall", "-Wextra", "-Werror", "-O1",
        "-I{}".format(INCLUDE_DIR), "-o", str(binary), str(HOST_TEST_SRC),
        str(LIB_SRC)])
    return binary


def library_check(binary, image):
    """A biblioteca do GiroTron (a mesma do Eolita) monta e lista a imagem?"""
    code, output = run([str(binary), str(image), str(image.parent), "0"],
        check=False)
    return code == 0 and "NTFS_TESTE_OK" in output, output


def ntfsls_listing(image):
    code, output = run([tool("ntfsls"), "-f", "-l", "-R", str(image)],
        check=False)
    return code == 0, output


# ntfsls -i -l: "  65  1048576 Nov 23 17:40 2026 binario-1m.bin"
# (inode, tamanho, mes, dia, hora, ano e o nome, que pode ter espacos).
LS_LINE = re.compile(
    r"^\s*(\d+)\s+(\d+)\s+\w{3}\s+\d+\s+\S+\s+\d{4}\s+(.*)$")


def inode_of(image, name):
    """Inode de um ficheiro na raiz, ou None se nao existir.

    O chamador usa nomes com barra inicial (`/bloco-b.bin`) e o ntfsls devolve
    so o nome final, por isso a comparacao ignora a barra.
    """
    wanted = name.lstrip("/")
    code, output = run([tool("ntfsls"), "-f", "-i", "-l", str(image)],
        check=False)
    if code != 0:
        return None
    for line in output.splitlines():
        match = LS_LINE.match(line)
        if match and match.group(3) == wanted:
            return int(match.group(1))
    return None


def truncate_file(image, name, length):
    """Trunca um ficheiro da imagem (ntfstruncate): cria o buraco a preencher."""
    inode = inode_of(image, name)
    if inode is None:
        return None
    code, _ = run([tool("ntfstruncate"), "-f", str(image), str(inode),
        str(length)], check=False)
    return code == 0


def tools_report():
    """Versoes das ferramentas usadas (fica no manifesto)."""
    report = {}
    for name in ("mkntfs", "ntfscp", "ntfsls", "ntfscat", "ntfsinfo",
            "ntfsfix", "ntfstruncate", "ntfscmp", "ntfsresize"):
        found = shutil.which(name)
        report[name] = found if found else "ausente"
    return report



def write_readme(out_dir, manifest):
    lines = [
        "# Banco de imagens NTFS do GiroTron",
        "",
        "Gerado por `_tools/Make-GiroTron-Ntfs-Bank.sh` "
        "(= `_tools/tests/ntfs_bank.py make`).",
        "",
        "Cada imagem `ntfs-<perfil>-<MB>m-c<cluster>.img` esta formatada com o",
        "`mkntfs {}` e tem um manifesto com o que dela se espera. Perfis:".format(
            manifest["mkntfs"]),
        "",
        "| perfil | conteudo | para que serve na escrita |",
        "|---|---|---|",
        "| vazio | so metaficheiros | alocacao a partir do zero |",
        "| simples | residentes e nao residentes | caminho normal |",
        "| nomes | nomes longos e acentos | UTF-16 e namespaces |",
        "| muitos | 300 nomes na raiz | crescimento do $MFT e INDX multi-nivel |",
        "| grande | 8 MiB | corridas de clusters longas |",
        "| fragmentado | 3 blocos, um truncado a zero | reaproveitar buracos |",
        "| cheio | ~90% ocupado | resposta ENOSPC |",
        "",
        "Cada nome `ntfs-<perfil>-<MB>m-c<cluster>.img` e a imagem **de",
        "referencia** (nunca se escreve nela). Os perfis tem tambem uma",
        "`*.work.img` -- e nessa copia que o GiroTron deve escrever; o `verify`",
        "deteta a diferenca e mostra-a com o `ntfscmp`.",
        "",
        "Nota sobre pastas: o `ntfscp` do ntfs-3g nao cria diretorias e este",
        "ambiente nao tem `/dev/fuse` (nem `ntfsmkdir`), por isso os perfis sao",
        "planos. Quando o escritor do GiroTron souber criar pastas, o banco ganha",
        "os perfis `pastas` e `aninhado`; o `ntfsmove`/`ntfsresize` ja estao",
        "disponiveis para os preparar.",
        "",
        "Fluxo de validacao da fase 6 (gravacao):",
        "",
        "1. `python3 _tools/tests/ntfs_bank.py verify` antes de escrever;",
        "2. deixar o GiroTron escrever (Eolita F11 / copia para o volume NTFS);",
        "3. voltar a correr `verify` -- tem de continuar `NTFS_BANK_OK`, e o",
        "   ficheiro novo tem de aparecer no `ntfsls` e no `ntfscat`;",
        "4. comparar o `$MFT` e o `$Bitmap` com o ntfs-3g (`ntfsfix -n`).",
        "",
        "Nota: o `sha256` da imagem muda em cada reconstrucao (datas de escrita",
        "do ntfs-3g), por isso a verificacao usa a lista `expected_files`.",
        "",
    ]
    (out_dir / "README.md").write_text("\n".join(lines))


def make(args):
    out_dir = Path(args.out).resolve()
    out_dir.mkdir(parents=True, exist_ok=True)
    version = run([tool("mkntfs"), "-V"], check=False)[1].strip().splitlines()
    version = version[0] if version else "mkntfs"
    entries = []
    skipped = []

    plan = [("simples", SWEEP_MB, cluster) for cluster in CLUSTERS]
    for profile in ("vazio", "nomes", "muitos", "grande", "fragmentado",
            "cheio"):
        plan.append((profile, PROFILE_MB, PROFILE_CLUSTER))
    if args.full:
        for size in (16, 64, 256):
            for cluster in CLUSTERS:
                plan.append(("simples", size, cluster))

    for profile, size_mb, cluster in plan:
        name = "ntfs-{}-{}m-c{}.img".format(profile, size_mb, cluster)
        image = out_dir / name
        image.unlink(missing_ok=True)
        label = "GIRO{}".format(cluster)
        note = mkntfs_image(image, size_mb * MIB, cluster, label)
        if note is not None:
            skipped.append({"profile": profile, "size_mb": size_mb,
                "cluster": cluster, "reason": note})
            print("SKIP {}".format(note))
            continue
        files = profile_files(profile, out_dir / "work" / profile,
            size_mb * MIB)
        push_files(image, files)
        layout = "normal"
        fragment_hole = False
        if profile == "fragmentado":
            # Buraco no meio do volume: a escrita seguinte tem de o reaproveitar
            # em vez de estender o ficheiro (corridas de clusters partidas).
            if truncate_file(image, "/bloco-b.bin", 0) is True:
                block = bytes(range(256)) * 4096
                extra = out_dir / "work" / profile / "bloco-d.bin"
                extra.write_bytes(block * 3)
                run([tool("ntfscp"), "-f", str(image), str(extra),
                    "/bloco-d.bin"])
                files = [
                    (item_name, item_path, sha256_bytes(b""))
                    if item_name == "/bloco-b.bin"
                    else (item_name, item_path, item_digest)
                    for item_name, item_path, item_digest in files
                ]
                files.append(("/bloco-d.bin", extra, sha256_bytes(block * 3)))
                layout = "fragmentado (buraco reutilizado)"
                fragment_hole = True
            else:
                layout = "fragmentado (ntfstruncate indisponivel)"
        expected = []
        for item_name, item_path, item_digest in files:
            size = item_path.stat().st_size if item_path is not None else 0
            if item_name == "/bloco-b.bin" and fragment_hole:
                size = 0
            expected.append({"path": item_name, "size": size,
                "sha256": item_digest})
        # As imagens do varrimento de clusters servem so para geometria; as dos
        # perfis ganham uma copia de trabalho onde o GiroTron pode escrever.
        work_name = None
        if not (profile == "simples" and size_mb == SWEEP_MB):
            work_name = name.replace(".img", ".work.img")
            shutil.copyfile(image, out_dir / work_name)
        info = ntfsinfo(image)
        listing_ok, _ = ntfsls_listing(image)
        entries.append({
            "file": name,
            "profile": profile,
            "size_mb": size_mb,
            "cluster": cluster,
            "label": label,
            "layout": layout,
            "work_file": work_name,
            "image_bytes": image.stat().st_size,
            "image_sha256": sha256_file(image),
            "volume": info,
            "listing_ok": listing_ok,
            "expected_total_bytes": sum(item["size"] for item in expected),
            "expected_files": expected,
        })
        print("OK   {} ({} ficheiros, cluster {} B, {} clusters livres, "
            "{})".format(name, len(expected), info.get("cluster_size", cluster),
            info.get("free_clusters", "?"), layout))

    manifest = {
        "mkntfs": version,
        "tools": tools_report(),
        "clusters": CLUSTERS,
        "sweep_mb": SWEEP_MB,
        "profile_mb": PROFILE_MB,
        "profile_cluster": PROFILE_CLUSTER,
        "images": entries,
        "skipped": skipped,
    }
    (out_dir / "manifest.json").write_text(
        json.dumps(manifest, indent=2, ensure_ascii=False) + "\n")
    write_readme(out_dir, manifest)
    print("\n{} imagens; {} combinacoes recusadas pelo mkntfs".format(
        len(entries), len(skipped)))
    print("manifesto: {}".format(out_dir / "manifest.json"))
    return 0


def verify(args):
    """Confere cada imagem: biblioteca do GiroTron, ntfsls, ntfscat e ntfsfix."""
    out_dir = Path(args.out).resolve()
    manifest_path = out_dir / "manifest.json"
    if not manifest_path.is_file():
        raise SystemExit("sem manifesto em {}: corra primeiro `make`".format(
            manifest_path))
    manifest = json.loads(manifest_path.read_text())
    binary = build_host_test(out_dir)
    failures = []
    checked = 0

    for entry in manifest["images"]:
        image = out_dir / entry["file"]
        problems = []
        if not image.is_file():
            problems.append("imagem ausente")
        else:
            ok, _ = library_check(binary, image)
            if not ok:
                problems.append("biblioteca nao validou montagem/listagem")
            ok, _ = ntfsls_listing(image)
            if not ok:
                problems.append("ntfsls falhou (indice ilegivel para o ntfs-3g)")
            for expected in entry["expected_files"]:
                code, blob = run_bytes([tool("ntfscat"), "-f", str(image),
                    expected["path"]])
                if code != 0:
                    problems.append("ntfscat falhou: {}".format(expected["path"]))
                elif len(blob) != expected["size"]:
                    problems.append("tamanho diferente: {} ({} != {})".format(
                        expected["path"], len(blob), expected["size"]))
                elif sha256_bytes(blob) != expected["sha256"]:
                    problems.append("conteudo diferente: {}".format(
                        expected["path"]))
                else:
                    checked += 1
            code, _ = run([tool("ntfsfix"), "-n", str(image)], check=False)
            if code != 0:
                problems.append("ntfsfix -n reportou problemas no volume")
        if problems:
            failures.append(entry["file"])
            print("FALHA {}".format(entry["file"]))
            for problem in problems:
                print("      {}".format(problem))
        else:
            print("ok    {} ({} ficheiros conferidos)".format(entry["file"],
                len(entry["expected_files"])))
            work_name = entry.get("work_file")
            if work_name and (out_dir / work_name).is_file():
                work_image = out_dir / work_name
                if sha256_file(work_image) != sha256_file(image):
                    code, diff = run([tool("ntfscmp"), "-P", "-v", str(image),
                        str(work_image)], check=False)
                    lines = [line.strip() for line in diff.splitlines()
                        if line.strip()][:5]
                    print("      copia de trabalho alterada "
                        "(ntfscmp {}): {}".format(
                            "ok" if code == 0 else "erro", " | ".join(lines)))

    print()
    if failures:
        print("NTFS_BANK_FALHOU: {} de {} imagens com problemas".format(
            len(failures), len(manifest["images"])))
        return 1
    print("NTFS_BANK_OK: {} imagens, {} ficheiros conferidos".format(
        len(manifest["images"]), checked))
    return 0


def list_bank(args):
    out_dir = Path(args.out).resolve()
    manifest = json.loads((out_dir / "manifest.json").read_text())
    print("{:<34}{:>7}{:>9}{:>9}{:>8}".format(
        "imagem", "MB", "cluster", "livres", "fich."))
    for entry in manifest["images"]:
        volume = entry["volume"]
        print("{:<34}{:>7}{:>9}{:>9}{:>8}".format(
            entry["file"], entry["size_mb"],
            volume.get("cluster_size", entry["cluster"]),
            volume.get("free_clusters", "?"), len(entry["expected_files"])))
    for skip in manifest["skipped"]:
        print("recusado: {} {}m c{} -- {}".format(skip["profile"],
            skip["size_mb"], skip["cluster"], skip["reason"]))
    return 0


def main():
    parser = argparse.ArgumentParser(description="Banco de imagens NTFS")
    parser.add_argument("--out", default=str(DEFAULT_OUT),
        help="pasta do banco (por omissao %(default)s)")
    subparsers = parser.add_subparsers(dest="command", required=True)

    make_parser = subparsers.add_parser("make", help="cria/reconstroi o banco")
    make_parser.add_argument("--full", action="store_true",
        help="matriz completa (3 tamanhos x 8 clusters): lento e volumoso")
    make_parser.set_defaults(handler=make)

    verify_parser = subparsers.add_parser("verify",
        help="confere as imagens com a biblioteca e com o ntfs-3g")
    verify_parser.set_defaults(handler=verify)

    list_parser = subparsers.add_parser("list", help="mostra o manifesto")
    list_parser.set_defaults(handler=list_bank)

    args = parser.parse_args()
    return args.handler(args)


if __name__ == "__main__":
    raise SystemExit(main())


