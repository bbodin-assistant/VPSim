#!/usr/bin/env python3
"""Run VPSim while preserving its console output in a per-test log."""

import argparse
import subprocess
import sys
from pathlib import Path


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output-file", required=True)
    parser.add_argument("command", nargs=argparse.REMAINDER)
    args = parser.parse_args()

    command = args.command
    if command and command[0] == "--":
        command = command[1:]
    if not command:
        parser.error("a command is required after --")

    output_path = Path(args.output_file)
    output_path.parent.mkdir(parents=True, exist_ok=True)

    # Write directly to the log while VPSim runs. If CTest reaches its
    # timeout and terminates this wrapper, the output produced so far remains
    # available for diagnosis instead of being lost in subprocess.PIPE buffers.
    with output_path.open("w", encoding="utf-8") as output_file:
        result = subprocess.run(
            command,
            stdout=output_file,
            stderr=subprocess.STDOUT,
            text=True,
        )

    output = output_path.read_text(encoding="utf-8", errors="replace")
    if output:
        sys.stdout.write(output)
    return result.returncode


if __name__ == "__main__":
    sys.exit(main())
