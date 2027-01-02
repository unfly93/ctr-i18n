#!/usr/bin/env python3
"""
ctr-i18n build-time code generator and printf-placeholder validator.

Pure Python 3 standard library implementation compatible with Crowdin / Weblate
flat JSON locale files. Produces:
  - --out-ids  : C header with string ID enum and extern CtrI18nTable declaration
  - --out-data : Standalone C11 source file defining the built-in CtrI18nTable

Copyright (c) 2026 unfly93
SPDX-License-Identifier: MIT
"""

from __future__ import annotations

import argparse
import json
import re
import sys
from pathlib import Path
from typing import Dict, List, Optional, Tuple

MAX_FMT_ARGS = 32
VALID_C_IDENT_RE = re.compile(r"^[A-Za-z_][A-Za-z0-9_]*$")


class FormatSpecError(ValueError):
    """Raised when a printf format string is malformed or unsafe."""


def _parse_pos_index(fmt: str, idx: int) -> Optional[Tuple[int, int]]:
    """Parse POSIX positional argument index 'n$' starting at fmt[idx]."""
    n = len(fmt)
    if idx >= n or not ("1" <= fmt[idx] <= "9"):
        return None
    j = idx
    val = 0
    while j < n and ("0" <= fmt[j] <= "9"):
        val = val * 10 + (ord(fmt[j]) - ord("0"))
        if val > MAX_FMT_ARGS:
            return None
        j += 1
    if j < n and fmt[j] == "$":
        return val, j + 1
    return None


