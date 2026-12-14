#!/usr/bin/env python3
"""Generate generated/version.h for RetroMoto GP.

With --release 1, uses the manual string from VERSION (e.g. "BETA 0.1").
With --release 0 (default), generates "NIGHTLY BUILD NNNN" from git commit count.
Only rewrites the output header if its contents changed, avoiding unnecessary rebuilds.
"""

import argparse
import os
import subprocess
import sys


def get_git_commit_count() -> int:
    try:
        out = subprocess.check_output(
            ["git", "rev-list", "--count", "HEAD"],
            stderr=subprocess.DEVNULL,
            timeout=2,
            text=True,
        ).strip()
        return int(out)
    except Exception:
        return 0


def sanitize_c_string(s: str) -> str:
    return s.replace("\\", "\\\\").replace('"', '\\"')


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--version-file", default="VERSION")
    parser.add_argument("--out", default="generated/version.h")
    parser.add_argument("--release", type=int, default=0)
    args = parser.parse_args()

    if args.release:
        if not os.path.exists(args.version_file):
            print(f"error: {args.version_file} not found", file=sys.stderr)
            return 1
        with open(args.version_file, "r", encoding="utf-8") as f:
            version_str = f.read().strip()
        if not version_str:
            print(f"error: {args.version_file} is empty", file=sys.stderr)
            return 1
    else:
        count = get_git_commit_count()
        version_str = f"NIGHTLY BUILD {count:04d}"

    escaped = sanitize_c_string(version_str)
    content = (
        "#ifndef RM_GENERATED_VERSION_H\n"
        "#define RM_GENERATED_VERSION_H\n\n"
        f'#define RM_VERSION_STR "{escaped}"\n\n'
        "#endif\n"
    )

    os.makedirs(os.path.dirname(args.out) or ".", exist_ok=True)
    if os.path.exists(args.out):
        with open(args.out, "r", encoding="utf-8") as f:
            if f.read() == content:
                return 0

    with open(args.out, "w", encoding="utf-8") as f:
        f.write(content)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
