"""Probe purchased-part envelopes and fastener paths on actual N20 meshes (millimetres)."""
from pathlib import Path
import csv
import subprocess
import sys
import tempfile

import numpy as np
import trimesh as tm

write = csv.writer(sys.stdout, lineterminator="\n").writerow
write(["part", "probe", "overlap_mm3"])
base = Path("n20/stl")


def solid(path, dz=0):
    m = tm.load_mesh(path).apply_translation([0, 0, dz])
    assert m.is_volume
    return m


def box(x, y, z, w, length, h):
    return tm.creation.box([w, length, h]).apply_translation([x, y, z + h/2])


def bore(x, y, z, d, length, axis=0):
    a = np.array([x, y, z], float)
    b = a.copy()
    b[axis] += length
    return tm.creation.cylinder(d/2, segment=[a, b], sections=48)


def check(name, mesh, label, *items):
    # All items in each test are disjoint. Zero means no positive volume collision.
    v = sum(mesh.intersection(i, engine="manifold").volume for i in items)
    write([name, label, round(abs(v), 4)])
    if label != "TPU": assert abs(v) < 0.001, (name,label,v)


corners = [(s, y) for s in (-1, 1) for y in (-35, 35)]
for name in ["frame-direct", "frame-adapter", "diagonal-trial"]:
    if name == "diagonal-trial":
        with tempfile.TemporaryDirectory() as d:
            out = Path(d)/"trial.stl"
            subprocess.run(["openscad", "--hardwarnings", "--export-format", "binstl", "-o", str(out),
                            "-D", 'part="chassis"', "-D", "removable=true", "-D", "motor_pitch_y=6",
                            "N20.scad"], stderr=subprocess.PIPE, check=True)
            frame = solid(out, 7)
    else:
        frame = solid(base/(name+".stl"), 7)
    for offset in ([3] if name == "diagonal-trial" else [0]):
        check(name, frame, "8xM1.6_offset_" + str(offset),
              *(bore(52*s, y+t*offset, 30+4.5*t, 1.6, 3*s) for s, y in corners for t in (-1, 1)))
    check(name, frame, "4x3.9_boss", *(bore(52*s, y, 30, 3.9, .6*s) for s, y in corners))
    check(name, frame, "4xN20", *(box(39*s, y, 24, 26, 10, 12) for s, y in corners))
    check(name, frame, "tray", box(0, 0, 10, 43, 76, 20))
    check(name, frame, "ESP-board", box(39, 0, 12, 28, 55, 1.6))
    check(name, frame, "left-boards", box(-39,13,10,15,21,6), box(-39,-13,10,18,22,6))
    for shift in (-4, 0, 4):
        check(name, frame, "BFD_128x15_shift_" + str(shift), box(0,108.7+shift,9.35,128,15,1.6))
        check(name, frame, "BFD_2xM3_shift_" + str(shift),
              *(bore(s*37,104+shift,7,3,15,2) for s in (-1,1)))
    if name == "frame-adapter":
        check(name, frame, "DRV-adapter", solid(base/"dual-drv8833-adapter.stl", 10))
        check(name, frame, "L298-adapter", solid(base/"l298-adapter.stl", 10))
        for y in (64, 74):
            check(name, frame, "2xDRV_strap_2.5x1_y" + str(y),
                  *(box(s*10,y,9,17,2.5,1) for s in (-1,1)))
        check(name, frame, "2xM3", *(bore(s*23,69,6,3,8,2) for s in (-1,1)))
# Wheel local x points along the socket flat normal, z is inward.
wheel = solid(base/"wheel-N20.stl")
check("wheel",wheel,"TPU",solid("stl/06-shyna-TPU.stl"))
check("wheel",wheel,"hex_key_radial_D2",bore(9,0,8.05,2,23))
check("wheel",wheel,"grub_screw_M3x8",bore(1,0,8.05,3,8))
check("wheel",wheel,"D3_2.5",bore(0,0,6.13,3,5.37,2).difference(box(3,0,6,4,6,6)))

# 1.6 mm tall heads in 0.8 mm counterbores, spindle-to-inner-face distance 5.4 mm.
check("wheel",wheel,"M1.6_heads",*(bore(0,t*4.5,10.8,3.2,1.6,2) for t in [-1,1]))
for name,z in [("frame-direct",13.5), ("frame-adapter",15.9)]:
    frame = solid(base/(name+".stl"), 7)
    check(name,frame,"L298_board_envelope",box(0,69,z,42.5,48.5,1.6))
