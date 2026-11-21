# SPDX-License-Identifier: GPL-2.0-or-later
"""Testes do instalador pessoal Folder11. Só conteúdo SINTÉTICO próprio; nenhuma rede externa."""
import contextlib
import hashlib
import http.server
import importlib.util
import io
import os
import re
import stat
import tempfile
import threading
import unittest
from pathlib import Path

SCRIPT = Path(__file__).resolve().parents[2] / "scripts" / "folder11-install-personal.py"
SYN = {
    "svg/downloads.svg": b'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 8 8"><rect width="8" height="8"/></svg>',
    "svg/music.svg": b'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 8 8"><circle cx="4" cy="4" r="3"/></svg>',
}


def load():
    spec = importlib.util.spec_from_file_location("f11inst", SCRIPT)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


class Handler(http.server.BaseHTTPRequestHandler):
    routes = {}
    hits = []

    def do_GET(self):
        Handler.hits.append(self.path)
        if self.path.startswith("/redir/"):
            self.send_response(302)
            self.send_header("Location", "http://127.0.0.1:1/x")
            self.end_headers()
            return
        body = Handler.routes.get(self.path.lstrip("/"))
        if body is None:
            self.send_error(404)
            return
        self.send_response(200)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, *args):
        pass


class InstallerTest(unittest.TestCase):
    def setUp(self):
        self.mod = load()
        self.mod.FILES = tuple((u, u.split("/")[1].replace("downloads", "downloads"), hashlib.sha256(b).hexdigest())
                               for u, b in SYN.items())
        Handler.routes = dict(SYN)
        Handler.hits = []
        self.server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Handler)
        threading.Thread(target=self.server.serve_forever, daemon=True).start()
        self.tmp = tempfile.mkdtemp(prefix="f11i", dir=os.environ.get("TMPDIR"))
        self.cfg = Path(self.tmp) / "cfg"
        os.environ["XDG_CONFIG_HOME"] = str(self.cfg)
        os.environ["HOME"] = self.tmp
        os.environ["FOLDER11_TEST_BASE_URL"] = f"http://127.0.0.1:{self.server.server_address[1]}/"
        self.pack = self.cfg / "win11-explorer-qt" / "folder11-personal"

    def tearDown(self):
        self.server.shutdown()
        self.server.server_close()
        os.environ.pop("FOLDER11_TEST_BASE_URL", None)

    def run_main(self, *args):
        out, err = io.StringIO(), io.StringIO()
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
            code = self.mod.main(list(args))
        return code, out.getvalue(), err.getvalue()

    def test_pins_are_well_formed(self):
        real = load()
        self.assertEqual(real.COMMIT, "0eda4269bea53c3a4f16f47827146a254cf2c967")
        self.assertTrue(real.RAW.startswith("https://raw.githubusercontent.com/icon11-community/Folder11/" + real.COMMIT + "/"))
        self.assertEqual([f[1] for f in real.FILES], ["downloads.svg", "music.svg", "pictures.svg", "videos.svg"])
        for _, _, digest in real.FILES:
            self.assertRegex(digest, r"^[0-9a-f]{64}$")

    def test_install_writes_0600_in_0700_dirs_and_warns(self):
        code, out, _ = self.run_main()
        self.assertEqual(code, 0)
        self.assertIn("USO PESSOAL", out)
        self.assertIn("NÃO permite redistribuição", out)
        for _, local, digest in self.mod.FILES:
            path = self.pack / local
            self.assertEqual(stat.S_IMODE(path.stat().st_mode), 0o600)
            self.assertEqual(hashlib.sha256(path.read_bytes()).hexdigest(), digest)
        for d in (self.cfg / "win11-explorer-qt", self.pack):
            self.assertEqual(stat.S_IMODE(d.stat().st_mode), 0o700)
        self.assertEqual([p for p in self.pack.iterdir() if p.name.startswith(".")], [])

    def test_hash_mismatch_writes_nothing(self):
        Handler.routes["svg/music.svg"] = b"<svg/>tampered"
        code, _, err = self.run_main()
        self.assertEqual(code, 2)
        self.assertIn("difere do pinado", err)
        self.assertFalse(self.cfg.exists())

    def test_oversize_refused(self):
        Handler.routes["svg/music.svg"] = b"x" * (128 * 1024 + 1)
        code, _, err = self.run_main()
        self.assertEqual(code, 2)
        self.assertFalse(self.cfg.exists())

    def test_redirect_is_not_followed(self):
        os.environ["FOLDER11_TEST_BASE_URL"] = f"http://127.0.0.1:{self.server.server_address[1]}/redir/"
        code, _, _ = self.run_main()
        self.assertNotEqual(code, 0)
        self.assertFalse(self.cfg.exists())
        self.assertTrue(all(h.startswith("/redir/") for h in Handler.hits))

    def test_only_loopback_override(self):
        os.environ["FOLDER11_TEST_BASE_URL"] = "http://example.com/"
        code, _, err = self.run_main()
        self.assertEqual(code, 2)
        self.assertEqual(Handler.hits, [])

    def test_dry_run_does_nothing(self):
        code, out, _ = self.run_main("--dry-run")
        self.assertEqual(code, 0)
        self.assertIn("[dry-run]", out)
        self.assertEqual(Handler.hits, [])
        self.assertFalse(self.cfg.exists())

    def test_symlinked_pack_dir_refused(self):
        target = Path(self.tmp) / "elsewhere"
        target.mkdir()
        (self.cfg / "win11-explorer-qt").mkdir(parents=True)
        os.symlink(target, self.pack)
        code, _, err = self.run_main()
        self.assertEqual(code, 2)
        self.assertEqual(list(target.iterdir()), [])

    def test_symlinked_config_dir_refused(self):
        target = Path(self.tmp) / "elsewhere"
        target.mkdir()
        os.symlink(target, self.cfg)
        code, _, _ = self.run_main()
        self.assertEqual(code, 2)
        self.assertEqual(list(target.iterdir()), [])

    def test_symlinked_file_refused_and_target_untouched(self):
        self.pack.mkdir(parents=True)
        victim = Path(self.tmp) / "victim"
        victim.write_text("keep")
        os.symlink(victim, self.pack / self.mod.FILES[0][1])
        code, _, err = self.run_main()
        self.assertEqual(code, 2)
        self.assertEqual(victim.read_text(), "keep")

    def test_remove_only_pinned_names_and_refuses_symlink(self):
        self.assertEqual(self.run_main()[0], 0)
        (self.pack / "mine.svg").write_text("user file")
        code, out, _ = self.run_main("--remove")
        self.assertEqual(code, 0)
        self.assertEqual(sorted(p.name for p in self.pack.iterdir()), ["mine.svg"])
        (self.pack / "mine.svg").unlink()
        self.assertEqual(self.run_main()[0], 0)
        self.assertEqual(self.run_main("--remove")[0], 0)
        self.assertFalse(self.pack.exists())  # diretório vazio é removido
        # remove com symlink no lugar
        self.pack.mkdir(parents=True)
        victim = Path(self.tmp) / "victim"
        victim.write_text("keep")
        os.symlink(victim, self.pack / self.mod.FILES[0][1])
        self.assertEqual(self.run_main("--remove")[0], 2)
        self.assertEqual(victim.read_text(), "keep")

    def test_remove_dry_run_keeps_files(self):
        self.assertEqual(self.run_main()[0], 0)
        self.assertEqual(self.run_main("--remove", "--dry-run")[0], 0)
        self.assertEqual(len(list(self.pack.iterdir())), 2)

    def test_script_never_touches_real_home_paths(self):
        src = SCRIPT.read_text()
        self.assertNotIn("/.local", src)
        self.assertNotIn("subprocess", src)


if __name__ == "__main__":
    unittest.main()
