"""CLI argument regressions; run with FLT_TIME pointing to the compiled binary."""
import os
import pathlib
import subprocess
import unittest


BINARY = os.environ.get(
    "FLT_TIME", str(pathlib.Path(__file__).resolve().parents[1] / "flt_time")
)


class ArgumentTests(unittest.TestCase):
    def assert_error(self, args, message):
        result = subprocess.run(
            [BINARY, *args], capture_output=True, text=True, timeout=5
        )
        self.assertEqual(result.returncode, 1, result.stderr)
        self.assertIn(message, result.stderr)

    def test_no_arguments(self):
        self.assert_error([], "Usage:")

    def test_missing_filename_after_flag(self):
        for args in (["-d"], ["-s"], ["-d", "-s", "-r"], ["-t", "25"], ["-v", "GSPD"]):
            with self.subTest(args=args):
                self.assert_error(args, "Missing netCDF file argument")

    def test_missing_option_value(self):
        self.assert_error(["-t"], "Option -t requires")
        self.assert_error(["-v"], "Option -v requires")
        self.assert_error(["-v", "-d"], "Option -v requires")

    def test_invalid_option_value(self):
        self.assert_error(["-t", "invalid", "input.nc"], "numeric speed cutoff")
        self.assert_error(["-t", "nan", "input.nc"], "numeric speed cutoff")
        self.assert_error(["-v", "x" * 32, "input.nc"], "name is too long")

    def test_unknown_option(self):
        self.assert_error(["-bad"], "Unknown option")

    def test_valid_options_reach_file_open(self):
        for args in ([], ["-d"], ["-s", "-r"], ["-t", "25.5"], ["-v", "WOW_A"]):
            with self.subTest(args=args):
                self.assert_error([*args, "/nonexistent/flt_time-test.nc"], "Could not open NetCDF file")


if __name__ == "__main__":
    unittest.main()
