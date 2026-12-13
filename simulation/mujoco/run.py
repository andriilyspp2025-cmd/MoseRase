"""MuJoCo contact and sensor fault experiments. Run with Python 3 and g++."""
import csv
import ctypes as ct
from math import cos, sin, pi, hypot
from pathlib import Path
import subprocess
import tempfile

import mujoco as mj
import numpy as np

ROOT = Path(__file__).resolve().parent
SCENARIOS = ("straight", "bend", "slip_LF", "slip_left", "weak_LF", "dead_LF",
             "gap_25mm", "blind", "all_on", "stuck_center", "wall", "wall_blind",
             "wall_switch", "narrow_bend")


def stripe(x, bend):
    phase = min(max(x - .4, 0), 1.4) * 2*pi/1.4
    return bend * (1 - cos(phase)), bend * 2*pi/1.4 * sin(phase)


def run(controller, case, pwm, narrow, trace, tight=False):
    wall = case.startswith("wall")
    xml = (ROOT / "robot.xml").read_text()
    if wall:
        xml = xml.replace('pos="5 0 .06"', 'pos=".81 0 .06"')
    model = mj.MjModel.from_xml_string(xml)
    data = mj.MjData(model)
    mj.mj_forward(model, data)
    controller.resetController(narrow, tight)
    left, right = ct.c_int(), ct.c_int()
    bend = .07 if case in ("bend", "stuck_center", "narrow_bend", "slip_LF", "slip_left") else 0
    width = .016 if case == "narrow_bend" else .025
    wall_id = model.geom("wall").id
    wheels = [model.geom(name) for name in ("LF", "LR")]
    grip = [float(w.friction[0]) for w in wheels]
    drive = np.ones(4)
    event = stop = impact = None
    peak = slip = powered = 0
    result = "timeout"
    for tick in range(1400):
        t = tick * .005
        # mj_step integrates qpos after computing sites. Refresh before reading BFD.
        mj.mj_forward(model, data)
        x, y = data.qpos[:2]
        if x >= .35 and event is None:
            event = t
        fault = event is not None
        if case.startswith("slip"):
            for i in range(2 if case == "slip_left" else 1):
                wx = data.geom_xpos[wheels[i].id, 0]
                wheels[i].friction[0] = .055 if .35 <= wx <= .72 else grip[i]
        if fault and case in ("weak_LF", "dead_LF"):
            drive[0] = .5 if case == "weak_LF" else 0
        mask = 0
        for i, (sx, sy, sz) in enumerate(data.site_xpos):
            line, slope = stripe(sx, bend)
            if case == "gap_25mm" and .57 <= sx <= .595:
                continue
            if 0 < sz < .008 and abs(sy-line)/hypot(1, slope) <= width/2 + .002:
                mask |= 1 << i
        if fault and case in ("blind", "all_on", "stuck_center"):
            mask = {"blind": 0, "all_on": 31, "stuck_center": 4}[case]
        if impact is not None and case == "wall_blind":
            mask = 0
        if stop is None:
            lost = controller.stepController(mask, pwm, ct.byref(left), ct.byref(right))
            if lost or (case == "wall_switch" and impact is not None):
                stop = t
                result = "line_stop" if lost else "switch_stop"
                left.value = right.value = 0
        duty = np.repeat([left.value, right.value], 2) / 255 * drive
        local, slope = stripe(x, bend)
        error = abs(y - local) / hypot(1, slope)
        peak = max(peak, error)
        speed = data.qvel[0] * data.xmat[1,0] + data.qvel[1] * data.xmat[1,3]
        slip_lf = .03 * data.qvel[6] - (speed - .0624 * data.qvel[5])
        if .35 <= data.geom_xpos[wheels[0].id, 0] <= .72:
            slip = max(slip, abs(slip_lf))
        if trace is not None:
            trace.writerow([case, round(t, 3), round(x,5), round(y,5), mask,
                            left.value, right.value, round(speed,4), round(slip_lf,4),
                            int(impact is not None)])
        for _ in range(5):
            # Approximate DC torque-speed line, freewheel for zero command.
            torque = .022 * (duty - data.qvel[6:] / (500 * 2*pi/60))
            data.qfrc_applied[6:] = np.where(duty == 0, 0, np.clip(torque, -.022, .022))
            mj.mj_step(model, data)
            if wall and impact is None and wall_id in data.contact.geom:
                impact = data.time
            if impact is not None and data.time > impact and duty.any():
                powered += 1
        if stop is not None and t-stop >= .5:
            break
        if impact is not None and stop is None and t-impact >= 1:
            result = "pushing"
            break
        if stop is None and error > .08:
            result = "off"
            break
        if x >= 2 and stop is None:
            result = "finish"
            break
    return [case, pwm, int(narrow), result, round(data.time,3), round(peak*1000,2),
            round(slip,3), round(impact,4) if impact is not None else "",
            round(stop,3) if stop is not None else "", powered, round(data.qpos[0],4)]


def main():
    with tempfile.TemporaryDirectory() as tmp, (ROOT/"runs.csv").open("w") as out, \
            (ROOT/"telemetry.csv").open("w") as details:
        lib = Path(tmp)/"control.so"
        subprocess.run(["g++", "-std=c++11", "-shared", "-fPIC", "-O2",
                        str(ROOT/"controller.cpp"), "-o", str(lib)], check=True)
        controller = ct.CDLL(str(lib))
        writer, trace = csv.writer(out, lineterminator="\n"), csv.writer(details, lineterminator="\n")
        writer.writerow("case,pwm,narrow,result,end_s,peak_mm,LF_slip_peak_m_s,impact_s,stop_s,powered_after_hit_ms,end_x_m".split(","))
        trace.writerow("case,t_s,x_m,y_m,BFD_mask,left,right,speed_m_s,LF_slip_m_s,hit".split(","))
        with (ROOT/"stock.csv").open("w") as stock:
            comparison = csv.writer(stock, lineterminator="\n")
            comparison.writerow("case,pwm,turns,result,end_s,peak_mm,LF_slip_peak_m_s,impact_s,stop_s,powered_after_hit_ms,end_x_m".split(","))
            for case in SCENARIOS:
                if case == "wall_switch":
                    continue
                for pwm in (108, 153, 202):
                    for tight in (False, True):
                        row = run(controller, case, pwm, False, None, tight)
                        row[2] = int(tight)
                        comparison.writerow(row)
        for case in SCENARIOS:
            for pwm in (108, 153, 202):
                for narrow in (False, True):
                    row = run(controller, case, pwm, narrow, trace if pwm == 153 and not narrow else None)
                    writer.writerow(row)
                    if pwm == 153 and not narrow:
                        print(row, flush=True)


if __name__ == "__main__":
    main()
