#!/usr/bin/env python3
"""Export an experimental arch/k3 overlay for review; not a bootable Linux port."""
import argparse
import hashlib
import json
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[2]
ARCH = ROOT / "linux/arch/k3"


def blob_id(data):
    return hashlib.sha1(b"blob " + str(len(data)).encode() + b"\0" + data).hexdigest()


def added_file(path, data, executable):
    text = data.decode("utf-8")
    # Unified diffs count LF records, not Unicode line-separator characters.
    records = text.split("\n")
    lines = [line + "\n" for line in records[:-1]]
    if records[-1]:
        lines.append(records[-1])
    mode = "100755" if executable else "100644"
    result = [f"diff --git a/{path} b/{path}\n", f"new file mode {mode}\n",
              f"index {'0' * 40}..{blob_id(data)}\n"]
    if lines:
        result += ["--- /dev/null\n", f"+++ b/{path}\n", f"@@ -0,0 +1,{len(lines)} @@\n"]
        for line in lines:
            result.append("+" + line)
            if not line.endswith("\n"):
                result.append("\n\\ No newline at end of file\n")
    return "".join(result)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("-o", "--output", type=Path, default=ROOT / "build/k3-architecture.patch")
    args = parser.parse_args()
    pin = json.loads((ROOT / "linux/upstream.json").read_text())
    output = args.output.resolve()
    if output.is_relative_to(ARCH):
        parser.error("output must be outside the exported architecture tree")
    chunks = [f"Subject: [RFC WIP] arch/k3 experimental architecture overlay\n\n"
              f"Review baseline: Linux {pin['version']}.\n"
              "This overlay is incomplete. No upstream kernel build or boot is demonstrated.\n"
              "Host simulations remain in the tree. A native compiler and Linux ABI are missing.\n"
              "No contributor sign-off is asserted by this export tool.\n\n"]
    count = 0
    try:
        for source in sorted(ARCH.rglob("*")):
            if "__pycache__" in source.parts or source.suffix in {".pyc", ".o", ".cmd"}:
                continue
            if source.is_symlink():
                raise ValueError(f"symlink in architecture source: {source}")
            if not source.is_file():
                continue
            path = source.relative_to(ROOT / "linux").as_posix()
            chunks.append(added_file(path, source.read_bytes(), bool(source.stat().st_mode & 0o111)))
            count += 1
        output.parent.mkdir(parents=True, exist_ok=True)
        output.write_text("".join(chunks), encoding="utf-8")
    except (OSError, ValueError) as error:
        print(error, file=sys.stderr)
        return 1
    print(f"Exported experimental overlay: {output} ({count} files; not a bootable port)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
