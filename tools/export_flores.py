#!/usr/bin/env python3
"""Development-only, offline FLORES+ v5 JSONL export from an authorized checkout."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import stat
import subprocess

DATASET = "https://huggingface.co/datasets/openlanguagedata/flores_plus"
LANGS = {"en": "eng_Latn", "id": "ind_Latn", "ja": "jpn_Jpan",
         "de": "deu_Latn", "nb": "nob_Latn", "nn": "nno_Latn",
         "zh-Hans": "cmn_Hans", "ko": "kor_Hang", "ar": "arb_Arab",
         "fr": "fra_Latn", "es": "spa_Latn"}
MAX_BYTES = 8 * 1024 * 1024
ROWS = 1012

def digest(data):
    return hashlib.sha256(data).hexdigest()

def git(root, *args):
    # Prevent promisor-object lazy fetching, including in partial clones.
    env = dict(os.environ, GIT_NO_LAZY_FETCH="1", GIT_TERMINAL_PROMPT="0",
               GIT_ALLOW_PROTOCOL="")
    return subprocess.check_output(["git", "-C", str(root), *args],
                                   env=env, stderr=subprocess.PIPE, timeout=20)

def pinned_blob(root, revision, relative):
    spec = f"{revision}:{relative}"
    size = int(git(root, "cat-file", "-s", spec))
    if not 0 < size <= MAX_BYTES:
        raise ValueError(f"Invalid Git blob size for {relative}")
    blob = git(root, "cat-file", "blob", spec)
    if len(blob) != size:
        raise ValueError("Git blob size mismatch")
    # If stored in Git LFS, verify the locally materialized file against
    # its immutable pointer. No network access or automatic LFS fetch.
    if blob.startswith(b"version https://git-lfs.github.com/spec/v1\n"):
        pointer = re.fullmatch(rb"version https://git-lfs.github.com/spec/v1\noid sha256:([0-9a-f]{64})\nsize ([0-9]+)\n", blob)
        if not pointer:
            raise ValueError("Unsupported LFS pointer")
        expected = int(pointer[2])
        if not 0 < expected <= MAX_BYTES:
            raise ValueError("Invalid LFS payload size")
        path = root / relative
        if not path.resolve().is_relative_to(root.resolve()):
            raise ValueError("LFS payload outside checkout")
        fd = os.open(path, os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK)
        with os.fdopen(fd, "rb") as stream:
            info = os.fstat(stream.fileno())
            if not stat.S_ISREG(info.st_mode) or info.st_size != expected:
                raise ValueError("Missing or invalid local LFS payload")
            data = stream.read(expected + 1)
        if len(data) != expected or digest(data).encode() != pointer[1]:
            raise ValueError("LFS payload integrity mismatch")
        return data
    return blob

def parse_rows(data, language, expected=ROWS):
    if not 0 < len(data) <= MAX_BYTES:
        raise ValueError("Invalid dataset length")
    iso, script = LANGS[language].split("_")
    rows = {}
    # JSONL uses LF record boundaries, not every Unicode line separator.
    text = data.decode("utf-8", errors="strict")
    if text.endswith("\n"):
        text = text[:-1]
    for line in text.split("\n"):
        row = json.loads(line)
        if not isinstance(row, dict):
            raise ValueError("Invalid dataset row")
        key = row.get("id")
        if type(key) not in (str, int) or not re.fullmatch(r"[0-9]{1,9}", str(key)):
            raise ValueError("Invalid sentence ID")
        key = int(key)
        if key in rows or len(rows) >= expected:
            raise ValueError("Duplicate or excess sentence ID")
        if (row.get("split") != "devtest" or row.get("iso_639_3") != iso
                or row.get("iso_15924") != script or row.get("variant") != ""):
            raise ValueError("Incorrect split, language, script or variant")
        value = row.get("text")
        if not isinstance(value, str) or not value.strip() or any(c in value for c in "\r\n\0"):
            raise ValueError("Invalid sentence text")
        if len(value.encode("utf-8")) > 128 * 1024:
            raise ValueError("Sentence exceeds benchmark bound")
        rows[key] = value
    if len(rows) != expected:
        raise ValueError(f"Expected {expected} rows, got {len(rows)}")
    return rows

def align(source, target):
    if source.keys() != target.keys():
        raise ValueError("Source and target sentence IDs differ")
    ids = sorted(source)
    return ids, ("".join(source[i] + "\n" for i in ids).encode("utf-8"),
                 "".join(target[i] + "\n" for i in ids).encode("utf-8"))

def export(root, revision, source, target, dest):
    if source == target or not re.fullmatch(r"[0-9a-f]{40}", revision):
        raise ValueError("Select distinct languages and a full pinned Git commit")
    if git(root, "rev-parse", "--verify", revision + "^{commit}").decode().strip() != revision:
        raise ValueError("Dataset commit does not match")
    files = [f"devtest/{LANGS[code]}.jsonl" for code in (source, target)]
    raw = [pinned_blob(root, revision, name) for name in files]
    ids, texts = align(parse_rows(raw[0], source), parse_rows(raw[1], target))
    if any(len(x) > MAX_BYTES for x in texts):
        raise ValueError("Aligned text exceeds benchmark bound")
    manifest = {"dataset": DATASET, "license": "CC-BY-SA-4.0",
                "attribution": "Open Language Data Initiative (OLDI); FLORES+",
                "revision": revision, "split": "devtest", "source": source,
                "target": target, "rows": len(ids), "ids": ids,
                "inputs": dict(zip(files, map(digest, raw))),
                "outputs": dict(zip(("source.txt", "reference.txt"), map(digest, texts))),
                "provenance_note": "Commit verified in supplied local checkout; verify its upstream origin independently."}
    # Do not overwrite existing output, and never place dataset text in CI
    # artifacts by default. The caller chooses a private external directory.
    dest.mkdir(mode=0o700, parents=False, exist_ok=False)
    try:
        for name, data in (("source.txt", texts[0]), ("reference.txt", texts[1]),
                           ("manifest.json", (json.dumps(manifest, indent=2) + "\n").encode())):
            fd = os.open(dest / name, os.O_WRONLY | os.O_CREAT | os.O_EXCL | os.O_NOFOLLOW, 0o600)
            with os.fdopen(fd, "wb") as out:
                out.write(data)
    except BaseException:
        for name in ("source.txt", "reference.txt", "manifest.json"):
            (dest / name).unlink(missing_ok=True)
        dest.rmdir()
        raise
    return len(ids)

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--accept-dataset-terms", action="store_true", required=True)
    parser.add_argument("--checkout", type=Path, required=True)
    parser.add_argument("--revision", required=True)
    parser.add_argument("--source", choices=LANGS, required=True)
    parser.add_argument("--target", choices=LANGS, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    os.umask(0o077)
    try:
        rows = export(args.checkout.resolve(), args.revision, args.source, args.target, args.output)
        print(f"Exported {rows} aligned rows. Keep reference data private; see publisher terms.")
    except (OSError, ValueError, subprocess.SubprocessError) as exc:
        # Never echo source sentences or potentially sensitive URLs.
        parser.exit(1, f"FLORES+ export failed ({type(exc).__name__}); check pinned revision, dataset format and output path.\n")

if __name__ == "__main__":
    main()
