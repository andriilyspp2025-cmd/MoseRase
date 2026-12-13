import csv
from pathlib import Path
import matplotlib.pyplot as plt
import numpy as np

root = Path(__file__).resolve().parent
rows = list(csv.DictReader((root / 'telemetry.csv').open()))
def series(case, field):
    return np.array([float(r[field]) for r in rows if r['case'] == case])

fig, axes = plt.subplots(3, 1, figsize=(11, 10), constrained_layout=True)
fig.suptitle('MoseRase  •  MuJoCo  /  ШІМ 153  /  стандартний режим', fontsize=17)
x = np.linspace(0, 2, 500)
y = 70 * (1 - np.cos(np.clip((x-.4)/1.4,0,1)*2*np.pi))
axes[0].fill_between(x, y-12.5, y+12.5, color='#cbd5df', label='Смуга 25 мм')
for case, label, color in [('bend','Сухе покриття','#007d72'),
                            ('slip_LF','Слизько під одним колесом','#c35e00'),
                            ('slip_left','Слизько під лівим бортом','#9a305f')]:
    axes[0].plot(series(case,'x_m'),series(case,'y_m')*1000,label=label,color=color,lw=2)
    axes[1].plot(series(case,'t_s'),series(case,'LF_slip_m_s'),label=label,color=color)
axes[0].set(xlabel='Поздовжнє положення, м',ylabel='Центр шасі, мм',title='Траєкторія на вигині')
axes[0].legend(ncol=2,fontsize=9)
axes[1].set(xlabel='Час, с',ylabel='Різниця швидкостей, м/с',title='Ковзання переднього лівого колеса вздовж шасі')
for case,label,color in [('wall','Лінію видно','#9a305f'),('wall_blind','BFD втратив лінію','#c35e00'),
                         ('wall_switch','Ідеальний кінцевик','#007d72')]:
    with (root / "runs.csv").open() as stream:
        hit = next(float(row["impact_s"]) for row in csv.DictReader(stream)
                   if row["case"] == case and row["pwm"] == "153" and row["narrow"] == "0")
    axes[2].step(1000*(series(case,'t_s')-hit),series(case,'left'),where='post',label=label,color=color,lw=2)
axes[2].axvline(0,ls='--',color='#536173')
axes[2].set(xlim=(-35,250),ylim=(-10,210),xlabel='Час від удару, мс',ylabel='ШІМ лівого борту',title='Команда на мотори після зіткнення')
axes[2].legend(ncol=3,fontsize=9)
for ax in axes:
    ax.spines[['top','right']].set_visible(False)
    ax.grid(alpha=.2)
fig.savefig(root/'report.png',dpi=145)
