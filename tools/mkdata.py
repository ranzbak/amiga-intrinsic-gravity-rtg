#!/usr/bin/env python3
"""src/data.h from the original demo: its animation curves, and its letters and shapes as outlines.
   mkdata.py DIR   DIR: stl-minus02-intrinic-gravity-v1.13.zip, unpacked"""
import glob, json, math, re, sys
import numpy as np, contourpy
from PIL import Image
Image.MAX_IMAGE_PIXELS = None

root = sys.argv[1]
load = lambda f: json.loads(open(f, encoding='utf-8-sig').read())
ops = [load(f) for f in glob.glob(root + '/Operators/*.mop') + [root + '/config/Home.mop']]
out = ['/* made by tools/mkdata.py from the original demo, CC-BY 2.5, Still 2014 */']

# name in src/scene.c: scene in the original and the start of the curve's id there
curves = {}
def scene(n, s):
    for w in s.split():
        k, i = w.split('=')
        curves[k] = (n, i)
scene('StoryboardWeFollow2', '''in_x=3503 in_y=67b7 in_z=46eb in_tx=ca1a in_ty=e331 in_roll=252c in_space=71fc in_rows=3687 in_sx=4950 in_sy=4fee
  txt_a=0165 txt_b=cde6 txt_c=0ce7 txt_d=e293 ht_rx=3c62 ht_ry=28ed ht_rz=4625
  rt_rot=58c7 rt_scale=202c rt_z=7ef7 rt_y=e071 rt_tess=a754 rt_roll=5e87''')
scene('SquaresToPacmenScene', 'sq_s=f059 sq_rot=c92a sq_w=8767 sq_big=5257 pac_s=4edb pac_rot=c98f pac_arc=7444')
scene('RasterDots', 'rd_s=799f rd_d=d7c3 rd_ga=7e40 rd_gb=b394 rd_blob=5af5 rd_feather=6daf ht_s0x=80c0 ht_s0y=4412')
scene('InvertedIsoCubesPattern', '''iso_z=1fc8 iso_s=5dd6 iso_beat=7c2e iso_wipe=b4ce cu_y=edd4 cu_z=380d tri_bg=1def tri_sx=0bc9 tri_sy=8d58
  tri_cx=8994 node_s=32a7 cube_sx=6e3a cube_sy=5150 cube_dot=4cdd cube_light=298d cube_ry=e29d cube_rx=2976
  tri_s=8cd8 star_s=7ce1 star_z=a552''')
scene('TriangleCircleTest (2)', '''tc_y=f868 tc_s=31e6 tc_spin=fab1 tc_grow=958d tc_arc=45d7 tc_arcspin=43c7 tc_hole=78be tc_ring=513d
  tc_kreis=eeaf tc_trispin=c1ca tc_close=a479''')
scene('WobbleRingsScene', 'wr_amp=dc50 wr_phase=b0ed wr_ca=cd9c wr_cb=1173 wr_cc=1136 wr_bb=c2ef wr_ba=4638 wr_z=4501 wr_rot=49f6')
scene('ZebraToriScene', 'zt_z=c3f5 zt_off=4639 zt_major=cf98 zt_minor=bcde zt_rx=fbc9 zt_ry=435a zt_mix=8c3f zt_tri=120c')
scene('SunFlowRasterScene', 'sf_z=0452 sf_s=6d33 sf_rot=12a9 sf_off=2876 sf_spin=6d80 sf_tri=2500')
scene('ColorExplosionScene (2)', '''ex_blur=c8c5 ex_angle=6537 ex_soft=1daf ex_px=7bb2 ex_py=261a ex_pz=336c ex_tx=c0e1 ex_ty=c096 ex_tz=6fd0 ex_shake=723d
  ex_gamma=2a51 ex_lift=2b01 ex_shift=4dcc ex_width=2e18 ex_spin0=0da3 ex_spin1=a92f ex_phase=bd97 ex_ribspin=5bf2 ex_ribshift=01c6 ex_sin0=d7e0
  ex_pax=5c54 ex_pay=00ff ex_paz=7a41 ex_aax=ed7d ex_aay=5b57 ex_aaz=b62b ex_fax=ca68 ex_fay=6dc5 ex_faz=698f
  ex_pbx=6b72 ex_pby=e97d ex_pbz=b3f3 ex_abx=34a8 ex_aby=f31a ex_abz=c350 ex_fbx=161f ex_fby=d516 ex_fbz=fbcb ex_spa=995d ex_spb=e6b5''')
scene('ColorRingScenes', '''cr_n=3b0b cr_off=180c cr_major=0660 cr_minor=c550 cr_tess=e232 cr_sat=64dd cr_bri=be29 cr_rot=4d2b cr_edge=ff16 cr_glow=23af
  st_z=266f st_sat=19b6 st_bri=c773 st_rot=3e81 st_cut=481c st_sx=1e1c st_sy=b60d st_spin=7246''')
scene('NVInfoScene (8)', 'nv_n=1a70 nv_v=b853 nv_rot=0022 nv_y=2cb5 nv_spin=ac72 nv_text=b57a nv_tx=f057')

