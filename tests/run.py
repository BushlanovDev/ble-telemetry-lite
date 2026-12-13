"""Build the portable firmware modules with a host C++11 compiler."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory() as work:
    exe = Path(work) / "firmware-tests.exe"
    sources = sorted(p for p in (root / "src").glob("*.cpp") if p.name != "main.cpp")
    subprocess.run([os.environ.get("CXX", "g++"), "-std=c++11", "-Wall", "-Wextra", "-Werror",
                    "-Isrc", "tests/firmware.cpp", *sources, "-o", exe], cwd=root, check=True)
    subprocess.run([exe, *sys.argv[1:]], check=True)
