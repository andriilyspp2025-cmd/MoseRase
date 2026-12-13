"""Replay audit evidence in a temporary directory. No flash, push or source changes."""
import argparse
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import subprocess
import sys
import os
import tempfile
from zipfile import ZipFile

if not __debug__ or os.environ.get("PYTHONOPTIMIZE"):
    sys.exit("Enable Python asserts for the audit.")
base = Path(__file__).resolve().parents[1]
os.chdir(base)
groups = ("packages","cad","host","simulation","build")
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("groups", nargs="*", help=", ".join(groups))
args = parser.parse_args()
if set(args.groups) - set(groups):
    parser.error("Unknown test group")


def run(*command, output=None, cwd=base):
    if output is not None:
        with open(output, "wb") as stream:
            subprocess.run(command, check=True, cwd=cwd, stdout=stream)
    else:
        subprocess.run(command, check=True, cwd=cwd)


def match(actual, expected):
    if Path(actual).read_bytes() != Path(expected).read_bytes():
        raise ValueError(f"Mismatch in {expected}. Check dependency versions and local changes.")
    print("Matched",expected,flush=True)


def reproduce(script):
    expected = "audit/"+script+".csv"
    result = tmp/(script+".csv")
    run(sys.executable, "audit/"+script+".py", output=result)
    match(result, expected)


def check(group):
    print("Running",group,flush=True)
    if group == "packages":
        run(sys.executable, "audit/packages.py")
        run(sys.executable, "tools/bundle.py", "--check")
    elif group == "cad":
        for script in ("fit","assemblies","meshes"):
            reproduce(script)
    elif group == "host":
        for source in ("firmware/tests/control.cpp","audit/host/sketch.cpp"):
            for major in ([2,3] if "sketch" in source else [2]):
                run("g++","-std=c++11","-Wall","-Wextra","-Wpedantic","-O2","-no-pie",
                    "-fsanitize=undefined,address","-fno-sanitize-recover=all",
                    "-DESP_ARDUINO_VERSION_MAJOR="+str(major),"-Iaudit/host",source,"-o",tmp/"test")
                if "sketch" in source:
                    run(tmp/"test",output=tmp/"host.csv")
                    match(tmp/"host.csv","audit/host/observed.csv")
                else:
                    run(tmp/"test")
    elif group == "simulation":
        run("g++","-std=c++17","-O3","-Ifirmware/MoseRase","simulation/run.cpp","-o",tmp/"plane")
        run(tmp/"plane",output=tmp/"results.csv")
        match(tmp/"results.csv","simulation/results.csv")
        for file in ("simulation/mujoco/run.py","simulation/mujoco/robot.xml",
                     "simulation/mujoco/controller.cpp","firmware/MoseRase/Control.h"):
            (tmp/file).parent.mkdir(parents=True,exist_ok=True)
            (tmp/file).write_bytes(Path(file).read_bytes())
        run(sys.executable,tmp/"simulation/mujoco/run.py",output=tmp/"baseline.log")
        for file in ("stock.csv","runs.csv","telemetry.csv"):
            match(tmp/"simulation/mujoco"/file,"simulation/mujoco/"+file)
        for script in ("balance","faults","holdout"):
            reproduce(script)
    elif group == "build":
        release = tmp/"esp32"
        repo = tmp/"source"
        with ZipFile("MoseRase-ESP32.zip") as z:
            for name in z.namelist():
                assert not Path(name).is_absolute() and ".." not in Path(name).parts
                if name.endswith(".md"):
                    continue
                assert Path(name).read_bytes()==z.read(name)
                (release/name).parent.mkdir(parents=True,exist_ok=True)
                (release/name).write_bytes(z.read(name))
        for name in [Path("platformio.ini"),*Path("firmware").rglob("*")]:
            if name.is_file():
                (repo/name).parent.mkdir(parents=True,exist_ok=True)
                (repo/name).write_bytes(name.read_bytes())
        for project in [repo,release]:
            run(sys.executable,"-m","platformio","run","-j","2",cwd=project)
        x,y = [(project/".pio/build/esp32dev/firmware.bin").read_bytes() for project in (repo,release)]
        assert len(x) == len(y) and x[:176]+x[208:-33] == y[:176]+y[208:-33]
        print("Matching application bytes outside ELF hash, checksum and digest",flush=True)
    print("Finished",group,flush=True)


with tempfile.TemporaryDirectory() as folder:
    tmp = Path(folder)
    with ThreadPoolExecutor(max_workers=2) as pool:
        list(pool.map(check, dict.fromkeys(args.groups or groups)))
