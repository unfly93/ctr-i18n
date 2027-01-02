#!/usr/bin/env python3
"""Host unit tests for tools/gen_i18n.py (positive codegen + negative printf/JSON cases)."""

from __future__ import annotations

import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
GEN = ROOT / "tools" / "gen_i18n.py"
GOOD_LOCALES = ROOT / "tests" / "fixtures" / "locales"
BAD_LOCALES = ROOT / "tests" / "fixtures" / "bad_locales"


def run_gen(*args: str) -> subprocess.CompletedProcess[str]:
    return subprocess.run(
        [sys.executable, str(GEN), *args],
        capture_output=True,
        text=True,
        check=False,
    )


class GenI18nTests(unittest.TestCase):
    def test_good_locales_check_passes(self) -> None:
        res = run_gen("--locales-dir", str(GOOD_LOCALES), "--check")
        self.assertEqual(res.returncode, 0, msg=res.stderr)

    def test_bad_locales_swapped_order_fails(self) -> None:
        res = run_gen("--locales-dir", str(BAD_LOCALES), "--check")
        self.assertNotEqual(res.returncode, 0)
        self.assertIn("printf placeholder mismatch", res.stderr)

    def test_codegen_outputs_header_and_standalone_c(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            out_ids = Path(td) / "demo_ids.h"
            out_data = Path(td) / "demo_data.c"
            res = run_gen(
                "--locales-dir", str(GOOD_LOCALES),
                "--out-ids", str(out_ids),
                "--out-data", str(out_data),
                "--prefix", "DEMO_",
                "--langs", "en,zh-CN,ja",
                "--symbol", "g_demo_table",
            )
            self.assertEqual(res.returncode, 0, msg=res.stderr)
            ids_txt = out_ids.read_text(encoding="utf-8")
            data_txt = out_data.read_text(encoding="utf-8")
            self.assertIn("DEMO_TITLE = 0,", ids_txt)
            self.assertIn("DEMO_COUNT = 8", ids_txt)
            self.assertIn("extern const CtrI18nTable g_demo_table;", ids_txt)
            self.assertIn("const CtrI18nTable g_demo_table = {", data_txt)
            self.assertIn(".lang_count          = 3u,", data_txt)

    def test_negative_printf_cases(self) -> None:
        bad_cases = [
            ("count_mismatch", {"K": "A %s %d"}, {"K": "A %s"}),
            ("arm32_32_vs_64", {"K": "V %ld"}, {"K": "V %lld"}),
            ("arm32_zu_vs_llu", {"K": "V %zu"}, {"K": "V %llu"}),
            ("str_vs_ptr", {"K": "P %s"}, {"K": "P %p"}),
            ("forbidden_n", {"K": "N %d"}, {"K": "N %n"}),
            ("mixed_positional", {"K": "%s %d"}, {"K": "%1$s %d"}),
            ("positional_gap", {"K": "%s"}, {"K": "%2$s"}),
            ("dynamic_star_miss", {"K": "%*.*s"}, {"K": "%*s"}),
            ("dangling_percent", {"K": "100%%"}, {"K": "100%"}),
        ]
        for name, en_obj, fr_obj in bad_cases:
            with self.subTest(case=name), tempfile.TemporaryDirectory() as td:
                p = Path(td)
                (p / "en.json").write_text(json.dumps(en_obj), encoding="utf-8")
                (p / "fr.json").write_text(json.dumps(fr_obj), encoding="utf-8")
                res = run_gen("--locales-dir", str(p), "--check")
                self.assertNotEqual(res.returncode, 0, msg=f"{name} unexpectedly passed")

    def test_positive_printf_equivalence(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            p = Path(td)
            (p / "en.json").write_text(
                json.dumps({
                    "A": "Code %03lX (100%%)",
                    "B": "Bound %s to %d",
                    "C": "Len %zu",
                    "D": "Dyn %*.*s",
                }),
                encoding="utf-8",
            )
            # Test UTF-8 BOM + width differences + valid positional reordering
            (p / "ja.json").write_bytes(
                b"\xef\xbb\xbf" + json.dumps({
                    "A": "100%% %X",
                    "B": "%2$d: %1$s",
                    "C": "%u",
                    "D": "%3$*1$.*2$s",
                }).encode("utf-8")
            )
            res = run_gen("--locales-dir", str(p), "--check")
            self.assertEqual(res.returncode, 0, msg=res.stderr)

    def test_duplicate_json_key_rejected(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            p = Path(td)
            (p / "en.json").write_text('{"K": "one", "K": "two"}', encoding="utf-8")
            res = run_gen("--locales-dir", str(p), "--check")
            self.assertNotEqual(res.returncode, 0)
            self.assertIn("duplicate key", res.stderr)

    def test_embedded_nul_rejected(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            p = Path(td)
            (p / "en.json").write_text('{"K": "hi"}', encoding="utf-8")
            (p / "fr.json").write_text('{"K": "hi\\u0000there"}', encoding="utf-8")
            res = run_gen("--locales-dir", str(p), "--check")
            self.assertNotEqual(res.returncode, 0)
            self.assertIn("NUL", res.stderr)

    def test_lone_surrogate_rejected(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            p = Path(td)
            (p / "en.json").write_text('{"K": "hi"}', encoding="utf-8")
            (p / "fr.json").write_text('{"K": "bad\\uD83D"}', encoding="utf-8")
            res = run_gen("--locales-dir", str(p), "--check")
            self.assertNotEqual(res.returncode, 0)
            self.assertIn("surrogate", res.stderr)

    def test_emit_charset_dedup_ascii_and_unicode(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            charset_path = Path(td) / "charset.txt"
            res = run_gen(
                "--locales-dir", str(GOOD_LOCALES),
                "--check",
                "--emit-charset", str(charset_path),
            )
            self.assertEqual(res.returncode, 0, msg=res.stderr)
            raw = charset_path.read_text(encoding="utf-8")
            self.assertTrue(raw.endswith("\n"))
            body = raw[:-1]
            # Must contain every printable ASCII char 0x20..0x7E
            for cp in range(0x20, 0x7F):
                self.assertIn(chr(cp), body)
            # Must contain CJK characters from zh-CN.json and ja.json
            for ch in ("你", "好", "简", "こ", "ん", "読"):
                self.assertIn(ch, body)
            # Must be strictly unique and sorted by Unicode codepoint
            self.assertEqual(len(body), len(set(body)))
            self.assertEqual(list(body), sorted(body, key=ord))

    def test_no_printf_check_allows_literal_percent(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            p = Path(td)
            (p / "en.json").write_text(json.dumps({"PCT": "75%", "DELTA": "+10%"}), encoding="utf-8")
            (p / "zh-TW.json").write_text(json.dumps({"PCT": "75%", "DELTA": "+10%"}), encoding="utf-8")
            # Default fails on dangling '%'
            res_fail = run_gen("--locales-dir", str(p), "--check")
            self.assertNotEqual(res_fail.returncode, 0)
            # --no-printf-check succeeds cleanly
            res_ok = run_gen("--locales-dir", str(p), "--check", "--no-printf-check")
            self.assertEqual(res_ok.returncode, 0, msg=res_ok.stderr)


if __name__ == "__main__":
    unittest.main(verbosity=2)
