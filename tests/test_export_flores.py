"""Synthetic fixture tests; no FLORES+ data or network."""
import importlib.util
import json
from pathlib import Path
import unittest
import tempfile
import subprocess
import os

spec = importlib.util.spec_from_file_location("export_flores", Path(__file__).resolve().parents[1] / "tools/export_flores.py")
mod = importlib.util.module_from_spec(spec)
spec.loader.exec_module(mod)

def fixture(lang, entries):
    iso, script = mod.LANGS[lang].split("_")
    return ("\n".join(json.dumps({"id": key, "text": value, "split": "devtest",
                                  "iso_639_3": iso, "iso_15924": script, "variant": ""})
                      for key, value in entries) + "\n").encode()

class ExportTests(unittest.TestCase):
    def test_alignment(self):
        a = mod.parse_rows(fixture("en", [(2, "B"), (1, "A")]), "en", 2)
        b = mod.parse_rows(fixture("ja", [(1, "甲"), (2, "乙")]), "ja", 2)
        ids, texts = mod.align(a, b)
        self.assertEqual(ids, [1, 2])
        self.assertEqual(texts, (b"A\nB\n", "甲\n乙\n".encode()))
    def test_invalid_rows(self):
        for data, lang in [(fixture("en", [(1, "a"), (1, "b")]), "en"),
                           (fixture("en", [(1, "a")]), "id"),
                           (fixture("en", [(1, "a\nb")]), "en"),
                           (fixture("en", [(1, " ")]), "en"),
                           (fixture("en", [(1, "a")]), "en"),
                           (b"\xff", "en")]:
            with self.subTest(data=data):
                with self.assertRaises(ValueError):
                    mod.parse_rows(data, lang, 2)
    def test_id_mismatch(self):
        with self.assertRaises(ValueError):
            mod.align({1: "a"}, {2: "b"})

    def test_unicode_line_separator(self):
        data = fixture("en", [(1, "a\u2028b")])
        # Ensure an actual Unicode separator, not an escaped JSON representation.
        data = data.replace(b"\\u2028", "\u2028".encode())
        self.assertEqual(mod.parse_rows(data, "en", 1), {1: "a\u2028b"})

    def test_pinned_checkout_export(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp) / "checkout"
            root.mkdir()
            def git(*args):
                return subprocess.check_output(["git", "-C", str(root), *args],
                                               stderr=subprocess.PIPE)
            git("init", "-q")
            git("config", "user.name", "Synthetic fixture")
            git("config", "user.email", "fixture@example.invalid")
            git("config", "commit.gpgsign", "false")
            (root / "devtest").mkdir()
            src = root / "devtest/eng_Latn.jsonl"
            dst = root / "devtest/ind_Latn.jsonl"
            src_bytes = fixture("en", [(i, f"Source {i}.") for i in range(mod.ROWS, 0, -1)])
            dst_bytes = fixture("id", [(i, f"Target {i}.") for i in range(1, mod.ROWS+1)])
            src.write_bytes(src_bytes)
            # Store a synthetic LFS pointer in Git; materialize bytes locally.
            dst.write_text(f"version https://git-lfs.github.com/spec/v1\noid sha256:{mod.digest(dst_bytes)}\nsize {len(dst_bytes)}\n", encoding="utf-8")
            git("add", "devtest")
            git("commit", "-qm", "Synthetic fixture")
            rev = git("rev-parse", "HEAD").decode().strip()
            # Ensure the exporter reads ordinary blobs from the pinned commit,
            # not an edited worktree. LFS must match the immutable pointer.
            src.write_bytes(b"uncommitted replacement")
            dst.write_bytes(dst_bytes)
            out = Path(tmp) / "aligned"
            self.assertEqual(mod.export(root, rev, "en", "id", out), mod.ROWS)
            self.assertEqual((out / "source.txt").read_text().splitlines()[0], "Source 1.")
            manifest = json.loads((out / "manifest.json").read_text())
            self.assertEqual(manifest["revision"], rev)
            self.assertEqual(manifest["inputs"]["devtest/eng_Latn.jsonl"], mod.digest(src_bytes))
            self.assertEqual(manifest["outputs"]["reference.txt"], mod.digest((out / "reference.txt").read_bytes()))
            self.assertEqual(os.stat(out / "source.txt").st_mode & 0o777, 0o600)
            with self.assertRaises(FileExistsError):
                mod.export(root, rev, "en", "id", out)
            dst.write_bytes(dst_bytes[:-1] + b" ")
            with self.assertRaises(ValueError):
                mod.export(root, rev, "en", "id", Path(tmp) / "corrupt")
            self.assertFalse((Path(tmp) / "corrupt").exists())

if __name__ == "__main__":
    unittest.main()