def parse_printf_signature(fmt: str) -> Tuple[str, ...]:
    """
    Extract canonical ARM32-ABI argument type signature from a C printf format string.

    Rules (kept 1:1 identical with src/core/ctr_i18n.c):
      - '%%' is a literal percent sign and consumes 0 arguments.
      - Pure numeric width/precision/flags are ignored (e.g. '%03lX' matches '%X').
      - Dynamic '*' width/precision each consume an INT32 argument.
      - POSIX positional arguments ('%1$s', '%2$d', '*1$') are supported by slot matching;
        mixing positional and sequential specs, gaps (e.g. '%2$s' without '%1$'), or
        conflicting types on the same slot are rejected.
      - ARM32 integer widths are separated: 32-bit (hh/h/none/l/z/t) vs 64-bit (ll/j).
      - '%s' and '%p' are strictly distinct.
      - '%n' and malformed/dangling '%' specifiers are rejected.
    """
    n = len(fmt)
    i = 0
    mode = 0  # 0 = undecided, 1 = sequential, 2 = positional
    seq_idx = 0
    max_slot = 0
    slots: Dict[int, str] = {}

    def record(slot_1based: int, arg_type: str) -> None:
        nonlocal max_slot
        if slot_1based <= 0 or slot_1based > MAX_FMT_ARGS:
            raise FormatSpecError(f"argument index {slot_1based} out of range 1..{MAX_FMT_ARGS}")
        prev = slots.get(slot_1based)
        if prev is not None and prev != arg_type:
            raise FormatSpecError(
                f"conflicting types for positional slot {slot_1based}: {prev} vs {arg_type}"
            )
        slots[slot_1based] = arg_type
        if slot_1based > max_slot:
            max_slot = slot_1based

    while i < n:
        if fmt[i] != "%":
            i += 1
            continue
        i += 1
        if i >= n:
            raise FormatSpecError("dangling '%' at end of format string")
        if fmt[i] == "%":
            i += 1
            continue

        # Optional positional index: %n$
        conv_slot = 0
        pos = _parse_pos_index(fmt, i)
        if pos is not None:
            if mode == 1:
                raise FormatSpecError("cannot mix positional (%n$) and sequential format specifiers")
            mode = 2
            conv_slot, i = pos
        else:
            if mode == 2:
                raise FormatSpecError("cannot mix positional (%n$) and sequential format specifiers")
            mode = 1

        # Flags
        while i < n and fmt[i] in "-+ #0'":
            i += 1

        # Width: '*' (with optional m$) or digits
        if i < n and fmt[i] == "*":
            i += 1
            wpos = _parse_pos_index(fmt, i)
            if wpos is not None:
                if mode != 2:
                    raise FormatSpecError("positional width '*m$' used in sequential format string")
                w_slot, i = wpos
                record(w_slot, "INT32")
            else:
                if mode != 1:
                    raise FormatSpecError("non-positional width '*' used in positional format string")
                seq_idx += 1
                record(seq_idx, "INT32")
        else:
            while i < n and ("0" <= fmt[i] <= "9"):
                i += 1

        # Precision: '.' followed by '*' (with optional m$) or digits
        if i < n and fmt[i] == ".":
            i += 1
            if i < n and fmt[i] == "*":
                i += 1
                ppos = _parse_pos_index(fmt, i)
                if ppos is not None:
                    if mode != 2:
                        raise FormatSpecError("positional precision '.*m$' used in sequential format string")
                    p_slot, i = ppos
                    record(p_slot, "INT32")
                else:
                    if mode != 1:
                        raise FormatSpecError("non-positional precision '.*' used in positional format string")
                    seq_idx += 1
                    record(seq_idx, "INT32")
            else:
                while i < n and ("0" <= fmt[i] <= "9"):
                    i += 1

        # Length modifier
        lmod = ""
        if i < n:
            if fmt[i:i + 2] in ("hh", "ll"):
                lmod = fmt[i:i + 2]
                i += 2
            elif fmt[i] in ("h", "l", "j", "z", "t", "L"):
                lmod = fmt[i]
                i += 1

        if i >= n:
            raise FormatSpecError("unterminated format specifier")
        spec = fmt[i]
        i += 1

        if spec in ("d", "i"):
            if lmod == "L":
                raise FormatSpecError(f"invalid length modifier '{lmod}' for '%{spec}'")
            arg_type = "INT64" if lmod in ("ll", "j") else "INT32"
        elif spec in ("u", "o", "x", "X"):
            if lmod == "L":
                raise FormatSpecError(f"invalid length modifier '{lmod}' for '%{spec}'")
            arg_type = "UINT64" if lmod in ("ll", "j") else "UINT32"
        elif spec in ("f", "F", "e", "E", "g", "G", "a", "A"):
            if lmod in ("", "l"):
                arg_type = "DOUBLE"
            elif lmod == "L":
                arg_type = "LDOUBLE"
            else:
                raise FormatSpecError(f"invalid length modifier '{lmod}' for '%{spec}'")
        elif spec == "c":
            if lmod == "":
                arg_type = "CHAR"
            elif lmod == "l":
                arg_type = "WCHAR"
            else:
                raise FormatSpecError(f"invalid length modifier '{lmod}' for '%c'")
        elif spec == "s":
            if lmod == "":
                arg_type = "STR"
            elif lmod == "l":
                arg_type = "WSTR"
            else:
                raise FormatSpecError(f"invalid length modifier '{lmod}' for '%s'")
        elif spec == "p":
            if lmod != "":
                raise FormatSpecError(f"invalid length modifier '{lmod}' for '%p'")
            arg_type = "PTR"
        elif spec == "n":
            raise FormatSpecError("'%n' format specifier is forbidden for memory safety")
        else:
            raise FormatSpecError(f"unknown or unsupported format specifier '%{lmod}{spec}'")

        if mode == 2:
            record(conv_slot, arg_type)
        else:
            seq_idx += 1
            record(seq_idx, arg_type)

    if mode == 2:
        for slot in range(1, max_slot + 1):
            if slot not in slots:
                raise FormatSpecError(f"missing positional argument slot {slot}$ (gaps are invalid in POSIX printf)")

    return tuple(slots[s] for s in range(1, max_slot + 1))


