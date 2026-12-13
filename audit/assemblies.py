"""Intersect exported solids and reference envelopes. All dimensions in mm."""
import csv
from functools import lru_cache
from pathlib import Path
import subprocess
import sys
import tempfile

import numpy as np
import trimesh as tm

out = csv.writer(sys.stdout, lineterminator="\n").writerow
out(["assembly", "first", "second", "overlap_mm3", "xmin", "ymin", "zmin", "xmax", "ymax", "zmax"])
cache = tempfile.TemporaryDirectory()
folder = Path(cache.name)
uses = "".join(f"use <{Path(f+'.scad').resolve()}>\n"
               for f in ("MyshachiPerehony", "Drive", "AxleDrive", "FanKit"))


def load(file):
    obj = tm.load_mesh(file)
    assert obj.is_volume, file
    return obj


@lru_cache(None)
def ref(code):
    scad = folder / f"part{ref.cache_info().misses}.scad"
    scad.write_text(uses + "$fn=48;\n" + code)
    stl = scad.with_suffix(".stl")
    result = subprocess.run(["openscad", "--hardwarnings", "--export-format", "binstl", "-o",
                             str(stl), str(scad)], capture_output=True)
    if result.returncode:
        raise ValueError(code, result.stderr.decode())
    return load(stl)


def place(mesh, y=0, z=0, angle=0):
    m = mesh.copy().apply_translation([0,y,z])
    return m.apply_transform(tm.transformations.rotation_matrix(np.deg2rad(angle), [0,0,1]))


def part(directory, pattern, z=0):
    files = list((Path(directory)/"stl").glob(pattern+"*.stl"))
    assert len(files) == 1
    return place(load(files[0]), z=z)


def compare(assembly, a, b, x, y):
    v = x.intersection(y, engine="manifold")
    volume = abs(v.volume)
    bounds = v.bounds.flatten().round(3) if volume > .0001 else [""]*6
    out([assembly,a,b,round(volume,4),*bounds])
    sys.stdout.flush()


for name, height in [("direct",13.5), ("adapter",15.9)]:
    f = part("n20","frame-"+name,7)
    for extra in (0,1):
        board = place(ref("driver_reference(true);"),-41,height+extra-21.35)
        compare("N20-"+name,"frame","L298+"+str(extra),f,board)

front, rear = part("axle-drive","01",7), part("axle-drive","02",7)
bat, controls = part("axle-drive","03",43), part("axle-drive","04",43)
rigid, bogie = part("rigid-4wd","chassis",7), part("rigid-4wd","bogie",7)
coupler = ref("outward(1,10.1,0,30) coupler();")
servo = ref("box(12.5,23,15,36,-36,11.7,1);")
for name, mesh in [("AxleDrive",rear), ("Rigid4WD",place(rigid,angle=180).apply_translation([0,-48,0]))]:
    compare(name,"rear","coupler",mesh,coupler)
    compare(name,"rear","servo_case",mesh,servo)
    compare(name,"rear","battery_plate",mesh,bat)
    compare(name,"rear","battery",mesh,place(ref("battery_reference();"),-19,36))
compare("AxleDrive","front","controls_plate",front,controls)
compare("AxleDrive","front","coupler",front,coupler)
compare("Rigid4WD","bogie","coupler",bogie,coupler)
for angle in (-22,-11,0,11,22):
    compare("AxleDrive","rear","front_"+str(angle),place(rear,48,0,180),place(front,48,0,angle))
    compare("Rigid4WD","chassis","bogie_"+str(angle),rigid,place(bogie,48,0,angle))

nose = part(".","02",15.65)
motor = ref("for(s=[-1,1]) motor_reference(s);")
sensor = ref("sensor_reference();")
for name, mesh in [("TT",part(".","01",7)), ("Beltless",part("beltless","01",7)),
                   ("FanKit",part("fan-kit","01",7))]:
    for component, solid in [("nose",nose), ("TT",motor), ("BFD",sensor),
                             ("ESP_UBEC",ref("controller_reference(true);")),
                             ("ESP_UBEC_extra",ref("controller_reference(false);")),
                             ("carriers",ref("for(s=[-1,1]) rear_carrier_reference(s);"))]:
        compare(name,"frame",component,mesh,solid)
    if name != "FanKit":
        compare(name,"frame","battery",mesh,ref("battery_reference();"))
    else:
        deck = part("fan-kit","02",25.2)
        for x,y in [(34,-20.5),(35.8,80.55)]:
            bore = tm.creation.cylinder(1.5,segment=[[x,y,18.3],[x,y,30]],sections=48)
            compare("FanKit","frame","tray_screw_"+str(y),mesh,bore)
            compare("FanKit","deck","tray_screw_"+str(y),deck,bore)
        compare(name,"frame","deck",mesh,deck)
        compare(name,"deck","TT",deck,motor)
        compare(name,"deck","belts",deck,ref("for(s=[-1,1]) belt_reference(s);"))
        for qty in [1,2]:
            fan = ref("fan_reference(24,1);" if qty==1 else "fan_reference(-2,1);fan_reference(50,-1);")
            compare(name,"frame","fans"+str(qty),mesh,fan)
            compare(name,"deck","fans"+str(qty),deck,fan)
    if name!="Beltless":
        compare(name,"frame","belts",mesh,ref("for(s=[-1,1]) belt_reference(s);"))
compare("TT-common","nose","TT",nose,motor)
compare("TT-common","BFD","TT",sensor,motor)
compare("TT-common","L298","TT",ref("driver_reference(true);"),motor)
compare("TT-common","ESP_UBEC","TT",ref("controller_reference(true);"),motor)
compare("TT-common","ESP_UBEC","carriers",ref("controller_reference(true);"),
        ref("for(s=[-1,1]) rear_carrier_reference(s);"))
compare("TT-common","ESP_UBEC_extra","belts",ref("controller_reference(false);"),
        ref("for(s=[-1,1]) belt_reference(s);"))

# Sweep the two wheel envelopes for interference with the rear pair and the fixed frame.
tires = ref("for(s=[-1,1]) inward(s,62.3,0,30) cylinder(d=60,h=10,$fn=120);")
for angle in (-22,-11,0,11,22):
    forward = place(tires,48,angle=angle)
    compare("AxleDrive+Rigid","rear_tires","front_tires_"+str(angle),place(tires,48,angle=180),forward)
    compare("Rigid4WD","chassis","front_tires_"+str(angle),rigid,forward)
    compare("Rigid4WD","battery_plate","front_tires_"+str(angle),place(bat,48,angle=180),forward)
# BFD screw geometry in the articulated front axle. Check the entire underside to the upper face.
screws = ref("for(s=[-1,1]) translate([s*37,62,8]) cylinder(d=3,h=13);")
compare("AxleDrive","front","BFD_screws",front,screws)
compare("AxleDrive","front","BFD",front,place(sensor,-42))
# Check the swing-arm pivot through hole and four fasteners on the TT nose.
pivot = tm.creation.cylinder(2.5,segment=[[0,0,5.5],[0,0,19]],sections=48)
compare("Rigid4WD","chassis","pivot",rigid,pivot)
bolts = ref("for(s=[-1,1],y=[80,95]) translate([s*24,y,5]) cylinder(d=3,h=16);")
compare("TT","frame","nose_M3",part(".","01",7),bolts)
compare("TT","nose","nose_M3",nose,bolts)
compare("N20","gauge","shaft",part("n20","shaft-gauge"),ref("linear_extrude(height=4) intersection(){circle(d=3);translate([-2,-2]) square([3,4]);}"))
