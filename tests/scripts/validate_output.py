#!/usr/bin/env python3
"""Validate simulation output against VPSIM_EXPECT assertions in C tests."""

import argparse
import fnmatch
import glob
import math
import re
import sys
from pathlib import Path, PurePosixPath


MARKER_RE = re.compile(r"/\*\s*\*?\s*VPSIM_EXPECT\s*:\s*(.*?)\*/", re.DOTALL)
ASSERTION_RE = re.compile(
    r'^(CONTAINS|ABSENT|OCCURS|IN_RANGE|EQUALS)\s+"((?:\\.|[^"])*)"(?:\s*=\s*(.+))?$'
)
NUMBER_RE = re.compile(r"^[+-]?(?:\d+(?:\.\d*)?|\.\d+)(?:[eE][+-]?\d+)?$")
HEADER_RE = re.compile(r"^(?:\[platform:([^\]]*)\]\s*)?\[file:([^\]]+)\]$")


class ValidationError(Exception):
    pass


def parse_number(raw, context):
    if not NUMBER_RE.fullmatch(raw.strip()):
        raise ValidationError(f"{context}: expected a numeric value, got {raw!r}")
    value = float(raw)
    if not math.isfinite(value):
        raise ValidationError(f"{context}: numeric value must be finite")
    return value


def load_expectations(source_path):
    source = Path(source_path).read_text(encoding="utf-8")
    blocks = MARKER_RE.findall(source)
    if len(blocks) != 1:
        raise ValidationError(
            f"{source_path}: expected exactly one VPSIM_EXPECT block, found {len(blocks)}"
        )

    file_checks = []
    current = None
    for line_number, raw_line in enumerate(blocks[0].splitlines(), start=1):
        line = raw_line.strip()
        if line.startswith("*"):
            line = line[1:].strip()
        if not line:
            continue
        if line.startswith("[") and line.endswith("]"):
            header = HEADER_RE.fullmatch(line)
            if header:
                platform_pattern, file_pattern = header.groups()
                platform_pattern = platform_pattern.strip() if platform_pattern is not None else None
                pattern = file_pattern.strip()
                if platform_pattern == "":
                    raise ValidationError(f"line {line_number}: platform pattern is empty")
            else:
                # Backward compatibility: [*_stats.log] means [file:*_stats.log].
                if line.startswith("[file:") or line.startswith("[platform:"):
                    raise ValidationError(f"line {line_number}: invalid expectation section header: {line}")
                platform_pattern = None
                pattern = line[1:-1].strip()
            if not pattern:
                raise ValidationError(f"line {line_number}: output file pattern is empty")
            current = {"platform": platform_pattern, "path": pattern, "checks": []}
            file_checks.append(current)
            continue
        if current is None:
            raise ValidationError(f"line {line_number}: assertion must follow a [file-pattern]")

        match = ASSERTION_RE.fullmatch(line)
        if not match:
            raise ValidationError(f"line {line_number}: invalid assertion: {line}")
        command, expression, argument = match.groups()
        # VPSIM_EXPECT expressions are written in comment text, not C string
        # literals. Collapse doubled backslashes so regex escapes such as
        # \\s and \\( reach re.compile() as intended.
        expression = expression.replace("\\\\", "\\")
        if command in ("CONTAINS", "ABSENT"):
            if argument is not None:
                raise ValidationError(f"line {line_number}: {command} does not take a value")
            current["checks"].append((command, expression, None))
        elif command == "OCCURS":
            if argument is None or not re.fullmatch(r"\d+", argument.strip()):
                raise ValidationError(f"line {line_number}: OCCURS requires a non-negative integer")
            current["checks"].append((command, expression, int(argument)))
        elif command == "IN_RANGE":
            if argument is None or ".." not in argument:
                raise ValidationError(f"line {line_number}: IN_RANGE requires min..max")
            lower_raw, upper_raw = argument.split("..", 1)
            lower = parse_number(lower_raw, f"line {line_number} IN_RANGE lower bound")
            upper = parse_number(upper_raw, f"line {line_number} IN_RANGE upper bound")
            if lower > upper:
                raise ValidationError(f"line {line_number}: IN_RANGE minimum exceeds maximum")
            current["checks"].append((command, expression, (lower, upper)))
        else:
            if argument is None:
                raise ValidationError(f"line {line_number}: EQUALS requires a numeric value")
            current["checks"].append(
                (command, expression, parse_number(argument, f"line {line_number} EQUALS"))
            )

    if not file_checks:
        raise ValidationError("VPSIM_EXPECT must declare at least one output file")
    if not any(group["checks"] for group in file_checks):
        raise ValidationError("VPSIM_EXPECT must declare at least one assertion")
    return file_checks


