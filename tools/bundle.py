"""Reproducible source and print kits, with only links resolvable inside the kit or online."""
from pathlib import Path
import re
import sys
from zipfile import ZipFile, ZipInfo, ZIP_DEFLATED

origin="https://github.com/andriilyspp2025-cmd/MoseRase/blob/main/"
common=["MyshachiPerehony.scad","Drive.scad"]
pdf="docs/Kreslennia-MoseRase-v3.pdf"


def all_in(folder):
    return [str(p) for p in Path(folder).rglob("*") if p.is_file() and p.suffix in
            (".md",".png",".stl",".ino",".cpp",".h",".pdf")]


def tt(*indices):
    return [str(next(Path("stl").glob("%02d-*.stl"%i))) for i in indices]


def bundle(kit,folder,extras):
    path=Path(kit+".zip" if kit.startswith("Myshachi") else "MoseRase-"+kit+".zip")
    names=set(all_in(folder)+extras)
    if folder!="firmware":
        names.update(common)
    entries={}
    for name in sorted(names):
        p=Path(name)
        content=p.read_bytes()
        if name.endswith(".md"):
            def replace(match):
                ref=match.group(1)
                target=(p.parent/ref).resolve().relative_to(Path.cwd()).as_posix()
                return "]("+ (ref if target in names else origin+target) + ")"
            content=re.sub(r"\]\((\.\./[^)]+)\)",replace,content.decode()).encode()
        entries[name]=content
    entries["README.md"]=("# MoseRase · "+kit+"\n\n[Складання та інструкція]("+folder+
                          "/README.md) · [Перевірки перед запуском]("+origin+"FIXES.md)\n").encode()
    if "--check" in sys.argv:
        with ZipFile(path) as f:
            assert set(f.namelist())==entries.keys(), path
            for name,content in entries.items():
                assert content==f.read(name),(path,name)
    else:
        with ZipFile(path,"w") as archive:
            for name,data in sorted(entries.items()):
                archive.writestr(ZipInfo(name),data,compress_type=ZIP_DEFLATED,compresslevel=9)
    print(path,len(entries))


bundle("ESP32","firmware",["platformio.ini"])
bundle("N20","n20",["N20.scad"]+tt(6))
bundle("Myshachi-perehony-L298-DRV8833","tt-v3",all_in("stl")+all_in("docs"))
bundle("Beltless","beltless",["Beltless.scad",pdf]+tt(2,3,4,5,6,9))
bundle("FanKit","fan-kit",["FanKit.scad",pdf]+tt(*range(2,10)))
bundle("AxleDrive","axle-drive",["AxleDrive.scad"]+tt(3,5,6,9))
bundle("Rigid4WD","rigid-4wd",["Rigid4WD.scad","AxleDrive.scad","axle-drive/stl/03-polychka-18650.stl",
       "axle-drive/stl/05-mufta-TT-5mm.stl"]+tt(3,5,6,9))
