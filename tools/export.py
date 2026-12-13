"""Re-export selected chassis families. Run from repository root."""
from pathlib import Path
from concurrent.futures import ThreadPoolExecutor
import subprocess
import sys
import tempfile

sys.dont_write_bytecode = True
sys.path.insert(0, "audit")
from meshes import mesh, print_jobs


def export(job):
    path, model, options = job
    with tempfile.TemporaryDirectory() as tmp:
        out = Path(tmp)/path.name
        proc = subprocess.run(["openscad","--hardwarnings","--export-format","binstl",
                               *options, "-o",str(out),model], capture_output=True)
        if proc.returncode:
            raise RuntimeError(proc.stderr.decode())
        try:
            points, volume, count = mesh(out)
        except AssertionError:
            raise RuntimeError(str(path) + "\n" + proc.stderr.decode())
        if path.exists():
            old, old_volume, old_count = mesh(path)
            if (count == old_count and points.shape == old.shape and
                    (points == old).all() and abs(old_volume-volume)<1e-7):
                return
        path.write_bytes(out.read_bytes())
        print(path, round(volume,4), flush=True)


if __name__ == "__main__":
    groups=set(sys.argv[1:])
    jobs=list(print_jobs())
    assert groups <= {Path(job[1]).stem for job in jobs}
    with ThreadPoolExecutor(max_workers=2) as workers:
        list(workers.map(export, [job for job in jobs if not groups or Path(job[1]).stem in groups]))
