"""Technical plots from the two shipped meshes and the new MuJoCo result table."""
import csv
import os
from pathlib import Path

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
from matplotlib.patches import Circle, PathPatch
from matplotlib.path import Path as MplPath
import numpy as np
import shapely as sh
import trimesh as tm

root = Path(__file__).resolve().parent
out = Path(os.environ.get("OUTPUT_DIR", root))
ink, gray, red, teal, blue = "#112d48", "#405c72", "#be3426", "#007469", "#2474a9"
plt.rcParams.update({"text.color": ink, "axes.labelcolor": gray, "axes.edgecolor": "#b7ccd8",
                     "xtick.color": gray, "ytick.color": gray, "font.size": 11})


def section(name, normal, pt, axes):
    mesh = tm.load_mesh(root.parent/"n20"/"stl"/(name+".stl"))
    seg = tm.intersections.mesh_plane(mesh, normal, pt)
    pol = sh.build_area(sh.MultiLineString((seg-pt)[:,:,axes].round(6).tolist()))
    assert pol.is_valid and pol.area > 500
    return pol


def fill(ax, polygon, color, edge, lw=1):
    for item in sh.get_parts(sh.orient_polygons(polygon)):
        contours = [MplPath(np.asarray(g.coords)) for g in [item.exterior,*item.interiors]]
        ax.add_patch(PathPatch(MplPath.make_compound_path(*contours),
                               facecolor=color,edgecolor=edge,linewidth=lw))


fig = plt.figure(figsize=(12,5.4))
fig.text(.04,.92,"N20   /   Моторна стійка та канали для стяжок",size=19,weight="bold")
fig.text(.04,.855,"Перерізи STL у міліметрах    •    рама adapter і пластина двох DRV8833    •    N20 v2",color=gray)
a = fig.add_axes([.045,.172,.325,.575])
b = fig.add_axes([.438,.172,.527,.575])
a.set(xlim=(-8.7,8.7), ylim=(-8.7,8.7), aspect="equal", xticks=[-6,-3,0,3,6], yticks=[-4.5,0,4.5])
a.set_title("Стійка мотора",loc="left",weight="bold",color=ink,pad=12)
stand = section("frame-adapter",[1,0,0],[53.5,35,23],[1,2])
fill(a,stand,"#dce8ef",blue)
for y in (-4.5,4.5):
    a.plot([-5.7,5.7],[y,y],color=gray,ls=":",lw=.9)
    a.add_patch(Circle((0,y),.8,fc=teal,ec="white",lw=.7))
a.annotate("",(4.8,4.5),(4.8,-4.5),arrowprops=dict(arrowstyle="<->",color=ink,lw=1.2))
a.text(5.8,0,"9 мм",rotation=90,ha="center",va="center",fontsize=10)
a.text(0,0,"Вал",ha="center",va="center",size=10)
b.set(xlim=(-29,29),ylim=(54,84),aspect="equal",xticks=[-23,-10,0,10,23],yticks=[59,64,69,74,79])
b.set_title("Стяжки під пластиною",loc="left",weight="bold",color=ink,pad=12)
frame = section("frame-adapter",[0,0,1],[0,0,2.5],[0,1])
carrier = section("dual-drv8833-adapter",[0,0,1],[0,0,1.5],[0,1])
fill(b,frame,"#dae6ef","#8097a8")
fill(b,carrier,"none",ink,1.1)
for y in [64,74]:
    for x in [-10,10]:
        strap = sh.box(x-8.5,y-1.25,x+8.5,y+1.25)
        fill(b,strap,"#8bd0c0",teal)
        assert strap.intersection(frame).area < 1e-5
b.text(0,69,"Проміжок між ребрами",va="center",ha="center",fontsize=10)
for ax in (a,b):
    ax.tick_params(length=3)
fig.text(.047,.055,"Отвори M1,6 по вертикалі",size=10.4,color=teal)
fig.text(.437,.055,"Стяжка 2,5 × 1 мм",size=10.4,color=teal)
fig.text(.626,.055,"Канавки завглибшки 1,45 мм",size=10.4,color=teal)
fig.savefig(out/"fit.png",dpi=154)
plt.close(fig)

with (root/"balance.csv").open() as stream:
    rows = list(csv.DictReader(stream))
assert len(rows) == 108
fig = plt.figure(figsize=(11.4,4.85))
fig.text(.042,.9,"Фініші на вигині 25 мм за різної розважки",size=18,weight="bold")
fig.text(.042,.826,"MuJoCo    /    108 заїздів    /    Narrow OFF    /    кожна клітинка показує кількість фінішів з трьох швидкостей",size=10.7,color=gray)
for i,(mu,turns) in enumerate([(.55,0),(.55,1),(.85,0),(.85,1)]):
    ax=fig.add_axes([.084+.23*i,.242,.189,.447])
    ax.set(xlim=(0,3),ylim=(3,0),xticks=[.5,1.5,2.5],xticklabels=["6","15","24"],
           yticks=[.5,1.5,2.5],yticklabels=["300 г","340 г","380 г"] if i==0 else [])
    ax.tick_params(length=0,pad=6)
    ax.set_title(f"μ = {mu:.2f}".replace(".",",")+"   /   Turns "+("ON" if turns else "OFF"),
                 color=ink,fontsize=11,pad=10,weight="bold")
    for edge in ax.spines.values():
        edge.set_visible(False)
    for j,mass in enumerate([300,340,380]):
        for k,x in enumerate([6,15,24]):
            r = [v for v in rows if int(v["mass_g"])==mass and int(v["frame_offset_mm"])==x
                 and float(v["mu"])==mu and int(v["turns"])==turns]
            assert len(r)==3
            count = sum(v["result"]=="finish" for v in r)
            ax.add_patch(plt.Rectangle((k,j),1,1,fc=["#ffd7cd","#f9eaca","#99d8c7",teal][count],ec="white",lw=3))
            ax.text(k+.5,j+.5,str(count),size=16,color=ink if count<3 else "white",weight="bold",ha="center",va="center")
fig.text(.52,.105,"Зміщення центра блока рами вперед від середини колісної бази, мм",ha="center",color=gray)
fig.text(.52,.045,"Ліворуч — повна маса моделі.  μ — коефіцієнт тертя всіх чотирьох коліс.",ha="center",color=gray,fontsize=10)
fig.savefig(out/"balance.png",dpi=154)