def load_locale_json(path: Path) -> Dict[str, str]:
    """Load a flat JSON locale file (UTF-8 with optional BOM), rejecting duplicate keys and non-strings."""
    raw = path.read_text(encoding="utf-8-sig")

    def no_dups_hook(pairs: List[Tuple[str, object]]) -> Dict[str, object]:
        obj: Dict[str, object] = {}
        for k, v in pairs:
            if k in obj:
                raise ValueError(f"duplicate key '{k}'")
            obj[k] = v
        return obj

    data = json.loads(raw, object_pairs_hook=no_dups_hook)
    if not isinstance(data, dict):
        raise ValueError("root JSON value must be an object")

    out: Dict[str, str] = {}
    for k, v in data.items():
        if not isinstance(k, str) or not k:
            raise ValueError("locale keys must be non-empty strings")
        if not isinstance(v, str):
            raise ValueError(f"value for key '{k}' must be a string, got {type(v).__name__}")
        if "\x00" in k or "\x00" in v:
            raise ValueError(f"key '{k}' or its value contains embedded NUL (\\u0000)")
        if any(0xD800 <= ord(ch) <= 0xDFFF for ch in k) or any(0xD800 <= ord(ch) <= 0xDFFF for ch in v):
            raise ValueError(f"key '{k}' or its value contains lone UTF-16 surrogate")
        out[k] = v
    return out


def make_enum_ident(key: str, prefix: str) -> str:
    """Convert a JSON key and optional prefix into a valid C identifier."""
    sanitized = re.sub(r"[^A-Za-z0-9_]", "_", key).upper()
    if prefix and not sanitized.startswith(prefix):
        ident = f"{prefix}{sanitized}"
    else:
        ident = sanitized
    if not ident or ident[0].isdigit():
        ident = f"_{ident}"
    if not VALID_C_IDENT_RE.match(ident):
        raise ValueError(f"cannot build valid C identifier from key '{key}' -> '{ident}'")
    return ident


def c_escape(s: str) -> str:
    """Escape a Python string into a safe C11 UTF-8 string literal."""
    out = ['"']
    prev_q = False
    for ch in s:
        code = ord(ch)
        if ch == "\\":
            out.append("\\\\")
            prev_q = False
        elif ch == '"':
            out.append('\\"')
            prev_q = False
        elif ch == "\n":
            out.append("\\n")
            prev_q = False
        elif ch == "\r":
            out.append("\\r")
            prev_q = False
        elif ch == "\t":
            out.append("\\t")
            prev_q = False
        elif ch == "\b":
            out.append("\\b")
            prev_q = False
        elif ch == "\f":
            out.append("\\f")
            prev_q = False
        elif ch == "?" and prev_q:
            # Break potential C trigraphs like "??/"
            out.append("\\?")
            prev_q = False
        elif code < 0x20 or code == 0x7F:
            out.append(f"\\x{code:02X}\"\"")
            prev_q = False
        else:
            out.append(ch)
            prev_q = (ch == "?")
    out.append('"')
    return "".join(out)


