"""Inject individual BFD faults after 500 ms, without editing the controller or scene."""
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


class Proxy:
    def __init__(self, lib, mode, bit):
        self.lib, self.mode, self.bit = lib, mode, bit

    def resetController(self, *args):
        self.tick = 0
        self.history = []
        self.lib.resetController(*args)

    def stepController(self, mask, *args):
        self.history.append(mask)
        if self.tick >= 100:
            if self.mode == "on":
                mask |= 1 << self.bit
            elif self.mode == "off":
                mask &= ~(1 << self.bit)
            elif self.mode == "delay":
                mask = self.history[-1-self.bit]
            elif self.mode == "sparse":
                mask = 4 if (self.tick - 100) % 35 == 34 else 0
        self.tick += 1
        return self.lib.stepController(mask, *args)


with tempfile.TemporaryDirectory() as temp:
    lib = Path(temp)/"controller.so"
    subprocess.run(["g++", "-std=c++11", "-shared", "-fPIC", "-O2", str(SOURCE/"controller.cpp"),
                    "-o", str(lib)], check=True)
    native = ct.CDLL(str(lib))
    writer = csv.writer(sys.stdout, lineterminator="\n")
    writer.writerow("case,pwm,turns,fault,bit_or_delay_ticks,result,end_s,peak_mm,stop_s,end_x_m".split(","))
    variants = [("none",0), ("delay",2), ("delay",5), ("sparse",0)]
    variants.extend(product(["off","on"], range(5)))
    for case, pwm, turns in product(["straight","bend"], [108,153,202], [0,1]):
        for mode, bit in variants:
            proxy = Proxy(native, mode, bit)
            row = experiment.run(proxy, case, pwm, False, None, turns)
            writer.writerow([case,pwm,turns,mode,bit,*row[3:6],row[8],row[10]])
        sys.stdout.flush()
