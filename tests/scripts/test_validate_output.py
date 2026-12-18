import tempfile
import unittest
from pathlib import Path

from validate_output import ValidationError, load_expectations, validate


class OutputValidatorTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.root = Path(self.temp.name)
        self.source = self.root / "case.c"
        self.output = self.root / "output"
        self.output.mkdir()
        (self.output / "run_stats.log").write_text(
            "[Stats] (global) sc_simulation_time 1250 ns\n"
            "simulation complete\nOK\nOK\n"
            "temperature: 25.5\n",
            encoding="utf-8",
        )

    def tearDown(self):
        self.temp.cleanup()

    def set_spec(self, body):
        self.source.write_text(
            "/*\n * VPSIM_EXPECT:\n" + body + "\n */\n",
            encoding="utf-8",
        )

    def test_repository_expectation_comments_parse(self):
        source_dir = Path(__file__).resolve().parents[1] / "src_c"
        cases = [
            "testcase_sesam_019_pmu_microbench.c",
            "testcase_sesam_020_pmu_bandwidth.c",
            "testcase_sesam_021_cache_hierarchy.c",
            "testcase_sesam_022_cache_hierarchy_robust.c",
        ]
        for case in cases:
            with self.subTest(case=case):
                groups = load_expectations(source_dir / case)
                expected_patterns = ["*_stats.log", "*_run.log"]
                self.assertEqual([group["path"] for group in groups], expected_patterns)
                self.assertTrue(all(group["platform"] is None for group in groups))
                self.assertTrue(all(group["checks"] for group in groups))

    def test_all_assertions_pass(self):
        self.set_spec(
            ' * [*_stats.log]\n'
            ' * CONTAINS "simulation complete"\n'
            ' * ABSENT "fatal error"\n'
            ' * OCCURS "OK" = 2\n'
            r' * IN_RANGE "sc_simulation_time\s+(\d+)\s+ns" = 1000..1500' + "\n"
            r' * EQUALS "temperature:\s+([\d.]+)" = 25.5'
        )
        validate(self.source, self.output, platform="simple")


    def test_platform_sections_match_globs_case_insensitively(self):
        self.set_spec(
            ' * [platform:GPP*] [file:*_stats.log]\\n'
            ' * CONTAINS "simulation complete"\\n'
            ' * [platform:rpi4] [file:missing.log]\\n'
            ' * CONTAINS "anything"'
        )
        validate(self.source, self.output, platform="gpp04")

    def test_platform_sections_are_skipped_for_other_platforms(self):
        self.set_spec(
            ' * [platform:rpi4] [file:missing.log]\\n'
            ' * CONTAINS "anything"'
        )
        validate(self.source, self.output, platform="simple")

    def test_file_only_section_applies_to_any_platform(self):
        self.set_spec(
            ' * [file:*_stats.log]\\n'
            ' * CONTAINS "simulation complete"'
        )
        validate(self.source, self.output, platform="rpi4")

    def test_empty_platform_pattern_is_rejected(self):
        self.set_spec(' * [platform:] [file:*_stats.log]\\n * CONTAINS "anything"')
        with self.assertRaisesRegex(ValidationError, "platform pattern is empty"):
            load_expectations(self.source)

    def test_missing_file_fails(self):
        self.set_spec(' * [missing.log]\n * CONTAINS "anything"')
        with self.assertRaisesRegex(ValidationError, "not found"):
            validate(self.source, self.output)

    def test_missing_stats_log_fails(self):
        (self.output / "run_stats.log").unlink()
        self.set_spec(' * [*_stats.log]\n * CONTAINS "simulation complete"')
        with self.assertRaisesRegex(ValidationError, r"expected output file not found: \\*_stats\\.log"):
            validate(self.source, self.output)

    def test_contains_fails_when_text_missing(self):
        self.set_spec(' * [*_stats.log]\n * CONTAINS "absent"')
        with self.assertRaisesRegex(ValidationError, "required text"):
            validate(self.source, self.output)

    def test_absent_fails_when_text_is_present(self):
        self.set_spec(' * [*_stats.log]\n * ABSENT "simulation complete"')
        with self.assertRaisesRegex(ValidationError, "forbidden text"):
            validate(self.source, self.output)

    def test_occurs_checks_exact_count(self):
        self.set_spec(' * [*_stats.log]\n * OCCURS "OK" = 1')
        with self.assertRaisesRegex(ValidationError, "occurs 2 times"):
            validate(self.source, self.output)

    def test_range_accepts_inclusive_bounds(self):
        self.set_spec(
            ' * [*_stats.log]\n'
            r' * IN_RANGE "sc_simulation_time\s+(\d+)\s+ns" = 1250..1250'
        )
        validate(self.source, self.output)

    def test_range_rejects_out_of_range_value(self):
        self.set_spec(
            ' * [*_stats.log]\n'
            r' * IN_RANGE "sc_simulation_time\s+(\d+)\s+ns" = 1300..1500'
        )
        with self.assertRaisesRegex(ValidationError, "outside inclusive range"):
            validate(self.source, self.output)

    def test_equals_checks_numeric_value(self):
        self.set_spec(
            ' * [*_stats.log]\n'
            r' * EQUALS "temperature:\s+([\d.]+)" = 25.5'
        )
        validate(self.source, self.output)

    def test_equals_rejects_different_value(self):
        self.set_spec(
            ' * [*_stats.log]\n'
            r' * EQUALS "temperature:\s+([\d.]+)" = 26'
        )
        with self.assertRaisesRegex(ValidationError, "does not equal"):
            validate(self.source, self.output)

    def test_numeric_pattern_must_match_exactly_once(self):
        with (self.output / "run_stats.log").open("a", encoding="utf-8") as stream:
            stream.write("sc_simulation_time 1400 ns\n")
        self.set_spec(
            ' * [*_stats.log]\n'
            r' * IN_RANGE "sc_simulation_time\s+(\d+)\s+ns" = 1000..1500'
        )
        with self.assertRaisesRegex(ValidationError, "matched 2 times"):
            validate(self.source, self.output)

    def test_path_traversal_is_rejected(self):
        self.set_spec(' * [../outside.log]\n * CONTAINS "anything"')
        with self.assertRaisesRegex(ValidationError, "stay inside"):
            validate(self.source, self.output)

    def test_malformed_assertion_fails(self):
        self.set_spec(' * [*_stats.log]\n * UNKNOWN "anything"')
        with self.assertRaisesRegex(ValidationError, "invalid assertion"):
            load_expectations(self.source)

    def test_missing_assertions_fail(self):
        self.set_spec(' * [*_stats.log]')
        with self.assertRaisesRegex(ValidationError, "at least one assertion"):
            load_expectations(self.source)


if __name__ == "__main__":
    unittest.main()
