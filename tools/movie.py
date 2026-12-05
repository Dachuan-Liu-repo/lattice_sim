#!/usr/bin/env python3
"""
Movie of a lattice_sim run. Every module is drawn as a short cylinder with its magnet.

    python tools/movie.py --n 1000                  # runs ./lattice_sim itself; writes movie_1000.mp4 and movie_1000_slow.gif
    python tools/movie.py --n 100000 --out u100k    # 100,000 modules -> u100k.mp4
    python tools/movie.py --n 1000 --slow-at 0.5    # the slow part starts half-way through the run
    python tools/movie.py --rows 4 --cols 5 --shape line

The movie has two parts:
  1  the whole run, speeded up            (--whole-seconds, default 50 s of video)
  2  a slow close-up of a short stretch   (--slow-seconds, default 40 s; one video frame = --slow-step
     seconds on the robot, default 1 s, so 30 times faster than the real robot). Single modules can be
     followed: the magnet goes in, turns to the next neighbour, comes out again, and the module rolls on.
On the left the whole structure, on the right a close-up. In part 1 the close-up follows the place where
modules arrive; in part 2 it stays on the busiest place.

Colours: blue = in place from the start, green = arrived, grey = still has to leave, orange = in transit,
pale rings = target sites that are still empty. The white block on a module is its magnet: at the rim it
holds the neighbour it points at, near the centre it is retracted.

Needs numpy and Pillow. An .mp4 needs ffmpeg (on the PATH, or "pip install imageio-ffmpeg");
without it a .gif is written instead. Every option after the ones listed by --help is passed on to lattice_sim
(for example --shape line, --u-thick 3, --max-movers 8, --target-art FILE).
"""
import argparse
import json
import math
import os
import shutil
import subprocess
import sys
import tempfile

import numpy as np
from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

S3 = math.sqrt(3) / 2
HOLD, RETRACT, REPOINT, EXTEND, ROLLING = 0, 1, 2, 3, 4
WAIT, KEPT, ARRIVED, MOVING = 0, 1, 2, 3                       # colour of a module

BASE = np.array([(178, 176, 168), (42, 120, 214), (27, 175, 122), (235, 104, 52)], float)   # grey, blue, green, orange
BG = (246, 245, 241)
GHOST, GHOST_RIM = (233, 231, 225), (216, 214, 207)
INK, INK2, INK3 = (11, 11, 11), (82, 81, 78), (140, 138, 132)
SLOT, MAGNET = 0.52, (250, 250, 248)
LEGEND = [(KEPT, "in place from the start"), (ARRIVED, "arrived"), (WAIT, "still has to leave"), (MOVING, "in transit")]

# the cylinders are seen a little from the upper right: the back end is shifted by DEPTH pitches in direction SHIFT_DEG
DEPTH, SHIFT_DEG = 0.46, 58.0
LIGHT = (-0.55, 0.83)                                           # the light comes from the upper left
SHADOW_LUT = [255 - ((min(255, v * 3) * 70) >> 8) for v in range(256)]   # the shadow makes the paper at most 27 % darker


def human(s):
    if s < 120:
        return f"{s:.0f} s"
    if s < 7200:
        return f"{s / 60:.1f} min"
    if s < 172800:
        return f"{s / 3600:.1f} h"
    if s < 2 * 365 * 86400:
        return f"{s / 86400:.1f} days"
    return f"{s / 86400 / 365:.1f} years"


def clock(s):
    d, rest = divmod(int(s), 86400)
    h, rest = divmod(rest, 3600)
    m, sec = divmod(rest, 60)
    return (f"day {d}, " if d else "") + f"{h:02d}:{m:02d}:{sec:02d}"


def big(n):
    if n >= 1e9:
        return f"{n / 1e9:.1f} billion"
    if n >= 1e6:
        return f"{n / 1e6:.1f} million"
    return f"{int(n):,}"


def world(q, r):
    q, r = np.asarray(q, float), np.asarray(r, float)
    return q + 0.5 * r, S3 * r


def wrap(a):
    return (a + math.pi) % (2 * math.pi) - math.pi


class State:
    """what a picture shows: the modules (place, colour, magnet angle or nan, magnet extension 0..1) and the empty target sites"""

    def __init__(self, x, y, col, ang, ext, t=0.0, gx=(), gy=()):
        self.x, self.y, self.col, self.ang, self.ext, self.t = x, y, col, ang, ext, t
        self.gx, self.gy = np.asarray(gx, float), np.asarray(gy, float)