def safe_pattern(root, pattern):
    if not isinstance(pattern, str) or not pattern:
        raise ValidationError("file path pattern must be a non-empty string")
    relative = PurePosixPath(pattern)
    if relative.is_absolute() or ".." in relative.parts:
        raise ValidationError(f"file path must stay inside the output directory: {pattern}")
    matches = sorted(glob.glob(str(root / pattern)))
    files = []
    root_resolved = root.resolve()
    for match in matches:
        path = Path(match)
        if path.is_file():
            resolved = path.resolve()
            if not resolved.is_relative_to(root_resolved):
                raise ValidationError(f"matched file escapes output directory: {path}")
            files.append(path)
    if not files:
        raise ValidationError(f"expected output file not found: {pattern}")
    return files


def extract_one_number(content, pattern, context):
    try:
        expression = re.compile(pattern)
    except re.error as exc:
        raise ValidationError(f"{context}: invalid regular expression: {exc}") from exc
    if expression.groups != 1:
        raise ValidationError(f"{context}: regular expression must contain exactly one capture group")
    matches = list(expression.finditer(content))
    if len(matches) != 1:
        raise ValidationError(
            f"{context}: pattern matched {len(matches)} times; expected exactly one value"
        )
    raw_value = matches[0].group(1)
    return parse_number(raw_value, context)


def validate_file(root, path, checks):
    content = path.read_text(encoding="utf-8", errors="replace")
    print(f"FILE {path.relative_to(root)}")
    for command, expression, expected in checks:
        if command == "CONTAINS":
            if expression not in content:
                raise ValidationError(f"{path}: required text not found: {expression!r}")
            print(f"  PASS CONTAINS {expression!r}")
        elif command == "ABSENT":
            if expression in content:
                raise ValidationError(f"{path}: forbidden text found: {expression!r}")
            print(f"  PASS ABSENT {expression!r}")
        elif command == "OCCURS":
            actual = content.count(expression)
            if actual != expected:
                raise ValidationError(
                    f"{path}: {expression!r} occurs {actual} times; expected {expected}"
                )
            print(f"  PASS OCCURS {expression!r} = {actual}")
        elif command == "IN_RANGE":
            actual = extract_one_number(content, expression, f"{path}: IN_RANGE")
            lower, upper = expected
            if not lower <= actual <= upper:
                raise ValidationError(
                    f"{path}: extracted value {actual} is outside inclusive range [{lower}, {upper}]"
                )
            print(f"  PASS IN_RANGE {actual} in {lower}..{upper}")
        elif command == "EQUALS":
            actual = extract_one_number(content, expression, f"{path}: EQUALS")
            if actual != expected:
                raise ValidationError(f"{path}: extracted value {actual} does not equal {expected}")
            print(f"  PASS EQUALS {actual}")


def validate(source_path, output_dir, expected_stats_file=None, expected_run_file=None, platform="*"):
    root = Path(output_dir).resolve()
    if not root.is_dir():
        raise ValidationError(f"output directory does not exist: {root}")
    if expected_stats_file:
        expected_path = Path(expected_stats_file)
        if expected_path.name != expected_stats_file or expected_path.is_absolute():
            raise ValidationError("expected stats filename must be a basename")
        stats_path = (root / expected_path).resolve()
        if not stats_path.is_file():
            raise ValidationError(f"expected stats file not found: {stats_path}")
        print(f"EXPECTED_STATS_FILE {expected_path}")
    if expected_run_file:
        expected_path = Path(expected_run_file)
        if expected_path.name != expected_run_file or expected_path.is_absolute():
            raise ValidationError("expected run filename must be a basename")
        run_path = (root / expected_path).resolve()
        if not run_path.is_file():
            raise ValidationError(f"expected run file not found: {run_path}")
        print(f"EXPECTED_RUN_FILE {expected_path}")
    groups = load_expectations(source_path)
    matching_groups = [
        group for group in groups
        if group["platform"] is None
        or fnmatch.fnmatchcase(platform.casefold(), group["platform"].casefold())
    ]
    if not matching_groups:
        print(f"NO PLATFORM-SPECIFIC EXPECTATIONS for {platform}")
    for group in matching_groups:
        for path in safe_pattern(root, group["path"]):
            validate_file(root, path, group["checks"])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", required=True, help="C source containing VPSIM_EXPECT")
    parser.add_argument("--output-dir", required=True, help="simulation output directory")
    parser.add_argument("--platform", default="*", help="platform name used to select VPSIM_EXPECT sections")
    parser.add_argument("--expected-stats-file", help="exact expected stats filename within output directory")
    parser.add_argument("--expected-run-file", help="exact expected run filename within output directory")
    args = parser.parse_args()
    try:
        validate(args.source, args.output_dir, args.expected_stats_file, args.expected_run_file, args.platform)
    except (OSError, ValidationError) as exc:
        print(f"OUTPUT VALIDATION FAILED: {exc}", file=sys.stderr)
        return 1
    print("OUTPUT VALIDATION PASSED")
    return 0


if __name__ == "__main__":
    sys.exit(main())
