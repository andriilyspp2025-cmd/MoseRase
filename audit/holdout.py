"""New parameter combinations for the frozen controller. No writes to simulation/."""
import csv
import ctypes as ct
from itertools import product
from math import cos, sin, pi
from pathlib import Path
import subprocess
import sys
import tempfile

sys.dont_write_bytecode = True
SOURCE = Path("simulation/mujoco").resolve()
sys.path.insert(0, str(SOURCE))
import run as experiment

# (length in metres, amplitude in metres). Peak offset = twice amplitude.
shapes = [(1.25, .052), (1.05, .065)]
nominal = (SOURCE / "robot.xml").read_text()
heavy = nominal.replace('pos=".024 0 -.017" mass=".125"', 'pos=".006 0 -.017" mass=".205"')
assert nominal != heavy
models = {
    "base": nominal,
    "mu055": nominal.replace('friction="0.85 ', 'friction="0.55 '),
    "mass380": heavy,
    "offset4": nominal.replace('pos="0 0 .0301"', 'pos="0 .004 .0301"'),
}
assert len(set(models.values())) == len(models)


def bend_function(length, amplitude, sign):
    def stripe(x, _):
        phase = max(0, min(1, (x - .4) / length)) * 2*pi
        return sign*amplitude*(1-cos(phase)), sign*amplitude*2*pi/length*sin(phase)
    return stripe


with tempfile.TemporaryDirectory() as temp:
    experiment.ROOT = Path(temp)
    lib = Path(temp) / "controller.so"
    subprocess.run(["g++", "-std=c++11", "-shared", "-fPIC", "-O2", str(SOURCE/"controller.cpp"),
                    "-o", str(lib)], check=True)
    controller = ct.CDLL(str(lib))
    writer = csv.writer(sys.stdout, lineterminator="\n")
    writer.writerow("model,length_mm,amplitude_mm,sign,width_mm,pwm,narrow,turns,result,end_s,peak_mm".split(","))
    for name, xml in models.items():
        (Path(temp)/"robot.xml").write_text(xml)
        for (length, amplitude), sign in product(shapes, [-1, 1]):
            experiment.stripe = bend_function(length, amplitude, sign)
            for width, pwm, narrow, turns in product([16,25], [108,153,202], [0,1], [0,1]):
                case = "narrow_bend" if width == 16 else "bend"
                row = experiment.run(controller, case, pwm, narrow, None, turns)
                writer.writerow([name, round(length*1000), round(amplitude*1000), sign, width, pwm,
                                 narrow, turns, *row[3:6]])
            sys.stdout.flush()
