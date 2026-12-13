"""Exercise the actual OTA header check against both PlatformIO builds."""
from pathlib import Path
import gzip
import re
import subprocess
import sys

root = Path(__file__).resolve().parents[1]
header = (root / "src/index_html.h").read_text(encoding="ascii")
compressed = bytes(int(x, 16) for x in re.findall(r"0x([0-9a-f]{2})", header))
if gzip.decompress(compressed) != (root / "data/index.html").read_bytes():
    sys.exit("Generated page differs from data/index.html")

paths = []
for env in ("esp32c3supermini", "esp32s3supermini"):
    for file in ("firmware.bin", "bootloader.bin"):
        paths.append(root / ".pio/build" / env / file)

result = subprocess.run([sys.executable, "tests/run.py", *paths], cwd=root,
                        check=True, stdout=subprocess.PIPE, text=True)
if "Image checks passed" not in result.stdout:
    sys.exit("Image checks did not run")

print(result.stdout.strip())