def parse_args(argv: Optional[List[str]] = None) -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description="Generate ctr-i18n C11 tables and validate printf placeholders across locales."
    )
    parser.add_argument(
        "--locales-dir",
        type=Path,
        required=True,
        help="Directory containing flat JSON locale files (must include <fallback>.json).",
    )
    parser.add_argument(
        "--out-ids",
        type=Path,
        default=None,
        help="Output header path for string ID enum and extern CtrI18nTable declaration.",
    )
    parser.add_argument(
        "--out-data",
        type=Path,
        default=None,
        help="Output standalone C source path (.c) defining the CtrI18nTable.",
    )
    parser.add_argument(
        "--prefix",
        type=str,
        default="STR_",
        help="Prefix for generated enum constants (default: STR_).",
    )
    parser.add_argument(
        "--symbol",
        type=str,
        default="g_ctr_i18n_table",
        help="C symbol name for the generated CtrI18nTable (default: g_ctr_i18n_table).",
    )
    parser.add_argument(
        "--langs",
        type=str,
        default=None,
        help="Comma-separated built-in language order (e.g. 'en,zh-CN,ja'). Default: fallback first + sorted *.json.",
    )
    parser.add_argument(
        "--fallback",
        type=str,
        default="en",
        help="Reference/fallback language code (default: en).",
    )
    parser.add_argument(
        "--check",
        action="store_true",
        help="Validate locales and printf placeholders only without generating C files (for CI).",
    )
    parser.add_argument(
        "--strict",
        action="store_true",
        help="Fail on missing/empty translations or unknown extra keys in non-fallback locales.",
    )
    parser.add_argument(
        "--no-printf-check",
        action="store_true",
        help="Skip printf placeholder validation (useful for plain static UI strings containing literal '%').",
    )
    parser.add_argument(
        "--emit-charset",
        type=Path,
        default=None,
        help="Optional output path for deduplicated UTF-8 character set (ASCII 0x20-0x7E + all locale glyphs) for mkbcfnt.",
    )
    return parser.parse_args(argv)


def emit_charset_file(out_path: Path, tables: Dict[str, Dict[str, str]]) -> int:
    """Write sorted unique printable Unicode characters (ASCII 0x20..0x7E + all locale text)."""
    chars = {chr(cp) for cp in range(0x20, 0x7F)}
    for data in tables.values():
        for val in data.values():
            for ch in val:
                code = ord(ch)
                if code >= 0x20 and code != 0x7F:
                    chars.add(ch)
    sorted_chars = "".join(sorted(chars, key=ord))
    out_path.parent.mkdir(parents=True, exist_ok=True)
    out_path.write_text(sorted_chars + "\n", encoding="utf-8")
    return len(chars)


