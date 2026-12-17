"""Apply source timestamps before Android zip alignment and signing."""
import datetime
from pathlib import Path
import subprocess
import sys
import zipfile

ROOT = Path(__file__).resolve().parents[1]
MODULE = ROOT / sys.argv[1]
OUTPUT = Path(sys.argv[2])
SOURCE = next((MODULE / "build/outputs/apk/release").glob("*-unsigned.apk"))
times = {}
for line in (ROOT / "tools/skin-times.txt").read_text().splitlines():
    seconds, name = line.split(" ", 1)
    times[name] = int(seconds)

def latest(*paths):
    args = ["git", "log", "-1", "--format=%ct", "HEAD"]
    if paths:
        args += ["--", *(str(p.relative_to(ROOT)) for p in paths)]
    return int(subprocess.check_output(args, cwd=ROOT).strip())

fallback = latest()
native = latest(ROOT / "app/CMakeLists.txt", ROOT / "app/src/main/cpp")
java = latest(MODULE / "src/main/java", MODULE / "build.gradle")
with zipfile.ZipFile(SOURCE) as src, zipfile.ZipFile(OUTPUT, "w") as dst:
    for old in sorted(src.infolist(), key=lambda info: info.filename):
        name = old.filename
        local = MODULE / "src/main" / name
        epoch = times.get(name)
        if epoch is None:
            if local.is_file():
                epoch = latest(local)
            elif name.startswith("lib/"):
                epoch = native
            elif name.endswith(".dex"):
                epoch = java
            else:
                epoch = fallback
        timestamp = datetime.datetime.fromtimestamp(epoch, datetime.timezone.utc).timetuple()[:6]
        info = zipfile.ZipInfo(name, timestamp)
        info.compress_type = old.compress_type
        info.external_attr = 0o100644 << 16
        info.create_system = 3
        dst.writestr(info, src.read(old))
