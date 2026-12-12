"""Vary chassis mass and mass location separately on the stock 25 mm bend."""
import csv
import ctypes as ct
from itertools import product
from pathlib import Path
import subprocess
import sys
import tempfile

sys.dont_write_bytecode = True
SOURCE = Path("simulation/mujoco").resolve()
sys.path.insert(0, str(SOURCE))
import run as experiment
import mujoco as mj
import numpy as np


def geometry(xml):
    model = mj.MjModel.from_xml_string(xml)
    data = mj.MjData(model)
    for _ in range(600):
        mj.mj_step(model, data)
    forces = np.zeros(6)
    load = 0.
    for i, contact in enumerate(data.contact):
        mj.mj_contactForce(model, data, i, forces)
        if any(model.geom(int(g)).name in ("LF","RF") for g in contact.geom):
            load += forces[0]
    mass = model.body_mass.sum()
    return [round(mass*1000), round(data.subtree_com[0,0]*1000,2),
            round(data.subtree_com[0,2]*1000,2), round(100*load/(9.81*mass),1),
            round(1000*data.site_xpos[:,2].min(),3)]


with tempfile.TemporaryDirectory() as temp:
    experiment.ROOT = Path(temp)
    lib = Path(temp)/"controller.so"
    subprocess.run(["g++", "-std=c++11", "-shared", "-fPIC", "-O2", str(SOURCE/"controller.cpp"),
                    "-o", str(lib)], check=True)
    native = ct.CDLL(str(lib))
    nominal = (SOURCE/"robot.xml").read_text()
    writer = csv.writer(sys.stdout, lineterminator="\n")
    writer.writerow(("mass_g,com_forward_mm,com_height_mm,front_load_pct,bfd_min_mm,frame_offset_mm,"
                     "mu,pwm,turns,result,end_s,peak_mm").split(","))
    for frame_mass, x, mu in product([.125,.165,.205], [.006,.015,.024], [.55,.85]):
        xml = nominal.replace('pos=".024 0 -.017" mass=".125"',
                              f'pos="{x} 0 -.017" mass="{frame_mass}"')
        xml = xml.replace('friction="0.85 ', f'friction="{mu} ')
        (Path(temp)/"robot.xml").write_text(xml)
        params = geometry(xml)
        for pwm, turns in product([108,153,202], [0,1]):
            row = experiment.run(native, "bend", pwm, False, None, turns)
            writer.writerow([*params,round(x*1000),mu,pwm,turns,*row[3:6]])
        sys.stdout.flush()
