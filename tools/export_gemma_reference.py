#!/usr/bin/env python3
"""Development-only official tokenizer fixture exporter; no weights or network."""
import argparse
import os
from pathlib import Path

REVISION = "10042cb0e6e7fdce748996a71dc3dc432a4e0c89"
CASES = (("en", "id", "Good morning."),
         ("id", "en", "Saya membeli tiga buku."),
         ("en", "de", "The train leaves at 08:30."),
         ("ja", "en", "明日は雨が降るでしょう。"))

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--accept-gemma-terms", action="store_true", required=True)
    parser.add_argument("--verified-processor-dir", type=Path, required=True,
                        help="Authorized local Google processor snapshot at the documented revision; verify provenance yourself.")
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    os.umask(0o077)
    os.environ.update(HF_HUB_OFFLINE="1", TRANSFORMERS_OFFLINE="1",
                      HF_HUB_DISABLE_TELEMETRY="1", DO_NOT_TRACK="1")
    try:
        # Installed development tools only. No trust_remote_code, no model load.
        from transformers import AutoProcessor
        processor = AutoProcessor.from_pretrained(str(args.verified_processor_dir.resolve()),
                                                  local_files_only=True, trust_remote_code=False)
        rows = [f"uft-gemma-reference-v1 {REVISION}"]
        for source, target, text in CASES:
            messages = [{"role": "user", "content": [{"type": "text",
                "source_lang_code": source, "target_lang_code": target, "text": text}]}]
            data = processor.apply_chat_template(messages, tokenize=True,
                       add_generation_prompt=True, return_dict=True, return_tensors="pt")
            ids = data["input_ids"]
            if ids.ndim != 2 or ids.shape[0] != 1 or not 0 < ids.shape[1] <= 2560:
                raise ValueError("Unexpected processor token shape")
            tokens = ids[0].tolist()
            if any(type(x) is not int or not 0 <= x < 2**31 for x in tokens):
                raise ValueError("Invalid token IDs")
            rows.append(f"{source} {target} " + " ".join(map(str, tokens)))
        # No overwrites. Revision header is a caller attestation, not a
        # cryptographic verification of the supplied processor directory.
        with args.output.open("x", encoding="ascii", newline="\n") as out:
            out.write("\n".join(rows) + "\n")
        print("Wrote four official-processor reference rows; verify snapshot provenance independently.")
    except Exception as exc:
        parser.exit(1, f"Reference export failed ({type(exc).__name__}); check authorized snapshot and installed development dependencies.\n")

if __name__ == "__main__":
    main()
