#!/usr/bin/env python3
"""Validate simulation output against VPSIM_EXPECT JSON comments in C tests."""

import argparse
import glob
import json
import math
import re
import sys
from pathlib import Path, PurePosixPath


MARKER_RE = re.compile(r"/\*\s*\*?\s*VPSIM_EXPECT\s*(.*?)\*/", re.DOTALL)


class ValidationError(Exception):
    pass


def load_expectations(source_path):
    source = Path(source_path).read_text(encoding="utf-8")
    blocks = MARKER_RE.findall(source)
    if len(blocks) != 1:
        raise ValidationError(
            f"{source_path}: expected exactly one VPSIM_EXPECT block, found {len(blocks)}"
        )
    try:
        spec = json.loads(blocks[0])
    except json.JSONDecodeError as exc:
        raise ValidationError(f"{source_path}: invalid VPSIM_EXPECT JSON: {exc}") from exc
    if not isinstance(spec, dict):
        raise ValidationError("VPSIM_EXPECT must be a JSON object")
    if not spec.get("files") and not spec.get("values"):
        raise ValidationError("VPSIM_EXPECT must declare at least one file or value check")
    return spec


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


def require_string_list(check, key):
    values = check.get(key, [])
    if not isinstance(values, list) or any(not isinstance(item, str) for item in values):
        raise ValidationError(f"{key} must be a list of strings")
    return values


def validate_file_checks(root, checks):
    if not isinstance(checks, list):
        raise ValidationError("files must be a list")
    for check in checks:
        if not isinstance(check, dict):
            raise ValidationError("each files entry must be an object")
        pattern = check.get("path")
        files = safe_pattern(root, pattern)
        required = require_string_list(check, "contains")
        forbidden = require_string_list(check, "not_contains")
        counts = check.get("count", [])
        if not isinstance(counts, list):
            raise ValidationError("count must be a list")
        for path in files:
            content = path.read_text(encoding="utf-8", errors="replace")
            print(f"FILE {path.relative_to(root)}")
            for text in required:
                if text not in content:
                    raise ValidationError(f"{path}: required text not found: {text!r}")
                print(f"  PASS contains {text!r}")
            for text in forbidden:
                if text in content:
                    raise ValidationError(f"{path}: forbidden text found: {text!r}")
                print(f"  PASS not_contains {text!r}")
            for item in counts:
                if not isinstance(item, dict) or not isinstance(item.get("text"), str):
                    raise ValidationError("each count entry needs a text string")
                expected = item.get("equals")
                if isinstance(expected, bool) or not isinstance(expected, int) or expected < 0:
                    raise ValidationError("count.equals must be a non-negative integer")
                actual = content.count(item["text"])
                if actual != expected:
                    raise ValidationError(
                        f"{path}: {item['text']!r} occurs {actual} times; expected {expected}"
                    )
                print(f"  PASS count {item['text']!r} = {actual}")


def validate_values(root, checks):
    if not isinstance(checks, list):
        raise ValidationError("values must be a list")
    for check in checks:
        if not isinstance(check, dict):
            raise ValidationError("each values entry must be an object")
        name = check.get("name", "unnamed value")
        pattern = check.get("pattern")
        if not isinstance(pattern, str) or not pattern:
            raise ValidationError(f"{name}: pattern must be a non-empty regular expression")
        try:
            expression = re.compile(pattern)
        except re.error as exc:
            raise ValidationError(f"{name}: invalid regular expression: {exc}") from exc
        if expression.groups < 1:
            raise ValidationError(f"{name}: pattern must capture the numeric value in group 1")
        minimum = check.get("min")
        maximum = check.get("max")
        for label, bound in (("min", minimum), ("max", maximum)):
            if isinstance(bound, bool) or not isinstance(bound, (int, float)) or not math.isfinite(bound):
                raise ValidationError(f"{name}: {label} must be a finite number")
        if minimum > maximum:
            raise ValidationError(f"{name}: min must not exceed max")
        value_type = check.get("type", "float")
        if value_type not in ("float", "int"):
            raise ValidationError(f"{name}: type must be 'float' or 'int'")

        for path in safe_pattern(root, check.get("file")):
            content = path.read_text(encoding="utf-8", errors="replace")
            matches = expression.findall(content)
            if len(matches) != 1:
                raise ValidationError(
                    f"{path}: {name} matched {len(matches)} times; expected exactly one value"
                )
            raw_value = matches[0]
            if isinstance(raw_value, tuple):
                raw_value = raw_value[0]
            try:
                value = int(raw_value) if value_type == "int" else float(raw_value)
            except (TypeError, ValueError) as exc:
                raise ValidationError(f"{path}: {name} is not a valid {value_type}: {raw_value!r}") from exc
            if isinstance(value, float) and not math.isfinite(value):
                raise ValidationError(f"{path}: {name} is not finite")
            if not minimum <= value <= maximum:
                raise ValidationError(
                    f"{path}: {name}={value} is outside inclusive range [{minimum}, {maximum}]"
                )
            print(f"PASS {name}: {value} (expected {minimum}..{maximum})")


def validate(source_path, output_dir):
    root = Path(output_dir)
    if not root.is_dir():
        raise ValidationError(f"output directory does not exist: {root}")
    spec = load_expectations(source_path)
    validate_file_checks(root, spec.get("files", []))
    validate_values(root, spec.get("values", []))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", required=True, help="C source containing VPSIM_EXPECT")
    parser.add_argument("--output-dir", required=True, help="simulation output directory")
    args = parser.parse_args()
    try:
        validate(args.source, args.output_dir)
    except (OSError, ValidationError) as exc:
        print(f"OUTPUT VALIDATION FAILED: {exc}", file=sys.stderr)
        return 1
    print("OUTPUT VALIDATION PASSED")
    return 0


if __name__ == "__main__":
    sys.exit(main())