f = lambda v: '%.9gf' % v if '.' in '%.9g' % v or 'e' in '%.9g' % v else '%.9g.f' % v
out.append('typedef struct { float u, v, in, out; int type; } Key;     /* slopes; type: 0 holds, 1 a line, 2 a spline to the next key */')
out.append('typedef struct { const Key *k; int n, slope; } Curve;     /* slope: goes on past its ends */')
for k, (n, i) in curves.items():
    d = [o for o in ops if o['Name'] == n][0]
    c = [o for o in d['Operators'] if o['MetaInstanceID'].startswith(i) and o['OperatorProperties']['States']]
    assert len(c) == 1, (k, i, len(c))
    s = c[0]['OperatorProperties']['States'][0]['State']
    t = sorted(((float(u), v) for u, v in s['Table'].items()), key=lambda x: x[0])
    r = []
    for j, (u, v) in enumerate(t):
        nx = t[j + 1][1] if j + 1 < len(t) else v
        ty = 0 if v['OutType'] == 0 else 1 if v['OutType'] == 1 and nx['InType'] == 1 else 2
        r.append('{%s,%s,%s,%s,%d}' % (f(u), f(v['Value']), f(math.tan(v['InTangentAngle'])), f(math.tan(v['OutTangentAngle'])), ty))
    out.append('static const Key k_%s[] = {%s};' % (k, ','.join(r)))
    out.append('static const Curve %s = {k_%s,%d,%d};' % (k, k, len(t), s['PostCurveMapping'] == 2))

# outlines: loops of points, white on the left; a loop ends with a repeat of its first point
def simplify(p, tol):
    if len(p) < 3: return p
    a, b = p[0], p[-1]; d = b - a; q = p - a
    n = np.hypot(*d)
    e = np.abs(d[0] * q[:, 1] - d[1] * q[:, 0]) / n if n > 1e-9 else np.hypot(q[:, 0], q[:, 1])
    i = int(e.argmax())
    return np.vstack([simplify(p[:i + 1], tol)[:-1], simplify(p[i:], tol)]) if e[i] > tol else np.array([a, b])
def trace(a, tol):
    a = np.pad(a.astype(float), 1)
    r = []
    for l in contourpy.contour_generator(z=a).lines(127.5):
        l = l - .5
        h = len(l) // 2
        l = np.vstack([simplify(l[:h + 1], tol)[:-1], simplify(l[h:], tol)])
        if len(l) > 3: r.append(l)
    return r
def text(font, s, spacing=0.):
    x = open(root + '/assets-common/bmfont/%s.fnt' % font).read()
    ch = {int(m['id']): {k: int(v) for k, v in m.items() if k != 'page'} for m in (dict(re.findall(r'(\w+)="(-?\d+)"', l)) for l in re.findall(r'<char (.*?)/>', x))}
    kern = {(int(a), int(b)): int(c) for a, b, c in re.findall(r'<kerning first="(\d+)" second="(\d+)" amount="(-?\d+)"', x)}
    img = np.asarray(Image.open(root + '/assets-common/bmfont/%s_0.png' % font))[:, :, 3]
    cx, loops = 0., []
    for i, c in enumerate(s):
        g = ch[ord(c)]
        a = img[g['y']:g['y'] + g['height'], g['x']:g['x'] + g['width']]
        if a.any() and c != ' ':
            for l in trace(a, 1.2):
                loops.append(np.column_stack([l[:, 0] + cx + g['xoffset'], g['yoffset'] + g['height'] - l[:, 1]]) * .01)
        cx += g['xadvance'] + spacing + (kern.get((ord(c), ord(s[i + 1])), 0) if i + 1 < len(s) else 0)
    return loops
def shape(name, loops, scale):
    n = 0; r = []
    for l in loops:
        r.append('%d' % len(l) + ''.join(',%d,%d' % (round(x * scale), round(y * scale)) for x, y in l)); n += len(l)
    out.append('static const short s_%s[] = {%s,0};      /* %d points, 1/%d */' % (name, ','.join(r), n, scale))
    print(name, len(loops), 'loops', n, 'points')
for name, font, s, sp in (('hoffman', 'maven_black', 'HOFFMAN', 0), ('pixtur', 'maven_black', 'PIXTUR', 0), ('still', 'maven_black', 'STILL', 0),
        ('title', 'maven_black', 'INTRINSIC GRAVITY', 0), ('nv', 'segoe_black', 'NVSCENE', -14.2), ('nv15', 'segoe_light', '2015', -14.2),
        ('color', 'segoe_light', 'THE COLOR OF DEMOSCENE', 0), ('march', 'segoe_light', 'MARCH 17-20 / SAN JOSE / CALIFORNIA', 0), ('url', 'segoe_light', 'nvscene.org', 0),
        ('by', 'segoe_light', 'the original: STILL, 2014', 0), ('by1', 'segoe_light', 'design and programming: pixtur', 0),
        ('by2', 'segoe_light', 'soundtrack: hoffman', 0), ('port', 'segoe_light', 'Amiga port: KLOOT, 2026', 0),
        ('port1', 'segoe_light', 'not by, or endorsed by, the original authors', 0), ('key', 'segoe_light', 'press a key', 0)):
    shape(name, text(font, s, sp), 200)
for name in 'NV':       # the picture is one unit wide, y up, its middle at 0
    a = np.asarray(Image.open(root + '/assets-we-follow/images/%s4k.png' % name))[:, :, 0]
    shape('big' + name, [np.column_stack([l[:, 0] / 4097 - .5, .5 - l[:, 1] / 4097]) for l in trace(a, 1.5)], 30000)
open(sys.argv[2] if len(sys.argv) > 2 else 'src/data.h', 'w').write('\n'.join(out) + '\n')
