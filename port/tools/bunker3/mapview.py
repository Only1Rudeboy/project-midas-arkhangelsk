"""Top-down survey map of stock Bunker 2 (stan floors coloured by floor Y, room ids, portals, doors, pads)."""
import json, sys, numpy as np
import matplotlib; matplotlib.use('Agg')
import matplotlib.pyplot as plt
D = json.load(open('data_sevb.json')); S = json.load(open('survey_sevb.json'))
def draw(ax, xl, zl, fs=8, skip=(68,)):
    cm = plt.get_cmap('viridis')
    for t in D['tiles']:
        if t['room'] in skip: continue
        y = np.mean([p[1] for p in t['pts']])
        ax.fill([p[0] for p in t['pts']], [p[2] for p in t['pts']], color=cm((y+250)/600), ec='#00000040', lw=0.2)
    for r, v in S['rooms'].items():
        if 'aabb' not in v or int(r) in skip: continue
        a, b = v['aabb']
        ax.add_patch(plt.Rectangle((a[0], a[2]), b[0]-a[0], b[2]-a[2], fill=False, ec='#ffffff60', lw=0.6))
        ax.text((a[0]+b[0])/2, (a[2]+b[2])/2, '%s\n%d..%d' % (r, a[1], b[1]), color='w', fontsize=fs, ha='center', va='center', weight='bold')
    for p in D['portals']:
        P = np.array(p['pts']); ax.plot(P[:, 0], P[:, 2], color='#ff4040', lw=2)
    for i, p in enumerate(D['pads']): ax.plot(p['pos'][0], p['pos'][2], '.', color='#ffd000', ms=2)
    ax.set_xlim(*xl); ax.set_ylim(*zl); ax.set_aspect('equal'); ax.grid(alpha=0.15)
if __name__ == '__main__':
    fig, ax = plt.subplots(figsize=(16, 20)); fig.patch.set_facecolor('#15171c'); ax.set_facecolor('#15171c')
    draw(ax, (-2300, 1100), (-1450, 2900))
    ax.tick_params(colors='#aaa')
    ax.set_title('Bunker 2 stock (bg_sevb): stan floors (colour = floor Y), room AABB + Y range, portals red, pads yellow. X right, Z up', color='w')
    fig.savefig(sys.argv[1] if len(sys.argv) > 1 else '/workspace/ge/bunker3/survey_map_raw.png', dpi=60, bbox_inches='tight', facecolor=fig.get_facecolor())
