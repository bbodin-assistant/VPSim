import json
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
            "simulation complete\nOK\nOK\n",
            encoding="utf-8",
        )

    def tearDown(self):
        self.temp.cleanup()

    def set_spec(self, spec):
        self.source.write_text(
            "/* VPSIM_EXPECT\n" + json.dumps(spec) + "\n*/\n",
            encoding="utf-8",
        )

    def test_repository_c_expectation_comments_parse(self):
        source_dir = Path(__file__).resolve().parents[1] / "src_c"
        cases = [
            "testcase_sesam_019_pmu_microbench.c",
            "testcase_sesam_020_pmu_bandwidth.c",
            "testcase_sesam_021_cache_hierarchy.c",
            "testcase_sesam_022_cache_hierarchy_robust.c",
        ]
        for case in cases:
            with self.subTest(case=case):
                spec = load_expectations(source_dir / case)
                self.assertEqual(len(spec["files"]), 1)
                self.assertEqual(len(spec["values"]), 1)

    def test_all_supported_checks(self):
        self.set_spec({
            "files": [{
                "path": "*_stats.log",
                "contains": ["simulation complete"],
                "not_contains": ["fatal error"],
                "count": [{"text": "OK", "equals": 2}],
            }],
            "values": [{
                "file": "*_stats.log",
                "name": "simulation_time",
                "pattern": r"sc_simulation_time\s+([0-9]+)\s+ns",
                "type": "int",
                "min": 1000,
                "max": 1500,
            }],
        })
        validate(self.source, self.output)

    def test_missing_file_fails(self):
        self.set_spec({"files": [{"path": "missing.log"}]})
        with self.assertRaisesRegex(ValidationError, "not found"):
            validate(self.source, self.output)

    def test_missing_required_string_fails(self):
        self.set_spec({"files": [{"path": "*_stats.log", "contains": ["absent"]}]})
        with self.assertRaisesRegex(ValidationError, "required text"):
            validate(self.source, self.output)

    def test_forbidden_string_fails(self):
        self.set_spec({"files": [{"path": "*_stats.log", "not_contains": ["simulation complete"]}]})
        with self.assertRaisesRegex(ValidationError, "forbidden text"):
            validate(self.source, self.output)

    def test_wrong_occurrence_count_fails(self):
        self.set_spec({"files": [{"path": "*_stats.log", "count": [{"text": "OK", "equals": 1}]}]})
        with self.assertRaisesRegex(ValidationError, "occurs 2 times"):
            validate(self.source, self.output)

    def test_float_value_at_inclusive_bounds_passes(self):
        with (self.output / "run_stats.log").open("a", encoding="utf-8") as stream:
            stream.write("load_rate 1.25 MB_per_cycle\n")
        self.set_spec({"values": [{
            "file": "*_stats.log", "name": "load_rate",
            "pattern": r"load_rate\s+([0-9]+\.[0-9]+)",
            "type": "float", "min": 1.25, "max": 1.25,
        }]})
        validate(self.source, self.output)

    def test_value_below_lower_bound_fails(self):
        self.set_spec({"values": [{
            "file": "*_stats.log", "name": "time",
            "pattern": r"sc_simulation_time\s+([0-9]+)\s+ns",
            "type": "int", "min": 1300, "max": 1500,
        }]})
        with self.assertRaisesRegex(ValidationError, "outside inclusive range"):
            validate(self.source, self.output)

    def test_value_above_upper_bound_fails(self):
        self.set_spec({"values": [{
            "file": "*_stats.log", "name": "time",
            "pattern": r"sc_simulation_time\s+([0-9]+)\s+ns",
            "type": "int", "min": 1000, "max": 1200,
        }]})
        with self.assertRaisesRegex(ValidationError, "outside inclusive range"):
            validate(self.source, self.output)

    def test_ambiguous_value_fails(self):
        with (self.output / "run_stats.log").open("a", encoding="utf-8") as stream:
            stream.write("sc_simulation_time 1400 ns\n")
        self.set_spec({"values": [{
            "file": "*_stats.log", "name": "time",
            "pattern": r"sc_simulation_time\s+([0-9]+)\s+ns",
            "type": "int", "min": 1000, "max": 1500,
        }]})
        with self.assertRaisesRegex(ValidationError, "matched 2 times"):
            validate(self.source, self.output)

    def test_path_traversal_is_rejected(self):
        self.set_spec({"files": [{"path": "../outside.log"}]})
        with self.assertRaisesRegex(ValidationError, "stay inside"):
            validate(self.source, self.output)

    def test_malformed_expectations_fail(self):
        self.source.write_text("/* VPSIM_EXPECT {not json} */", encoding="utf-8")
        with self.assertRaisesRegex(ValidationError, "invalid VPSIM_EXPECT JSON"):
            validate(self.source, self.output)


if __name__ == "__main__":
    unittest.main()