# ---------------------------------------------------------------- the data of one run
class Run:
    def __init__(self, prefix):
        self.prefix = prefix
        self.info = json.load(open(prefix + "_summary.json"))
        s = np.genfromtxt(prefix + "_start.csv", delimiter=",", skip_header=1, usecols=(0, 1, 2, 3, 4)).reshape(-1, 5)
        s = s[np.argsort(s[:, 0])]
        self.n = len(s)
        self.sx, self.sy = world(s[:, 1], s[:, 2])
        hx, hy = world(s[:, 3], s[:, 4])
        self.s_ang = np.arctan2(hy - self.sy, hx - self.sx)                 # nan for the root: it holds nothing
        sq, sr = s[:, 1].astype(int), s[:, 2].astype(int)
        t = np.loadtxt(prefix + "_target.txt", comments="#", ndmin=2).astype(int)
        self.tq, self.tr = t[:, 0], t[:, 1]
        self.tx, self.ty = world(self.tq, self.tr)
        q0, r0 = min(sq.min(), self.tq.min()), min(sr.min(), self.tr.min())
        w = max(sq.max(), self.tq.max()) - q0 + 1
        on_target = np.zeros((max(sr.max(), self.tr.max()) - r0 + 1) * w, bool)
        on_target[(self.tr - r0) * w + (self.tq - q0)] = True
        self.keeper = on_target[(sr - r0) * w + (sq - q0)]
        self.site_key = lambda q, r: (np.asarray(r, int) - r0) * w + (np.asarray(q, int) - q0)
        self.n_keys = len(on_target)
        self.start_key = self.site_key(sq, sr)
        self.target_key = self.site_key(self.tq, self.tr)
        with open(prefix + "_moves.csv") as f:
            has_moves = len(f.readlines()) > 1
        mv = np.loadtxt(prefix + "_moves.csv", delimiter=",", skiprows=1, usecols=(0, 1, 2, 3, 4, 5, 6, 9, 10), ndmin=2) if has_moves else np.zeros((0, 9))
        self.mod = mv[:, 0].astype(int)
        self.dx, self.dy = world(mv[:, 3], mv[:, 4])
        self.dst_key = self.site_key(mv[:, 3], mv[:, 4])
        self.dep, self.arr = mv[:, 5], mv[:, 6]
        px, py = world(mv[:, 7], mv[:, 8])
        self.d_ang = np.arctan2(py - self.dy, px - self.dx)
        self.T = float(self.info.get("robot_time_s", self.arr.max() if len(mv) else 0.0))
        self.dt = float(self.info.get("frame_dt_s", 0.0))
        self.t0 = float(self.info.get("frame_t0_s", 0.0))
        self.F = int(self.info.get("frames", 0)) if self.dt > 0 else 0
        self.fr = None
        path = prefix + "_frames.csv"
        if self.F and os.path.exists(path) and os.path.getsize(path) > 60:
            fr = np.loadtxt(path, delimiter=",", skiprows=1, ndmin=2)
            if fr.shape[1] >= 10:
                fr = fr[np.argsort(fr[:, 0], kind="stable")]
                self.fr = fr
                self.fr_start = np.searchsorted(fr[:, 0], np.arange(self.F + 1))
        ax, ay = np.concatenate([self.sx, self.tx]), np.concatenate([self.sy, self.ty])
        self.box = (ax.min() - 0.5, ax.max() + 0.5, ay.min() - 0.5, ay.max() + 0.5)   # of the discs
        # what a picture of the whole structure has to show: room for a module rolling around the outside,
        # for the far ends of the cylinders (upper right) and for the shadow (lower right)
        self.frame = (self.box[0] - 1.3, self.box[1] + 2.0, self.box[2] - 1.9, self.box[3] + 1.8)
        self.order_arr = np.argsort(self.arr)

    def frame_time(self, k):
        return self.t0 + k * self.dt if self.F else 0.0

    def state(self, k):
        """every module at frame k: where it is, its colour, its magnet; and the target sites that are still empty"""
        t = self.frame_time(k)
        x, y = self.sx.copy(), self.sy.copy()
        col = np.where(self.keeper, KEPT, WAIT)
        ang = self.s_ang.copy()
        ext = np.ones(self.n)
        done = self.arr <= t + 1e-9 * max(1.0, t)
        m = self.mod[done]
        x[m], y[m], col[m], ang[m] = self.dx[done], self.dy[done], ARRIVED, self.d_ang[done]
        going = (~done) & (self.dep <= t)
        col[self.mod[going]] = MOVING
        if self.fr is not None and 0 <= k < self.F:
            f = self.fr[self.fr_start[k]:self.fr_start[k + 1]]
            f = f[col[f[:, 1].astype(int)] == MOVING]
            if len(f):
                m = f[:, 1].astype(int)
                px, py = world(f[:, 2], f[:, 3])
                hx, hy = world(f[:, 4], f[:, 5])
                ox, oy = world(f[:, 7], f[:, 8])
                ph, part = f[:, 6].astype(int), f[:, 9]
                a = np.arctan2(hy - py, hx - px)
                a[(hx == px) & (hy == py)] = np.nan
                e = np.ones(len(f))
                e[ph == RETRACT] = 1 - part[ph == RETRACT]
                e[ph == EXTEND] = part[ph == EXTEND]
                e[ph == REPOINT] = 0
                tp = ph == REPOINT
                a1 = np.arctan2(oy - py, ox - px)
                a[tp] = np.where(np.isnan(a[tp]), a1[tp], a[tp] + part[tp] * wrap(a1[tp] - a[tp]))
                ro = ph == ROLLING                                        # on the way around the neighbour it holds
                th0 = np.arctan2(py - hy, px - hx)
                th = th0 + part * wrap(np.arctan2(oy - hy, ox - hx) - th0)
                px, py = np.where(ro, hx + np.cos(th), px), np.where(ro, hy + np.sin(th), py)
                a = np.where(ro, th + math.pi, a)
                x[m], y[m], ang[m], ext[m] = px, py, a, e
        filled = np.zeros(self.n_keys, bool)
        filled[self.start_key[self.keeper]] = True
        filled[self.dst_key[done]] = True
        free = ~filled[self.target_key]
        return State(x, y, col, ang, ext, t, self.tx[free], self.ty[free])

    def counts(self, t):
        arrived = int(np.searchsorted(self.arr[self.order_arr], t + 1e-9 * max(1.0, t), side="right"))
        return arrived, int((self.dep <= t).sum()) - arrived


