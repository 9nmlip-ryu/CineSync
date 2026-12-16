"""Relocate non-system libraries in a macdeployqt bundle before ad hoc signing."""
import os
from pathlib import Path
import shutil
import subprocess
import sys

contents = Path(sys.argv[1]) / "Contents"
libs = contents / "Frameworks"
todo = [contents / "MacOS/CineSync", contents / "MacOS/worker/CineSyncTransfer"]
todo += list(libs.glob("*.dylib"))
todo += list(contents.glob("**/PlugIns/**/*.dylib"))
seen = set()
while todo:
    file = todo.pop()
    if file in seen or not file.is_file() or file.is_symlink():
        continue
    seen.add(file)
    changes = []
    deps = subprocess.check_output(["otool", "-L", file], text=True).splitlines()[1:]
    for line in deps:
        dep = line.strip().split(" (compatibility")[0]
        source = Path(dep)
        if dep.startswith(("/opt/homebrew/", "/usr/local/", "/Users/")) and dep.endswith(".dylib"):
            if source.name == file.name:
                changes += ["-id", "@rpath/" + file.name]
                continue
            local = libs / source.name
            if not local.exists():
                shutil.copyfile(source, local)
                todo.append(local)
            changes += ["-change", dep, "@loader_path/" + os.path.relpath(local, file.parent)]
    if changes:
        file.chmod(0o755)
        subprocess.run(["install_name_tool", *changes, file], check=True)
worker = contents / "MacOS/worker/CineSyncTransfer"
if "@loader_path/../../Frameworks" not in subprocess.check_output(["otool", "-l", worker], text=True):
    subprocess.run(["install_name_tool", "-add_rpath", "@loader_path/../../Frameworks", worker], check=True)
