"""Run from the repository root with Python 3, numpy and OpenSCAD 2021.01."""
from concurrent.futures import ThreadPoolExecutor
import csv
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

import numpy as np

# Deployment file names follow the numbered print lists for each family.
def print_jobs():
    parts = [
        ("stl", "MyshachiPerehony", "part",
         "chassis nose rear_carrier wheel_tt wheel_5mm tire_tpu pulley_tt pulley_5mm drive_fit_gauge"),
        ("beltless/stl", "Beltless", "beltless_part", "chassis"),
        ("axle-drive/stl", "AxleDrive", "axle_part", "front rear battery_plate controls_plate coupler"),
        ("rigid-4wd/stl", "Rigid4WD", "part", "bogie chassis"),
        ("fan-kit/stl", "FanKit", "fan_part", "chassis battery_deck pan pan"),
        ("n20/stl", "N20", "part", "adapter chassis chassis adapter mount_gauge gauge wheel"),
    ]
    for directory, model, selector, settings in parts:
        paths = set(Path(directory).glob("*.stl"))
        if model == "N20":
            paths.add(Path(directory)/"mount-gauge.stl")
        paths = sorted(paths)
        assert len(paths) == len(settings.split())
        for path, part in zip(paths, settings.split()):
            options = ["-D", f'{selector}="{part}"']
            if path.name == "frame-adapter.stl":
                options += ["-D", "removable=true"]
            if path.name == "dual-drv8833-adapter.stl":
                options += ["-D", 'driver="dual_DRV8833"']
            if "2x5015" in path.name:
                options += ["-D", "fan_count=2"]
            yield path, model + ".scad", options


def mesh(path):
    data = path.read_bytes()
    count = struct.unpack_from("<I", data, 80)[0]
    assert len(data) == 84 + 50 * count
    faces = np.ndarray((count, 3, 3), "<f4", data, 96, (50, 12, 4)).astype(float)
    points, inverse = np.unique(faces.reshape(-1, 3), axis=0, return_inverse=True)
    indexes = inverse.reshape(-1, 3)
    edges = np.vstack([indexes[:, [i, (i + 1) % 3]] for i in range(3)])
    pairs, incidence = np.unique(np.sort(edges, axis=1), axis=0, return_counts=True)
    assert np.isfinite(points).all() and len(np.unique(edges, axis=0)) == len(edges)
    assert (incidence == 2).all()
    neighbors = [[] for _ in points]
    for a, b in pairs:
        neighbors[a].append(b)
        neighbors[b].append(a)
    pending, visited = [0], {0}
    while pending:
        for other in neighbors[pending.pop()]:
            if other not in visited:
                visited.add(other)
                pending.append(other)
    assert len(visited) == len(points)
    a, b, c = faces.transpose(1, 0, 2)
    assert np.min(np.linalg.norm(np.cross(b-a, c-a), axis=1)) > 0
    volume = np.einsum("ij,ij->", a, np.cross(b, c)) / 6000
    assert volume > 0 and abs(points[:, 2].min()) < 1e-4
    return points, volume, count


def check(job):
    path, model, options = job
    points, volume, count = mesh(path)
    with tempfile.TemporaryDirectory() as folder:
        out = Path(folder) / path.name
        subprocess.run(["openscad", "--hardwarnings", "--export-format", "binstl",
                        *options, "-o", str(out), model], check=True, stdout=subprocess.DEVNULL,
                       stderr=subprocess.PIPE)
        rebuilt, new_volume, new_count = mesh(out)
    return [path, count, *np.ptp(points, axis=0).round(3), round(volume, 5),
            np.array_equal(points, rebuilt), count == new_count, round(new_volume-volume, 7) or 0.0]


if __name__ == "__main__":
    writer = csv.writer(sys.stdout, lineterminator="\n")
    writer.writerow(["file", "triangles", "x_mm", "y_mm", "z_mm", "volume_cm3",
                     "same_vertices", "same_count", "delta_cm3"])
    with ThreadPoolExecutor(max_workers=2) as workers:
        for result in workers.map(check, print_jobs()):
            writer.writerow(result)
            sys.stdout.flush()
