#!/usr/bin/env python3
"""Probe the local architecture overlay against a pinned, real Linux tree.

Uses a new scratch directory and a caller-provided archive; never downloads,
modifies installed kernel sources, or substitutes a host build for a K3 build.
Python 3.12+ is required for tarfile's safe extraction filter.
"""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tarfile

ROOT = Path(__file__).resolve().parents[2]


def run(command, log, timeout):
    with log.open("w") as output:
        try:
            result = subprocess.run(command, stdout=output, stderr=subprocess.STDOUT,
                                    timeout=timeout, check=False)
            return result.returncode
        except subprocess.TimeoutExpired:
            output.write("\nProbe time limit reached.\n")
            return 124
        except OSError as error:
            output.write(str(error) + "\n")
            return 127


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--archive", required=True, type=Path)
    parser.add_argument("--workdir", required=True, type=Path,
                        help="new scratch directory; must not exist")
    parser.add_argument("--configure-only", action="store_true")
    parser.add_argument("--cc", default="cc", help="target compiler executable")
    parser.add_argument("--timeout", default=180, type=int, help="seconds per make command")
    args = parser.parse_args()
    if sys.version_info < (3, 12):
        parser.error("Python 3.12+ is required for safe archive extraction")
    if args.timeout <= 0:
        parser.error("timeout must be positive")
    pin = json.loads((ROOT / "linux/upstream.json").read_text())
    try:
        with args.archive.open("rb") as stream:
            digest = hashlib.file_digest(stream, "sha256").hexdigest()
    except OSError as error:
        parser.error(str(error))
    if digest != pin["sha256"]:
        parser.error("archive SHA-256 differs from linux/upstream.json")
    workdir = args.workdir.resolve()
    try:
        workdir.mkdir(parents=True, exist_ok=False)
    except OSError as error:
        parser.error(str(error))
    source = workdir / ("linux-" + pin["version"])
    report = {"upstream": pin, "archive_sha256": digest, "stages": []}
    try:
        with tarfile.open(args.archive, "r:xz") as archive:
            archive.extractall(workdir, filter="data")
        if not (source / "init/main.c").is_file() or not (source / "kernel/fork.c").is_file():
            raise ValueError("archive does not contain a full kernel source tree")
        shutil.copytree(ROOT / "linux/arch/k3", source / "arch/k3")
        output = workdir / "out"
        output.mkdir()
        for stage in ["defconfig"] + ([] if args.configure_only else ["prepare"]):
            command = ["make", "-C", str(source), "O=" + str(output),
                       "ARCH=k3", "CC=" + args.cc, "-j4", stage]
            log = workdir / (stage + ".log")
            code = run(command, log, args.timeout)
            report["stages"].append({"stage": stage, "command": command,
                                     "exit_code": code, "log": str(log)})
            print(f"{stage}: exit {code}; {log}", flush=True)
            if code:
                break
    except (OSError, ValueError, tarfile.TarError) as error:
        report["error"] = str(error)
    finally:
        (workdir / "report.json").write_text(json.dumps(report, indent=2) + "\n")
    if "error" in report:
        print(report["error"], file=sys.stderr)
    return int("error" in report or not report["stages"] or report["stages"][-1]["exit_code"] != 0)


if __name__ == "__main__":
    sys.exit(main())