# ---------------------------------------------------------------- one view: the cylinders at one size
class View:
    """Draws modules at `pitch` output pixels per module into a picture of w x h pixels."""

    def __init__(self, pitch, w, h, ss=None, shadow=True):
        self.shadow = shadow
        self.blank = None
        pitch, w, h = float(pitch), int(w), int(h)
        self.pitch, self.w, self.h = pitch, w, h
        self.ss = ss or max(2, int(math.ceil(3.2 / pitch)))               # draw larger, then shrink: smooth edges
        S = self.S = pitch * self.ss
        self.W, self.H = w * self.ss, h * self.ss
        R = 0.5 * S - (0.45 if S >= 9 else 0.0)                            # a hair of space between neighbours
        sd = (math.cos(math.radians(SHIFT_DEG)), math.sin(math.radians(SHIFT_DEG)))
        la = DEPTH * S
        e = self.e = int(math.ceil(R + la)) + 2                            # a module reaches this far from its centre
        self.pad = 2 * e + 2                                              # the picture gets this margin while drawing
        gy, gx = np.mgrid[-e:e + 1, -e:e + 1]
        ux, uy = gx.astype(float), -gy.astype(float)                      # y up
        r = np.hypot(ux, uy)
        face = r <= R
        us, up = ux * sd[0] + uy * sd[1], -ux * sd[1] + uy * sd[0]
        inside = np.abs(up) <= R
        cs = np.sqrt(np.clip(1 - (up / max(R, 1e-9)) ** 2, 0, 1))
        tt = (us - R * cs) / max(la, 1e-9)
        body = inside & ~face & (tt > 0) & (tt <= 1)
        row = self.W + 2 * self.pad                                       # width of the padded picture
        self.row = row
        # ---- the side of the cylinder, far end first (what is written later is in front)
        by, bx = np.nonzero(body)
        order = np.argsort(-us[by, bx], kind="stable")
        by, bx = by[order], bx[order]
        self.b_off = (by - e) * row + (bx - e)
        nxs, nys = cs[by, bx], up[by, bx] / max(R, 1e-9)                   # normal, in the frame of the shift direction
        nx, ny = nxs * sd[0] - nys * sd[1], nxs * sd[1] + nys * sd[0]
        shade = 0.36 + 0.60 * np.clip(nx * LIGHT[0] + ny * LIGHT[1], 0, 1)
        shade *= 1 - 0.10 * tt[by, bx]
        shade[tt[by, bx] > 0.93] *= 0.72
        self.b_rgb = np.clip(BASE[:, None, :] * shade[None, :, None] * 0.9, 0, 255).astype(np.uint8)
        self.sd = sd
        self.b_img = np.zeros((len(BASE), 2 * e + 1, 2 * e + 1, 3), np.uint8)       # the same as pictures, for drawing module by module
        self.b_img[:, by, bx] = self.b_rgb
        self.b_mask = body[:, :, None]
        # ---- the front face
        fy, fx = np.nonzero(face)
        self.f_off = (fy - e) * row + (fx - e)
        self.f_ux, self.f_uy = ux[fy, fx], uy[fy, fx]
        rr = r[fy, fx] / max(R, 1e-9)
        lin = 1.0 + 0.11 * (-self.f_ux + self.f_uy) / max(R, 1e-9) / 1.414
        rim = np.where(rr > 0.87, 0.70, 1.0) if S >= 7 else 1.0
        hub = np.where(rr < 0.16, 0.60, 1.0) if S >= 16 else 1.0
        spec = 0.20 * np.exp(-((self.f_ux + 0.30 * R) ** 2 + (self.f_uy - 0.36 * R) ** 2) / (2 * (0.30 * R) ** 2)) * (rr <= 0.87)
        self.f_mul = lin * rim * hub
        self.f_rgb = np.clip(BASE[:, None, :] * self.f_mul[None, :, None] + 255 * spec[None, :, None], 0, 255).astype(np.uint8)
        self.f_img = np.zeros((len(BASE), 2 * e + 1, 2 * e + 1, 3), np.uint8)
        self.f_img[:, fy, fx] = self.f_rgb
        self.f_mask = face[:, :, None]
        # ---- an empty target site: a pale ring
        g = rr <= (0.84 if S >= 7 else 1.3)                                # tiny rings would flicker: fill the area instead
        self.g_off = self.f_off[g]
        self.g_rgb = np.where((rr[g] > 0.70)[:, None], np.array(GHOST_RIM), np.array(GHOST)).astype(np.uint8) if S >= 7 else \
            np.repeat(np.array([GHOST], np.uint8), int(g.sum()), 0)
        # ---- the magnet: a slot from the hub to the rim, and the magnet block somewhere along it
        self.R = R
        self.magnets = pitch >= 24
        if self.magnets:
            self.m_dirs = []
            for d in range(6):
                slot, block = self.magnet_masks(math.radians(60 * d), 1.0)
                self.m_dirs.append((self.f_off[slot], np.clip(BASE[:, None, :] * (self.f_mul[slot] * SLOT)[None, :, None], 0, 255).astype(np.uint8),
                                    self.f_off[block]))

    def magnet_masks(self, ang, ext):
        R = self.R
        al = self.f_ux * math.cos(ang) + self.f_uy * math.sin(ang)
        pe = np.abs(-self.f_ux * math.sin(ang) + self.f_uy * math.cos(ang))
        slot = (pe <= 0.085 * R) & (al >= 0.10 * R) & (al <= 0.86 * R)
        c = (0.30 + 0.46 * ext) * R
        block = (pe <= 0.15 * R) & (np.abs(al - c) <= 0.12 * R)
        return slot, block

    def pixels(self, cx, cy, x, y):
        """pixel of the centre of a module in the padded picture, and whether any part of it can be in the picture"""
        px = np.rint((np.asarray(x) - cx) * self.S + self.W / 2).astype(np.int64) + self.pad
        py = np.rint((cy - np.asarray(y)) * self.S + self.H / 2).astype(np.int64) + self.pad
        m = self.e + 1
        ok = (px >= m) & (px < self.row - m) & (py >= m) & (py < self.H + 2 * self.pad - m)
        return px, py, ok

    def render(self, cx, cy, st):
        """the picture (h, w, 3) with the centre of the view at the point (cx, cy) of the lattice"""
        if self.blank is None:
            self.blank = np.empty((self.H + 2 * self.pad, self.row, 3), np.uint8)
            self.blank[:] = BG
        img = self.blank.copy()
        flat = img.reshape(-1, 3)
        if self.S >= 3 and len(st.gx):                                     # the pale rings of the empty target sites
            px, py, ok = self.pixels(cx, cy, st.gx, st.gy)
            base = py[ok] * self.row + px[ok]
            for j in range(len(self.g_off)):
                flat[base + self.g_off[j]] = self.g_rgb[j]
        px, py, ok = self.pixels(cx, cy, st.x, st.y)
        px, py, c, a, e = px[ok], py[ok], st.col[ok], st.ang[ok], st.ext[ok]
        # ---- soft shadow on the paper
        if self.shadow and len(px) and self.S >= 2.5:
            d = max(1, int(self.S / 3))
            sh = np.zeros((img.shape[0] // d + 3, img.shape[1] // d + 3), np.uint8)
            ox, oy = int(round(0.30 * self.S)), int(round(0.42 * self.S))
            sy, sx = np.clip((py + oy) // d, 0, sh.shape[0] - 2), np.clip((px + ox) // d, 0, sh.shape[1] - 2)
            for ddy in (0, 1):
                for ddx in (0, 1):
                    sh[sy + ddy, sx + ddx] = 255
            blur = Image.fromarray(sh).filter(ImageFilter.GaussianBlur(float(max(0.8, 0.55 * self.S / d))))
            dark = blur.point(SHADOW_LUT).resize((sh.shape[1] * d, sh.shape[0] * d), Image.BILINEAR).crop((0, 0, img.shape[1], img.shape[0]))
            img = np.array(ImageChops.multiply(Image.fromarray(img), Image.merge("RGB", (dark, dark, dark))))
            flat = img.reshape(-1, 3)
        # ---- the cylinders: all sides (far to near), then all faces
        base = py * self.row + px
        if len(base):
            n, n_off = len(base), len(self.b_off) + len(self.f_off)
            if n * 25e-6 < n_off * (8e-6 + 3e-8 * n):                      # few large modules: one after the other
                r = self.e
                for i in np.argsort(px * self.sd[0] - py * self.sd[1], kind="stable"):
                    np.copyto(img[py[i] - r:py[i] + r + 1, px[i] - r:px[i] + r + 1], self.b_img[c[i]], where=self.b_mask)
                for i in range(n):
                    np.copyto(img[py[i] - r:py[i] + r + 1, px[i] - r:px[i] + r + 1], self.f_img[c[i]], where=self.f_mask)
            else:                                                          # many small modules: one pixel of all of them at a time
                for j in range(len(self.b_off)):
                    flat[base + self.b_off[j]] = self.b_rgb[c, j]
                for j in range(len(self.f_off)):
                    flat[base + self.f_off[j]] = self.f_rgb[c, j]
            if self.magnets:
                has = ~np.isnan(a)
                k6 = np.rint(np.degrees(a[has]) / 60.0)
                on_lattice = has.copy()
                on_lattice[has] = (np.abs(np.degrees(a[has]) - 60 * k6) < 0.5) & (e[has] >= 0.999)
                if on_lattice.sum() < 150:                                 # few: draw each magnet on its own
                    on_lattice[:] = False
                dirs = np.zeros(len(a), int)
                dirs[has] = k6.astype(int) % 6
                for d in range(6):
                    sel = on_lattice & (dirs == d)
                    if not sel.any():
                        continue
                    off_slot, rgb_slot, off_block = self.m_dirs[d]
                    bs, cs_ = base[sel], c[sel]
                    for j in range(len(off_slot)):
                        flat[bs + off_slot[j]] = rgb_slot[cs_, j]
                    for j in range(len(off_block)):
                        flat[bs + off_block[j]] = MAGNET
                for i in np.nonzero(has & ~on_lattice)[0]:                 # magnets that are turning or moving in or out
                    slot, block = self.magnet_masks(a[i], e[i])
                    flat[base[i] + self.f_off[slot]] = np.clip(BASE[c[i]] * (self.f_mul[slot] * SLOT)[:, None], 0, 255).astype(np.uint8)
                    flat[base[i] + self.f_off[block]] = MAGNET
        p = self.pad
        out = Image.fromarray(img[p:p + self.H, p:p + self.W])
        if self.ss > 1:
            out = out.resize((self.w, self.h), Image.BOX)
        out = np.asarray(out).copy()
        if self.pitch < 9:                                                 # small modules in transit get a glow
            mv = c == MOVING
            if mv.any():
                self.glow(out, (px[mv] - p) / self.ss, (py[mv] - p) / self.ss)
        return out

    def glow(self, out, gx, gy):
        rad = int(max(5, round(2.2 * self.pitch + 3)))
        yy, xx = np.mgrid[-rad:rad + 1, -rad:rad + 1]
        rr = np.hypot(xx, yy)
        core = max(1.4, 0.75 * self.pitch)
        alpha = np.clip(0.50 * np.exp(-(rr / (0.55 * rad)) ** 2) + np.clip(core + 0.5 - rr, 0, 1), 0, 1)[:, :, None]
        colour = BASE[MOVING] * 1.0
        for x, y in zip(np.rint(gx).astype(int), np.rint(gy).astype(int)):
            x0, x1, y0, y1 = max(0, x - rad), min(self.w, x + rad + 1), max(0, y - rad), min(self.h, y + rad + 1)
            if x0 >= x1 or y0 >= y1:
                continue
            al = alpha[y0 - (y - rad):y1 - (y - rad), x0 - (x - rad):x1 - (x - rad)]
            out[y0:y1, x0:x1] = (out[y0:y1, x0:x1] * (1 - al) + colour * al).astype(np.uint8)


# ---------------------------------------------------------------- text
def font(size, bold=False):
    try:
        import matplotlib
        name = "DejaVuSans-Bold.ttf" if bold else "DejaVuSans.ttf"
        return ImageFont.truetype(os.path.join(matplotlib.get_data_path(), "fonts", "ttf", name), size)
    except Exception:
        for name in ("Arial Bold.ttf" if bold else "Arial.ttf", "Helvetica.ttc", "DejaVuSans.ttf"):
            try:
                return ImageFont.truetype(name, size)
            except Exception:
                pass
        try:
            return ImageFont.load_default(size)
        except TypeError:
            return ImageFont.load_default()


# ---------------------------------------------------------------- the layout of a video frame
class Stage:
    """A frame: on the left the whole structure, on the right a close-up (if the modules are small on the left)."""
    W, H = 1920, 1080
    TOP, BOTTOM, MARGIN, GAP = 118, 92, 36, 40

    def __init__(self, run, zoom_pitch=None, size=None):
        if size:
            self.W, self.H = size
        self.run = run
        bw, bh = run.frame[1] - run.frame[0], run.frame[3] - run.frame[2]
        ph = self.H - self.TOP - self.BOTTOM
        full = self.W - 2 * self.MARGIN
        left_w = int(full * 0.46)
        pitch_split = min(left_w / bw, ph / bh)
        pitch_single = min(full / bw, ph / bh, 84.0)
        self.zoom_pitch = zoom_pitch or (36.0 if pitch_split >= 9 else 24.0)
        self.split = pitch_split < 0.8 * self.zoom_pitch and run.n > 60
        self.cx, self.cy = (run.frame[0] + run.frame[1]) / 2, (run.frame[2] + run.frame[3]) / 2
        if self.split:
            self.pitch = pitch_split
            left_w = min(left_w, int(math.ceil(bw * self.pitch)))
            self.ov = View(self.pitch, left_w, ph)
            self.ov_xy = (self.MARGIN, self.TOP)
            zw = full - left_w - self.GAP
            self.zoom = View(self.zoom_pitch, zw, ph)
            self.zoom_xy = (self.MARGIN + left_w + self.GAP, self.TOP)
            self.zoom_size = (zw / self.zoom_pitch, ph / self.zoom_pitch)      # in modules
        else:
            self.pitch = pitch_single
            self.ov = View(self.pitch, full, ph)
            self.ov_xy = (self.MARGIN, self.TOP)
            self.zoom = None
        self.f_title, self.f_sub, self.f_small, self.f_bold = font(30, True), font(19), font(16), font(19, True)
        self.legend_chip = {}
        v = View(22, 30, 34, ss=3, shadow=False)
        for code, _ in LEGEND:
            one = State(np.array([0.0]), np.array([0.0]), np.array([code]), np.array([np.nan]), np.array([1.0]))
            self.legend_chip[code] = Image.fromarray(v.render(0.136, 0.227, one))

    def clamp_zoom(self, zx, zy):
        """keep the close-up on the structure"""
        hw, hh = self.zoom_size[0] / 2, self.zoom_size[1] / 2
        b = self.run.box
        lo_x, hi_x, lo_y, hi_y = b[0] - 2 + hw, b[1] + 2 - hw, b[2] - 2 + hh, b[3] + 2 - hh
        zx = (lo_x + hi_x) / 2 if lo_x > hi_x else min(max(zx, lo_x), hi_x)
        zy = (lo_y + hi_y) / 2 if lo_y > hi_y else min(max(zy, lo_y), hi_y)
        return zx, zy

    def frame(self, k, zoom_at, tag, speed, zoom_label):
        run = self.run
        st = run.state(k)
        t = st.t
        img = Image.new("RGB", (self.W, self.H), BG)
        img.paste(Image.fromarray(self.ov.render(self.cx, self.cy, st)), self.ov_xy)
        d = ImageDraw.Draw(img)
        if self.split:
            zx, zy = self.clamp_zoom(*zoom_at)
            img.paste(Image.fromarray(self.zoom.render(zx, zy, st)), self.zoom_xy)
            x0, y0 = self.zoom_xy
            d.rectangle([x0 - 1, y0 - 1, x0 + self.zoom.w, y0 + self.zoom.h], outline=INK2, width=2)
            # where the close-up is, on the left
            hw, hh = self.zoom_size[0] / 2 * self.pitch, self.zoom_size[1] / 2 * self.pitch
            ox = self.ov_xy[0] + self.ov.w / 2 + (zx - self.cx) * self.pitch
            oy = self.ov_xy[1] + self.ov.h / 2 - (zy - self.cy) * self.pitch
            lx0, ly0 = self.ov_xy
            rx0, ry0 = max(lx0, ox - hw), max(ly0, oy - hh)
            rx1, ry1 = min(lx0 + self.ov.w, ox + hw), min(ly0 + self.ov.h, oy + hh)
            d.rectangle([rx0, ry0, rx1, ry1], outline=INK, width=2)
            d.line([rx1, ry0, x0 - 1, y0 - 1], fill=INK3, width=1)
            d.line([rx1, ry1, x0 - 1, y0 + self.zoom.h], fill=INK3, width=1)
            d.text((x0, y0 - 26), zoom_label, font=self.f_small, fill=INK2)
            d.text((self.ov_xy[0], y0 - 26), "the whole structure", font=self.f_small, fill=INK2)
        i = run.info
        d.text((self.MARGIN, 22), f"{i['modules']:,} modules: {i['start']} → {i['target']}", font=self.f_title, fill=INK)
        sub = (f"{big(i['moves'])} modules move  ·  {big(i['rolls'])} rolls of 60°  ·  {big(i['switches'])} magnet switches  ·  "
               f"at most {i['max_in_transit']} in transit at once  ·  {human(run.T)} on the real robot")
        d.text((self.MARGIN, 64), sub, font=self.f_sub, fill=INK2)
        tw = d.textlength(tag, font=self.f_bold)
        d.text((self.W - self.MARGIN - tw, 22), tag, font=self.f_bold, fill=INK)
        tw = d.textlength(speed, font=self.f_small)
        d.text((self.W - self.MARGIN - tw, 50), speed, font=self.f_small, fill=INK2)
        # ---- bottom: legend, clock, progress
        y = self.H - self.BOTTOM + 22
        x = self.MARGIN
        for code, label in LEGEND:
            img.paste(self.legend_chip[code], (x, y - 10))
            d.text((x + 36, y + 2), label, font=self.f_small, fill=INK2)
            x += 36 + int(d.textlength(label, font=self.f_small)) + 26
        d.text((x + 4, y + 2), "white block = magnet", font=self.f_small, fill=INK3)
        arrived, moving = run.counts(t)
        fine = run.dt * 30 < run.T / 200                                    # a slow part: show the seconds go by
        now = f"{clock(t)}  (of {human(run.T)})" if fine else f"{human(t)} of {human(run.T)}"
        stats = f"in transit {moving}   ·   arrived {arrived:,} of {len(run.mod):,}"
        bx1 = self.W - self.MARGIN
        bx0 = bx1 - 700
        d.text((bx0, y - 6), now, font=self.f_bold, fill=INK)
        tw = d.textlength(stats, font=self.f_small)
        d.text((bx1 - tw, y - 3), stats, font=self.f_small, fill=INK2)
        d.rounded_rectangle([bx0, y + 26, bx1, y + 34], 4, fill=(226, 224, 218))
        frac = 0.0 if run.T <= 0 else min(1.0, max(0.0, t / run.T))
        if frac > 0:
            d.rounded_rectangle([bx0, y + 26, bx0 + max(8, 700 * frac), y + 34], 4, fill=tuple(int(v) for v in BASE[KEPT]))
        return img


# ---------------------------------------------------------------- where the close-up looks
def follow_arrivals(run, stage, ks):
    """a smooth path that stays where modules are arriving"""
    order = run.order_arr
    arr, dx, dy = run.arr[order], run.dx[order], run.dy[order]
    if not len(arr):
        return [(stage.cx, stage.cy)] * len(ks)
    half = max(run.dt * 4, run.T * 0.012)
    reach = 0.5 * min(stage.zoom_size)
    c = np.array([dx[0], dy[0]])
    path = []
    for k in ks:
        t = run.frame_time(k)
        a, b = np.searchsorted(arr, t - half), np.searchsorted(arr, t + half)
        if b > a:
            p = np.column_stack([dx[a:b], dy[a:b]])
            dist = np.hypot(p[:, 0] - c[0], p[:, 1] - c[1])
            near = p[dist <= reach]
            goal = near.mean(0) if len(near) else p[np.argmin(dist)]
            c = c + 0.05 * (goal - c)
        path.append(c.copy())
    path = np.array(path)
    win = min(len(path), 31)
    if win >= 3:
        pad = np.pad(path, ((win // 2, win // 2), (0, 0)), mode="edge")
        ker = np.ones(win) / win
        path = np.column_stack([np.convolve(pad[:, 0], ker, "valid"), np.convolve(pad[:, 1], ker, "valid")])
    return [tuple(p) for p in path]


def busiest_place(run, stage):
    """where the close-up shows the most: many modules in transit at the same time, and many of them passing through"""
    if run.fr is None or not len(run.fr):
        return stage.cx, stage.cy
    zw, zh = stage.zoom_size
    step = max(1.0, min(zw, zh) / 8)

    def boxes(q, r):
        x, y = world(q, r)
        gx = np.floor((x - run.box[0] + 2) / step).astype(int)
        gy = np.floor((y - run.box[2] + 2) / step).astype(int)
        grid = np.zeros((int((run.box[3] - run.box[2] + 4) / step) + 2, int((run.box[1] - run.box[0] + 4) / step) + 2))
        np.add.at(grid, (np.clip(gy, 0, grid.shape[0] - 1), np.clip(gx, 0, grid.shape[1] - 1)), 1)
        c = np.pad(grid.cumsum(0).cumsum(1), ((1, 0), (1, 0)))
        ky, kx = min(grid.shape[0], max(1, int(zh * 0.85 / step))), min(grid.shape[1], max(1, int(zw * 0.85 / step)))
        return c[ky:, kx:] - c[:-ky, kx:] - c[ky:, :-kx] + c[:-ky, :-kx], kx, ky

    present, kx, ky = boxes(run.fr[:, 2], run.fr[:, 3])                     # module-frames inside a close-up at each place
    u = np.unique(run.fr[:, 1:4].astype(np.int64), axis=0)
    passing, _, _ = boxes(u[:, 1], u[:, 2])                                 # different (module, site) visits
    iy, ix = np.unravel_index(np.argmax(present * passing), present.shape)
    return run.box[0] - 2 + (ix + kx / 2) * step, run.box[2] - 2 + (iy + ky / 2) * step


# ---------------------------------------------------------------- writing video
def find_ffmpeg():
    exe = shutil.which("ffmpeg")
    if exe:
        return exe
    try:
        import imageio_ffmpeg
        return imageio_ffmpeg.get_ffmpeg_exe()
    except Exception:
        return None


ENCODE = ["-c:v", "libx264", "-crf", "20", "-preset", "veryfast", "-pix_fmt", "yuv420p"]


def render_part(job):
    """one process: frames ks of one scene -> one .mp4 (or a list of small pictures if there is no ffmpeg)"""
    prefix, ks, zoom_path, tag, speed, zoom_label, zoom_pitch, out, ffmpeg, fps, hold_last = job
    run = Run(prefix)
    stage = Stage(run, zoom_pitch)
    tmp = out[:-4] + ".tmp.mp4"
    proc = subprocess.Popen([ffmpeg, "-y", "-loglevel", "error", "-f", "rawvideo", "-pix_fmt", "rgb24", "-s", f"{stage.W}x{stage.H}",
                             "-r", str(fps), "-i", "-"] + ENCODE + [tmp], stdin=subprocess.PIPE)
    data = b""
    for i, k in enumerate(ks):
        data = stage.frame(k, zoom_path[i] if zoom_path else None, tag, speed, zoom_label).tobytes()
        proc.stdin.write(data)
    for _ in range(hold_last):
        proc.stdin.write(data)
    proc.stdin.close()
    if proc.wait() != 0:
        raise RuntimeError("ffmpeg failed")
    os.replace(tmp, out)
    return out


def encode_scene(prefix, ks, zoom_path, tag, speed, zoom_label, zoom_pitch, out, ffmpeg, fps, jobs, hold_last):
    import multiprocessing as mp
    jobs = max(1, min(jobs, len(ks) // 20 or 1))
    cuts = np.linspace(0, len(ks), jobs + 1).astype(int)
    parts = []
    for j in range(jobs):
        a, b = cuts[j], cuts[j + 1]
        parts.append((prefix, ks[a:b], zoom_path[a:b] if zoom_path else None, tag, speed, zoom_label, zoom_pitch,
                      f"{out[:-4]}_p{j}.mp4", ffmpeg, fps, hold_last if j == jobs - 1 else 0))
    if jobs == 1:
        files = [render_part(parts[0])]
    else:
        with mp.get_context("spawn").Pool(jobs) as pool:
            files = pool.map(render_part, parts)
    join(files, out, ffmpeg)
    for f in files:
        os.remove(f)
    return out


def join(files, out, ffmpeg):
    lst = out[:-4] + "_list.txt"
    with open(lst, "w") as f:
        for p in files:
            f.write(f"file '{os.path.abspath(p)}'\n")
    tmp = out[:-4] + ".tmp.mp4"
    subprocess.run([ffmpeg, "-y", "-loglevel", "error", "-f", "concat", "-safe", "0", "-i", lst, "-c", "copy", "-movflags", "+faststart", tmp], check=True)
    os.replace(tmp, out)
    os.remove(lst)


def gif_from(ffmpeg, src, out, crop, width=860, fps=15):
    """a .gif of (a part of the picture of) a finished scene"""
    vf = (f"crop={crop[2]}:{crop[3]}:{crop[0]}:{crop[1]}," if crop else "") + \
        f"fps={fps},scale={width}:-1:flags=lanczos,split[a][b];[a]palettegen=max_colors=160:stats_mode=diff[p];" \
        "[b][p]paletteuse=dither=bayer:bayer_scale=4:diff_mode=rectangle"
    subprocess.run([ffmpeg, "-y", "-loglevel", "error", "-i", src, "-vf", vf, out], check=True)
    return out


def write_gif(prefix, scenes, out, zoom_pitch, every=3):
    """without ffmpeg: a smaller animation"""
    frames = []
    for sc_prefix, ks, zoom_path, tag, speed, zoom_label in scenes:
        run = Run(sc_prefix)
        stage = Stage(run, zoom_pitch)
        for i in range(0, len(ks), every):
            im = stage.frame(ks[i], zoom_path[i] if zoom_path else None, tag, speed, zoom_label)
            frames.append(im.resize((stage.W // 2, stage.H // 2), Image.LANCZOS).quantize(colors=64, method=Image.MEDIANCUT, dither=Image.NONE))
    frames[0].save(out, save_all=True, append_images=frames[1:], duration=int(1000 * every / 30), loop=0)
    return out


# ---------------------------------------------------------------- single pictures (used by view.py)
def panel_view(run, width, max_pitch=40.0):
    bw, bh = run.frame[1] - run.frame[0], run.frame[3] - run.frame[2]
    pitch = min(width / bw, max_pitch)
    return View(pitch, int(math.ceil(bw * pitch)), int(math.ceil(bh * pitch))), (run.frame[0] + run.frame[1]) / 2, (run.frame[2] + run.frame[3]) / 2


def legend_row(d, img, x, y, f):
    v = View(22, 30, 34, ss=3, shadow=False)
    for code, label in LEGEND:
        one = State(np.array([0.0]), np.array([0.0]), np.array([code]), np.array([np.nan]), np.array([1.0]))
        img.paste(Image.fromarray(v.render(0.136, 0.227, one)), (x, y - 10))
        d.text((x + 36, y + 2), label, font=f, fill=INK2)
        x += 36 + int(d.textlength(label, font=f)) + 26
    d.text((x + 4, y + 2), "pale rings = target sites that are still empty", font=f, fill=INK3)


def headline(run):
    i = run.info
    return (f"{i['modules']:,} modules: {i['start']} \u2192 {i['target']}",
            f"{big(i['moves'])} modules move  \u00b7  {big(i['rolls'])} rolls of 60\u00b0  \u00b7  {big(i['switches'])} magnet switches  \u00b7  "
            f"at most {i['max_in_transit']} in transit at once  \u00b7  {human(run.T)} on the real robot")


def story(run, path, tile=620):
    """six moments from start to end"""
    ks = [round(f * (run.F - 1)) for f in (0, 0.2, 0.4, 0.6, 0.8, 1.0)] if run.F else [0]
    v, cx, cy = panel_view(run, tile)
    cols = min(3, len(ks))
    rows = math.ceil(len(ks) / cols)
    gap, top, cap = 24, 104, 34
    W = max(cols * v.w + (cols + 1) * gap, 1500)
    x_start = (W - cols * v.w - (cols - 1) * gap) // 2
    img = Image.new("RGB", (W, top + rows * (v.h + cap + gap) + 48), BG)
    d = ImageDraw.Draw(img)
    f_title, f_sub, f_small = font(28, True), font(18), font(16)
    h1, h2 = headline(run)
    d.text((gap, 20), h1, font=f_title, fill=INK)
    d.text((gap, 60), h2, font=f_sub, fill=INK2)
    for i, k in enumerate(ks):
        st = run.state(k)
        x, y = x_start + (i % cols) * (v.w + gap), top + (i // cols) * (v.h + cap + gap)
        _, moving = run.counts(st.t)
        d.text((x, y), f"t = {human(st.t)}", font=font(17, True), fill=INK)
        d.text((x + d.textlength(f"t = {human(st.t)}   ", font=font(17, True)), y + 1), f"{moving} in transit", font=f_small, fill=INK2)
        img.paste(Image.fromarray(v.render(cx, cy, st)), (x, y + cap))
    legend_row(d, img, gap, img.size[1] - 40, f_small)
    img.save(path)
    return path


def small_animation(run, path, n_frames=120, width=720, ms=140):
    """the frames of the run as a .gif (the long movie with the close-up is made by movie.py)"""
    if not run.F:
        return None
    ks = sorted(set(int(round(x)) for x in np.linspace(0, run.F - 1, min(n_frames, run.F))))
    v, cx, cy = panel_view(run, width, 30.0)
    f_b, f_s = font(16, True), font(14)
    h1, _ = headline(run)
    W = max(v.w, 660)
    frames = []
    for k in ks:
        st = run.state(k)
        arrived, moving = run.counts(st.t)
        img = Image.new("RGB", (W, v.h + 74), BG)
        d = ImageDraw.Draw(img)
        d.text((10, 8), h1, font=f_b, fill=INK)
        d.text((10, 32), f"{human(st.t)} of {human(run.T)}   \u00b7   in transit {moving}   \u00b7   arrived {arrived:,} of {len(run.mod):,}", font=f_s, fill=INK2)
        img.paste(Image.fromarray(v.render(cx, cy, st)), ((W - v.w) // 2, 56))
        d.text((10, v.h + 54), "blue: in place from the start   green: arrived   grey: still has to leave   orange: in transit", font=f_s, fill=INK3)
        frames.append(img)
    pal = frames[len(frames) // 2].quantize(colors=96, method=Image.MEDIANCUT, dither=Image.NONE)
    frames = [f.quantize(palette=pal, dither=Image.NONE) for f in frames]
    frames[0].save(path, save_all=True, append_images=frames[1:], duration=[ms] * (len(frames) - 1) + [2500], loop=0)
    return path


# ---------------------------------------------------------------- the whole thing
def find_bin(given):
    here = os.path.dirname(os.path.abspath(__file__))
    for p in ([given] if given else []) + ["./lattice_sim", os.path.join(here, "..", "build", "lattice_sim"), "./build/lattice_sim"]:
        if p and os.path.isfile(p) and os.access(p, os.X_OK):
            return p
    sys.exit("cannot find the program lattice_sim: build it first (see README), or give --bin PATH")


def simulate(binary, sim_args, prefix, frames, t_from=None, t_to=None):
    cmd = [binary, "--steps", "no", "--verify", "no", "--quiet"] + sim_args + ["--out", prefix, "--frames", str(frames)]
    if t_from is not None:
        cmd += ["--frames-from", f"{t_from:.6f}s", "--frames-to", f"{t_to:.6f}s"]
    r = subprocess.run(cmd)
    if r.returncode not in (0, 2):
        sys.exit("lattice_sim failed")
    return Run(prefix)


def speed_text(dt, fps):
    return f"1 s of video = {human(dt * fps)} on the real robot"


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--out", default=None, help="name of the movie without .mp4 (default movie_N)")
    ap.add_argument("--bin", default=None, help="the lattice_sim program (default: ./lattice_sim or ../build/lattice_sim)")
    ap.add_argument("--whole-seconds", type=float, default=50.0, help="length of part 1, the whole run (0 = leave it out)")
    ap.add_argument("--slow-seconds", type=float, default=40.0, help="length of part 2, the slow close-up (0 = leave it out)")
    ap.add_argument("--slow-step", type=float, default=1.0, help="seconds on the robot per video frame in part 2")
    ap.add_argument("--slow-at", type=float, default=0.3, help="where in the run part 2 starts, 0 .. 1")
    ap.add_argument("--zoom-pitch", type=float, default=None, help="size of a module in the close-up, in pixels")
    ap.add_argument("--jobs", type=int, default=max(1, min(4, (os.cpu_count() or 2))), help="processes that draw frames")
    ap.add_argument("--fps", type=int, default=30)
    ap.add_argument("--stills", action="store_true", help="only write a few single frames as .png (a quick look before the long render)")
    ap.add_argument("--keep", action="store_true", help="keep the files of the two lattice_sim runs")
    o, sim_args = ap.parse_known_args()
    binary = find_bin(o.bin)
    n_arg = sim_args[sim_args.index("--n") + 1] if "--n" in sim_args else "run"
    out = o.out or f"movie_{n_arg}"
    work = tempfile.mkdtemp(prefix="lattice_movie_") if not o.keep else "."
    ffmpeg = find_ffmpeg()
    fps = o.fps
    scenes = []

    if o.whole_seconds > 0:
        nf = max(2, int(round(o.whole_seconds * fps)))
        run = simulate(binary, sim_args, os.path.join(work, out + "_whole"), nf)
        if run.F:
            stage = Stage(run, o.zoom_pitch)
            ks = list(range(run.F))
            path = follow_arrivals(run, stage, ks) if stage.split else None
            scenes.append((run.prefix, ks, path, "Part 1: the whole run", speed_text(run.dt, fps), "close-up: follows the place where modules arrive"))
    if o.slow_seconds > 0:
        nf = max(2, int(round(o.slow_seconds * fps)))
        probe = simulate(binary, sim_args, os.path.join(work, out + "_probe"), 0) if not scenes else Run(scenes[0][0])
        T = probe.T
        length = min(T, o.slow_step * (nf - 1))
        t_from = max(0.0, min(T - length, o.slow_at * T))
        run = simulate(binary, sim_args, os.path.join(work, out + "_slow"), nf, t_from, t_from + length)
        if run.F:
            stage = Stage(run, o.zoom_pitch)
            ks = list(range(run.F))
            path = [busiest_place(run, stage)] * len(ks) if stage.split else None
            scenes.append((run.prefix, ks, path, "Part 2: slow motion", speed_text(run.dt, fps), "close-up: the busiest place, slowly"))
    if not scenes:
        sys.exit("nothing to show: the run has no moves")

    if o.stills:
        for si, (prefix, ks, path, tag, speed, zl) in enumerate(scenes):
            run = Run(prefix)
            stage = Stage(run, o.zoom_pitch)
            for f in (0.02, 0.35, 0.7):
                i = int(f * (len(ks) - 1))
                name = f"{out}_part{si + 1}_{int(f * 100):02d}.png"
                stage.frame(ks[i], path[i] if path else None, tag, speed, zl).save(name)
                print("wrote", name)
        return
    if not ffmpeg:
        print("note: no ffmpeg found, writing a smaller .gif instead of an .mp4 (pip install imageio-ffmpeg gives the .mp4)")
        print("wrote", write_gif(out, scenes, out + ".gif", o.zoom_pitch))
        return
    files = []
    for si, (prefix, ks, path, tag, speed, zl) in enumerate(scenes):
        print(f"part {si + 1}: {len(ks)} frames ...", flush=True)
        files.append(encode_scene(prefix, ks, path, tag, speed, zl, o.zoom_pitch, os.path.join(work, f"{out}_scene{si + 1}.mp4"), ffmpeg, fps, o.jobs,
                                  hold_last=fps * 2))
    join(files, out + ".mp4", ffmpeg)
    wrote = [out + ".mp4"]
    if o.slow_seconds > 0 and len(files) and scenes[-1][3].startswith("Part 2"):       # the slow part once more, as a .gif
        stage = Stage(Run(scenes[-1][0]), o.zoom_pitch)
        crop = (stage.zoom_xy[0], stage.zoom_xy[1] - 1, stage.zoom.w, stage.zoom.h + 2) if stage.split else None
        wrote.append(gif_from(ffmpeg, files[-1], out + "_slow.gif", crop))
    for f in files:
        os.remove(f)
    if not o.keep:
        shutil.rmtree(work, ignore_errors=True)
    print("wrote", ", ".join(wrote))


if __name__ == "__main__":
    main()
