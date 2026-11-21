#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Instalador PESSOAL e opcional de quatro ícones do Folder11 (stdlib apenas).

Baixa SOMENTE do commit pinado de icon11-community/Folder11, por URL raw, confere o
SHA-256 pinado de cada arquivo e grava em
  <XDG_CONFIG_HOME ou $HOME/.config>/win11-explorer-qt/folder11-personal/
com O_NOFOLLOW, permissões 0600 (diretórios 0700) e recusa de links simbólicos.
Os SVGs NÃO fazem parte deste repositório nem dos pacotes.
"""
import argparse
import errno
import hashlib
import os
import stat
import sys
import urllib.error
import urllib.request

COMMIT = "0eda4269bea53c3a4f16f47827146a254cf2c967"
RAW = "https://raw.githubusercontent.com/icon11-community/Folder11/" + COMMIT + "/"
MAX_BYTES = 128 * 1024  # mesmo limite do carregador do app

# (caminho upstream, nome local, sha256 do conteúdo). Papel = nome local sem .svg.
FILES = (
    ("svg/downloads.svg", "downloads.svg", "b8ef83f934e856d3cc6be92713f4e2c793a393c218e1f491df4f54add388a80d"),
    ("svg/music.svg", "music.svg", "90a27137a1f682f6f9eae572323be1abd4a9d734866fbf241eea98fa351d622b"),
    ("svg/pictures.svg", "pictures.svg", "6cad43e7b7ad8d0c712e8be4f14cecc5e3fb1351675d78df506b7a1a43d787c8"),
    ("svg/movie-1.svg", "videos.svg", "353002a43776b4f7eda1745b02e6aa3c47df4cad7e7b6c8e53a148f4e5f20a4a"),
)

WARNING = """AVISO — USO PESSOAL: o README do Folder11 permite uso pessoal e NÃO permite redistribuição.
Estes arquivos ficam só na sua pasta de configuração; não os copie para repositórios,
pacotes ou instaladores. Alguns ícones do pacote upstream podem conter marcas: este
script instala apenas 4 arquivos conferidos por hash (downloads, music, pictures, videos)."""


class Refuse(Exception):
    pass


class _NoRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, *args, **kwargs):
        return None


def base_url():
    # Só para testes locais: servidor em 127.0.0.1. O hash pinado continua obrigatório.
    override = os.environ.get("FOLDER11_TEST_BASE_URL")
    if override:
        if not override.startswith("http://127.0.0.1:"):
            raise Refuse("FOLDER11_TEST_BASE_URL só aceita http://127.0.0.1:<porta>/")
        return override if override.endswith("/") else override + "/"
    return RAW


def config_home():
    xdg = os.environ.get("XDG_CONFIG_HOME", "")
    if xdg:
        if not os.path.isabs(xdg):
            raise Refuse("XDG_CONFIG_HOME precisa ser caminho absoluto")
        return xdg
    home = os.environ.get("HOME", "")
    if not os.path.isabs(home):
        raise Refuse("HOME inválido")
    return os.path.join(home, ".config")


def fetch(url):
    opener = urllib.request.build_opener(_NoRedirect)
    request = urllib.request.Request(url, headers={"User-Agent": "win11-explorer-qt-folder11-personal"})
    with opener.open(request, timeout=30) as response:
        if response.status != 200:
            raise Refuse(f"HTTP {response.status} em {url}")
        data = response.read(MAX_BYTES + 1)
    if len(data) > MAX_BYTES:
        raise Refuse(f"{url}: maior que {MAX_BYTES} bytes")
    return data


def open_dir(parent_fd, name, create):
    flags = os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW | os.O_CLOEXEC
    try:
        return os.open(name, flags, dir_fd=parent_fd)
    except FileNotFoundError:
        if not create:
            raise
        os.mkdir(name, 0o700, dir_fd=parent_fd)
        return os.open(name, flags, dir_fd=parent_fd)
    except OSError as error:
        if error.errno in (errno.ELOOP, errno.ENOTDIR):
            raise Refuse(f"{name}: link simbólico ou não é diretório; recusado") from error
        raise


def open_pack(create):
    config = config_home()
    flags = os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW | os.O_CLOEXEC
    if create:
        os.makedirs(config, mode=0o700, exist_ok=True)
    try:
        root = os.open(config, flags)
    except OSError as error:
        if error.errno in (errno.ELOOP, errno.ENOTDIR):
            raise Refuse(f"{config} é link simbólico; recusado") from error
        raise
    fds = [root]
    try:
        for name in ("win11-explorer-qt", "folder11-personal"):
            fds.append(open_dir(fds[-1], name, create))
        return fds[-1], fds[:-1]
    except BaseException:
        for fd in fds:
            os.close(fd)
        raise


def refuse_symlink(pack, name):
    try:
        st = os.stat(name, dir_fd=pack, follow_symlinks=False)
    except FileNotFoundError:
        return False
    if stat.S_ISLNK(st.st_mode) or not stat.S_ISREG(st.st_mode):
        raise Refuse(f"{name}: existe e não é arquivo regular (link?); recusado")
    return True


def write_file(pack, name, data):
    refuse_symlink(pack, name)
    tmp = f".{name}.tmp.{os.getpid()}"
    fd = os.open(tmp, os.O_WRONLY | os.O_CREAT | os.O_EXCL | os.O_NOFOLLOW | os.O_CLOEXEC, 0o600, dir_fd=pack)
    try:
        with os.fdopen(fd, "wb") as handle:
            os.fchmod(handle.fileno(), 0o600)
            handle.write(data)
            handle.flush()
            os.fsync(handle.fileno())
        os.rename(tmp, name, src_dir_fd=pack, dst_dir_fd=pack)
    except BaseException:
        try:
            os.unlink(tmp, dir_fd=pack)
        except OSError:
            pass
        raise


def install(dry_run):
    print(WARNING)
    base = base_url()
    if dry_run:
        print("[dry-run] nada será baixado nem escrito. Plano:")
        for upstream, local, digest in FILES:
            print(f"  {base}{upstream}\n    -> {config_home()}/win11-explorer-qt/folder11-personal/{local}  sha256={digest}")
        return 0
    blobs = []
    for upstream, local, digest in FILES:
        data = fetch(base + upstream)
        actual = hashlib.sha256(data).hexdigest()
        if actual != digest:
            raise Refuse(f"{upstream}: sha256 {actual} difere do pinado {digest}; nada foi gravado")
        blobs.append((local, data))
    pack, parents = open_pack(create=True)
    try:
        for local, data in blobs:
            write_file(pack, local, data)
            print(f"gravado {local} ({len(data)} bytes, 0600)")
    finally:
        for fd in [pack, *parents]:
            os.close(fd)
    print("Pronto. Reinicie o app. Papéis: downloads, music, pictures, videos (folder/documents/desktop ficam no Fluent).")
    return 0


def remove(dry_run):
    print(WARNING)
    try:
        pack, parents = open_pack(create=False)
    except FileNotFoundError:
        print("nada a remover")
        return 0
    try:
        for _, local, _ in FILES:
            if not refuse_symlink(pack, local):
                continue
            print(("[dry-run] removeria " if dry_run else "removido ") + local)
            if not dry_run:
                os.unlink(local, dir_fd=pack)
        if not dry_run:
            try:
                os.rmdir("folder11-personal", dir_fd=parents[-1])  # só se vazio
            except OSError:
                pass
    finally:
        for fd in [pack, *parents]:
            os.close(fd)
    return 0


def main(argv=None):
    parser = argparse.ArgumentParser(description=(__doc__ or "").splitlines()[0])
    parser.add_argument("--dry-run", action="store_true", help="mostra o plano; não baixa nem escreve")
    parser.add_argument("--remove", action="store_true", help="remove somente os 4 arquivos instalados por este script")
    args = parser.parse_args(argv)
    try:
        return remove(args.dry_run) if args.remove else install(args.dry_run)
    except Refuse as error:
        print(f"RECUSADO: {error}", file=sys.stderr)
        return 2
    except (urllib.error.URLError, OSError) as error:
        print(f"ERRO: {error}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
