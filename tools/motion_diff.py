#!/usr/bin/env python3
"""How restless is a picture in motion? Reads frames written by d3_showcase --headless x.png --seq DIR ...

Every pixel is followed back into the frame before through the surface it shows (glass: its front face) and compared with
the smallest and largest value of the 5x5 pixels around that place. What lies outside this range is change that motion
does not explain: flicker, popping, crawling noise. What a glass shows does not move with its front face, which is what
the 5x5 pixels are for; keep the motion below about 3 pixels a frame. Numbers are steps of 255 of the final picture.

  tools/motion_diff.py DIR [--sheet out.png] [--crop x,y,w,h] [--worst]
"""
import argparse, glob, os
import numpy as np


def load(base):
    with open(base + '.txt') as f:
        rows = [l.split() for l in f]
    pw, ph, rw, rh = map(int, rows[0])
    vp = np.array(rows[1:5], dtype=np.float64)
    c = np.fromfile(base + '.rgba', np.uint8).reshape(ph, pw, 4)[..., :3].astype(np.float32)
    d = np.fromfile(base + '.depth', np.float32).reshape(2, rh, rw)
    if (rw, rh) != (pw, ph):
        d = d[:, np.arange(ph) * rh // ph][:, :, np.arange(pw) * rw // pw]  # rendered smaller than shown
    return c, d[0], d[1], vp


def around(a, r, f):  # f = np.minimum / np.maximum over (2r+1)^2 pixels
    out = a
    for ax in (0, 1):
        pad = [(0, 0)] * a.ndim
        pad[ax] = (r, r)
        p = np.pad(out, pad, mode='edge')
        n = a.shape[ax]
        acc = None
        for k in range(2 * r + 1):
            s = np.take(p, range(k, k + n), axis=ax)
            acc = s if acc is None else f(acc, s)
        out = acc
    return out


def compare(cur, prev):
    c, od, gd, vp = cur
    pc, pod, pgd, pvp = prev
    h, w = od.shape
    z = np.maximum(od, gd)
    y, x = np.mgrid[0:h, 0:w].astype(np.float64)
    ndc = np.stack([(x + 0.5) / w * 2 - 1, (y + 0.5) / h * 2 - 1, np.maximum(z, 1e-6), np.ones_like(x)], -1)
    wp = ndc @ np.linalg.inv(vp).T
    q = wp @ pvp.T
    px = (q[..., 0] / q[..., 3] * 0.5 + 0.5) * w - 0.5
    py = (q[..., 1] / q[..., 3] * 0.5 + 0.5) * h - 0.5
    ix, iy = np.rint(px).astype(int), np.rint(py).astype(int)
    ok = (ix >= 2) & (iy >= 2) & (ix < w - 2) & (iy < h - 2) & (q[..., 3] > 0)
    ix, iy = np.clip(ix, 0, w - 1), np.clip(iy, 0, h - 1)
    pz = np.maximum(pod, pgd)
    want = q[..., 2] / q[..., 3]
    ok &= np.abs(pz[iy, ix] - want) <= 0.03 * np.maximum(want, 1e-4)  # hidden before: nothing to compare with
    lo, hi = around(pc, 2, np.minimum)[iy, ix], around(pc, 2, np.maximum)[iy, ix]
    out = np.maximum(np.maximum(c - hi, lo - c), 0).max(-1)
    out[~ok] = 0
    diff = np.abs(c - pc[iy, ix]).max(-1)
    diff[~ok] = 0
    shift = np.hypot(px - x, py - y)[ok]
    g = (gd > 0) & (gd >= od)
    inner = around(g.astype(np.uint8), 2, np.minimum) > 0
    outer = around(g.astype(np.uint8), 2, np.maximum) > 0
    return out, diff, {'glass': inner & ok, 'rim': outer & ~inner & ok, 'rest': ~outer & ok}, shift


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('dir')
    ap.add_argument('--sheet')
    ap.add_argument('--crop')
    ap.add_argument('--worst', action='store_true')
    a = ap.parse_args()
    n = len(glob.glob(os.path.join(a.dir, '*.txt')))
    prev, series, peak, shifts, frames = None, {}, None, [], []
    for k in range(n):
        cur = load(os.path.join(a.dir, str(k)))
        frames.append(cur[0])
        if prev is not None:
            out, diff, reg, sh = compare(cur, prev)
            shifts.append(np.median(sh) if sh.size else 0)
            peak = out if peak is None else np.maximum(peak, out)
            for name, m in reg.items():
                v, d = out[m], diff[m]
                series.setdefault(name, []).append((v.mean(), np.percentile(v, 99.9), (v > 12).mean() * 100, d.mean(), m.sum())
                                                   if v.size else (0, 0, 0, 0, 0))
        prev = cur
    print(f'{n} frames, picture moves {np.median(shifts):.2f} px a frame')
    print('          out of range: mean   99.9%   over 12 (%)  | worst frame mean (which)  | plain change mean')
    for name, s in series.items():
        s = np.array(s)
        if s[:, 4].max() == 0:
            continue
        w = int(s[:, 0].argmax())
        print(f'{name:6s}          {s[:,0].mean():10.3f} {s[:,1].mean():7.1f} {s[:,2].mean():9.3f}     | {s[w,0]:10.3f} ({w + 1})'
              f'            | {s[:,3].mean():8.3f}')
        if a.worst:
            print('       by frame:', ' '.join(f'{v:.2f}' for v in s[:, 0]))
    if a.sheet:
        from PIL import Image
        g = series.get('glass') or series['rest']
        w = int(np.array(g)[:, 0].argmax()) + 1
        heat = np.repeat(np.clip(peak * 4, 0, 255)[..., None], 3, -1)
        pics = [frames[w - 1], frames[w], heat]
        if a.crop:
            x, y, cw, ch = map(int, a.crop.split(','))
            pics = [p[y:y + ch, x:x + cw] for p in pics]
        gap = np.full((pics[0].shape[0], 4, 3), 255, np.float32)
        Image.fromarray(np.concatenate([pics[0], gap, pics[1], gap, pics[2]], 1).astype(np.uint8)).save(a.sheet)


if __name__ == '__main__':
    main()