def main(argv: Optional[List[str]] = None) -> int:
    args = parse_args(argv)

    want_codegen = (args.out_ids is not None or args.out_data is not None)
    if want_codegen and (args.out_ids is None or args.out_data is None):
        print("[gen_i18n] ERROR: --out-ids and --out-data must be specified together", file=sys.stderr)
        return 2
    if not args.check and not want_codegen and args.emit_charset is None:
        print(
            "[gen_i18n] ERROR: specify --out-ids/--out-data, --emit-charset, or --check",
            file=sys.stderr,
        )
        return 2

    if args.prefix and not VALID_C_IDENT_RE.match(args.prefix):
        print(f"[gen_i18n] ERROR: invalid --prefix '{args.prefix}'", file=sys.stderr)
        return 2
    if not VALID_C_IDENT_RE.match(args.symbol):
        print(f"[gen_i18n] ERROR: invalid --symbol '{args.symbol}'", file=sys.stderr)
        return 2

    locales_dir: Path = args.locales_dir
    if not locales_dir.is_dir():
        print(f"[gen_i18n] ERROR: locales directory not found: {locales_dir}", file=sys.stderr)
        return 1

    fallback_code: str = args.fallback
    fallback_path = locales_dir / f"{fallback_code}.json"
    if not fallback_path.is_file():
        print(f"[gen_i18n] ERROR: fallback locale not found: {fallback_path}", file=sys.stderr)
        return 1

    try:
        ref_data = load_locale_json(fallback_path)
    except Exception as exc:
        print(f"[gen_i18n] ERROR: failed to parse {fallback_path.name}: {exc}", file=sys.stderr)
        return 1

    if not ref_data:
        print(f"[gen_i18n] ERROR: {fallback_path.name} contains no string keys", file=sys.stderr)
        return 1

    # Determine built-in languages
    if args.langs:
        builtin_langs = [x.strip() for x in args.langs.split(",") if x.strip()]
        if not builtin_langs:
            print("[gen_i18n] ERROR: --langs must specify at least one language", file=sys.stderr)
            return 2
        if len(set(builtin_langs)) != len(builtin_langs):
            print("[gen_i18n] ERROR: duplicate language code in --langs", file=sys.stderr)
            return 2
        if fallback_code not in builtin_langs:
            print(f"[gen_i18n] ERROR: fallback language '{fallback_code}' must be included in --langs", file=sys.stderr)
            return 2
    else:
        all_stems = sorted(p.stem for p in locales_dir.glob("*.json"))
        builtin_langs = [fallback_code] + [s for s in all_stems if s != fallback_code]

    # In --check mode, validate ALL *.json files in locales_dir (including community packs not in --langs)
    langs_to_validate = list(builtin_langs)
    if args.check:
        for p in sorted(locales_dir.glob("*.json")):
            if p.stem not in langs_to_validate:
                langs_to_validate.append(p.stem)

    keys = list(ref_data.keys())
    enum_idents: List[str] = []
    seen_idents: Dict[str, str] = {}
    errors: List[str] = []

    for k in keys:
        try:
            ident = make_enum_ident(k, args.prefix)
        except ValueError as exc:
            errors.append(f"{fallback_path.name}: {exc}")
            continue
        if ident in seen_idents:
            errors.append(
                f"{fallback_path.name}: enum identifier collision '{ident}' from keys '{seen_idents[ident]}' and '{k}'"
            )
        else:
            seen_idents[ident] = k
            enum_idents.append(ident)

    # Parse reference printf signatures
    ref_sigs: Dict[str, Tuple[str, ...]] = {}
    for k in keys:
        val = ref_data[k]
        if val == "":
            errors.append(f"{fallback_path.name}: key '{k}' must not be empty")
            continue
        if args.no_printf_check:
            continue
        try:
            ref_sigs[k] = parse_printf_signature(val)
        except FormatSpecError as exc:
            errors.append(f"{fallback_path.name}: key '{k}' has invalid printf format ({exc}): {val!r}")

    # Load and validate all target locales
    tables: Dict[str, Dict[str, str]] = {fallback_code: ref_data}
    for code in langs_to_validate:
        if code == fallback_code:
            continue
        lpath = locales_dir / f"{code}.json"
        if not lpath.is_file():
            errors.append(f"missing locale file: {lpath}")
            continue
        try:
            ldata = load_locale_json(lpath)
        except Exception as exc:
            errors.append(f"{lpath.name}: failed to parse JSON ({exc})")
            continue

        tables[code] = ldata

        # Warn or error on extra unknown keys
        for extra_k in ldata:
            if extra_k not in ref_data:
                msg = f"{lpath.name}: unknown key '{extra_k}' not present in {fallback_path.name}"
                if args.strict:
                    errors.append(msg)
                else:
                    print(f"[gen_i18n] WARN: {msg}", file=sys.stderr)

        # Validate every reference key
        for k in keys:
            if k not in ldata or ldata[k] == "":
                msg = f"{lpath.name}: missing/empty key '{k}' (will fall back to {fallback_code})"
                if args.strict:
                    errors.append(msg)
                else:
                    print(f"[gen_i18n] WARN: {msg}", file=sys.stderr)
                continue

            if k not in ref_sigs:
                continue
            try:
                cand_sig = parse_printf_signature(ldata[k])
            except FormatSpecError as exc:
                errors.append(
                    f"{lpath.name}: key '{k}' has invalid printf format ({exc}): {ldata[k]!r}"
                )
                continue

            if cand_sig != ref_sigs[k]:
                errors.append(
                    f"{lpath.name}: key '{k}' printf placeholder mismatch! "
                    f"expected {ref_sigs[k]} from {fallback_path.name} ({ref_data[k]!r}), "
                    f"got {cand_sig} ({ldata[k]!r})"
                )

    if errors:
        for err in errors:
            print(f"[gen_i18n] ERROR: {err}", file=sys.stderr)
        print(f"[gen_i18n] FAILED with {len(errors)} error(s).", file=sys.stderr)
        return 1

    if args.emit_charset is not None:
        nchars = emit_charset_file(args.emit_charset, tables)
        print(f"[gen_i18n] Emitted {nchars} unique character(s) to {args.emit_charset}")

    if args.check or not want_codegen:
        print(
            f"[gen_i18n] OK: validated {len(langs_to_validate)} locale(s), {len(keys)} key(s)."
        )
        return 0

    # Generate --out-ids (.h)
    guard = "CTR_I18N_GEN_" + re.sub(r"[^A-Za-z0-9]", "_", args.out_ids.name).upper()
    count_ident = f"{args.prefix}COUNT" if args.prefix else "STR_COUNT"

    id_lines: List[str] = [
        "/* Auto-generated by ctr-i18n tools/gen_i18n.py -- DO NOT EDIT MANUALLY. */",
        f"#ifndef {guard}",
        f"#define {guard}",
        "",
        "#include \"ctr_i18n.h\"",
        "",
        "#ifdef __cplusplus",
        "extern \"C\" {",
        "#endif",
        "",
        "enum {",
    ]
    for i, ident in enumerate(enum_idents):
        id_lines.append(f"    {ident} = {i},")
    id_lines.extend([
        f"    {count_ident} = {len(keys)}",
        "};",
        "",
        f"extern const CtrI18nTable {args.symbol};",
        "",
        "#ifdef __cplusplus",
        "}",
        "#endif",
        "",
        f"#endif /* {guard} */",
        "",
    ])

    # Generate --out-data (.c)
    fallback_idx = builtin_langs.index(fallback_code)
    data_lines: List[str] = [
        "/* Auto-generated by ctr-i18n tools/gen_i18n.py -- DO NOT EDIT MANUALLY. */",
        "",
        "#include \"ctr_i18n.h\"",
        "",
        f"static const char* const k_{args.symbol}_lang_codes[{len(builtin_langs)}] = {{",
    ]
    for code in builtin_langs:
        data_lines.append(f"    {c_escape(code)},")
    data_lines.extend([
        "};",
        "",
        f"static const char* const k_{args.symbol}_keys[{len(keys)}] = {{",
    ])
    for k in keys:
        data_lines.append(f"    {c_escape(k)},")
    data_lines.append("};")
    data_lines.append("")

    for idx, code in enumerate(builtin_langs):
        d = tables[code]
        data_lines.append(f"static const char* const k_{args.symbol}_lang_{idx}[{len(keys)}] = {{")
        for k in keys:
            val = d.get(k) or ref_data[k]
            data_lines.append(f"    {c_escape(val)},")
        data_lines.append("};")
        data_lines.append("")

    data_lines.append(f"static const char* const* const k_{args.symbol}_tables[{len(builtin_langs)}] = {{")
    for idx in range(len(builtin_langs)):
        data_lines.append(f"    k_{args.symbol}_lang_{idx},")
    data_lines.extend([
        "};",
        "",
        f"extern const CtrI18nTable {args.symbol};",
        f"const CtrI18nTable {args.symbol} = {{",
        f"    .lang_count          = {len(builtin_langs)}u,",
        f"    .str_count           = {len(keys)}u,",
        f"    .fallback_lang_index = {fallback_idx}u,",
        f"    .lang_codes          = k_{args.symbol}_lang_codes,",
        f"    .keys                = k_{args.symbol}_keys,",
        f"    .tables              = k_{args.symbol}_tables,",
        "};",
        "",
    ])

    args.out_ids.parent.mkdir(parents=True, exist_ok=True)
    args.out_ids.write_text("\n".join(id_lines), encoding="utf-8")
    args.out_data.parent.mkdir(parents=True, exist_ok=True)
    args.out_data.write_text("\n".join(data_lines), encoding="utf-8")
    return 0


if __name__ == "__main__":
    sys.exit(main())
