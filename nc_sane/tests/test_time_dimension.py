"""Exercise nc_sane against synthetic NetCDF flight time coordinates."""

from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

import xarray as xr


PROGRAM = Path(__file__).resolve().parents[1] / "nc_sane"


class TestTimeDimension(unittest.TestCase):
    def run_nc_sane(self, interval, time):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "sample.nc"
            dataset = xr.Dataset(
                coords={"Time": ("Time", time, {"strptime_format": "seconds since %F %T %z"})},
                attrs={"TimeInterval": interval},
            )
            dataset.to_netcdf(path)
            result = subprocess.run(
                [sys.executable, "-W", "error::FutureWarning", str(PROGRAM), "-v", str(path)],
                capture_output=True,
                text=True,
                timeout=30,
            )
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertNotIn("FutureWarning", result.stderr)
        self.assertIn(f"Reported Time dimension range (seconds): {len(time)}", result.stdout)
        return result.stdout

    def test_matching_time_interval(self):
        output = self.run_nc_sane("12:00:00-12:00:04", [0, 1, 2, 3])
        self.assertIn("Reported and calculated time intervals match!", output)
        self.assertIn("No midnight rollover detected.", output)

    def test_mismatched_time_interval(self):
        output = self.run_nc_sane("12:00:00-12:00:10", [0, 1, 2, 3])
        self.assertIn("Reported and calculated time interval do NOT match!", output)

    def test_midnight_rollover(self):
        output = self.run_nc_sane("23:59:58-00:00:02", [0, 1, 2, 3])
        self.assertIn("Midnight Rollover was detected...", output)
        self.assertIn("Reported and calculated time intervals match!", output)


if __name__ == "__main__":
    unittest.main()
