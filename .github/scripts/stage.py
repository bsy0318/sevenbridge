import hashlib
import os
import re
import shutil
from pathlib import Path
from zipfile import ZipFile


platform = os.environ["RUNNER_OS"]
arch, module = {
    "Windows": ("AMD64", "php_sevenbridge.dll"),
    "Linux": ("x86_64", "sevenbridge.so"),
}[platform]
series = re.escape(os.environ["PHP_SERIES"])
threading = os.environ["THREADING"]
package, = Path("dist").glob("SevenBridge-*.zip")
pattern = rf"SevenBridge-\d+\.\d+\.\d+-{platform}-{arch}-php{series}\.\d+-64-{threading}"
if not re.fullmatch(pattern, package.stem):
    raise SystemExit(f"Unexpected build target: {package.name}")

digest = package.with_suffix(".zip.sha256").read_text().split()[0]
if hashlib.sha256(package.read_bytes()).hexdigest() != digest:
    raise SystemExit(f"Invalid checksum: {package.name}")

output = Path("release")
output.mkdir()
with ZipFile(package) as archive:
    for name in ("LICENSE", "NOTICE", "conf.d/30-sevenbridge.ini", module, "tests/removed.php",
                 "tests/surface.php", "tests/language.php", "tests/standalone.php",
                 "tests/arguments.php", "tests/constants.php", "tests/parity.php", "tests/scoped.php", "tests/php7.json"):
        if not archive.getinfo(f"{package.stem}/{name}").file_size:
            raise SystemExit(f"Empty package entry: {name}")
    binary = archive.read(f"{package.stem}/{module}")
    (output / package.with_suffix(Path(module).suffix).name).write_bytes(binary)
shutil.copyfile(package, output / package.name)
print(f"Verified {package.name} and extracted {module}")
