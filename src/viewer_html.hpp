// made by tools/embed_viewer.py from viewer/viewer.html - do not edit, change that file instead
R"LSV(<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>lattice_sim viewer</title>
<style>
  :root { --bg: #f6f5f1; --panel: #ffffff; --ink: #0b0b0b; --ink2: #52514e; --ink3: #8c8a84; --line: #dddbd3; --accent: #2a78d6; }
  * { box-sizing: border-box; }
  html, body { margin: 0; height: 100%; background: var(--bg); color: var(--ink); overflow: hidden;
               font: 14px/1.4 system-ui, -apple-system, "Segoe UI", Helvetica, Arial, sans-serif; }
  #app { display: flex; flex-direction: column; height: 100%; }
  #stage { position: relative; flex: 1; min-height: 0; }
  #view { position: absolute; inset: 0; width: 100%; height: 100%; display: block; cursor: grab; touch-action: none; }
  #view.dragging { cursor: grabbing; }
  .card { position: absolute; background: rgba(255, 255, 255, 0.93); border: 1px solid var(--line); border-radius: 8px; padding: 8px 12px; font-size: 13px; }
  #top { left: 12px; top: 10px; }
  #title { font-weight: 650; font-size: 14px; margin-bottom: 4px; }
  #legend { display: flex; gap: 12px; color: var(--ink2); flex-wrap: wrap; }
  #legend span, #counts span { display: inline-flex; align-items: center; gap: 5px; }
  i.d { width: 10px; height: 10px; border-radius: 50%; display: inline-block; }
  i.ring { background: #e9e7e1; border: 2px solid #d8d6cf; }
  i.push { background: none; border: 2.5px solid #d03b3b; }
  #info { right: 12px; top: 10px; min-width: 210px; display: none; color: var(--ink2); }
  #info h2 { font-size: 14px; margin: 0 0 2px; color: var(--ink); display: flex; justify-content: space-between; align-items: center; gap: 12px; }
  #info div { margin: 2px 0; }
  #info .now { color: var(--ink); font-weight: 600; }
  #close { border: 0; background: none; padding: 0 2px; font-size: 18px; line-height: 1; color: var(--ink3); width: auto; height: auto; }
  #loading { position: absolute; inset: 0; display: flex; align-items: center; justify-content: center; background: var(--bg); color: var(--ink2); }
  footer { border-top: 1px solid var(--line); padding: 8px 14px; background: var(--panel); display: flex; align-items: center; gap: 8px; }
  button { font: inherit; color: var(--ink); background: #fff; border: 1px solid #c9c7bf; border-radius: 7px; padding: 0; cursor: pointer;
           width: 32px; height: 30px; display: inline-flex; align-items: center; justify-content: center; }
  button:hover { background: #f3f2ee; }
  button.on { background: var(--accent); border-color: var(--accent); color: #fff; }
  button svg { width: 16px; height: 16px; fill: currentColor; }
  #play { width: 44px; }
  #time { flex: 1; min-width: 120px; accent-color: var(--accent); }
  #clock { font-weight: 650; font-variant-numeric: tabular-nums; white-space: nowrap; }
  #counts { color: var(--ink2); font-variant-numeric: tabular-nums; white-space: nowrap; display: inline-flex; gap: 10px; }
  #speed { color: var(--ink2); font-variant-numeric: tabular-nums; min-width: 64px; text-align: center; white-space: nowrap; }
  .sep { width: 1px; height: 20px; background: var(--line); margin: 0 2px; }
</style>
</head>
<body>
<div id="app">
  <div id="stage">
    <canvas id="view"></canvas>
    <div id="top" class="card">
      <div id="title"></div>
      <div id="legend">
        <span><i class="d" style="background:#2a78d6"></i>in place</span>
        <span><i class="d" style="background:#1baf7a"></i>arrived</span>
        <span><i class="d" style="background:#b2b0a8"></i>to leave</span>
        <span><i class="d" style="background:#eb6834"></i>moving</span>
        <span><i class="d ring"></i>target</span>
        <span id="lgPush" style="display:none" title="a module passing here pushed this one out of place"><i class="d push"></i>pushed</span>
        <span id="lgGave" style="display:none" title="a roll of it ended far short of its site, or it had no pivot to hold on to: it stays where it is, whatever the plan says"><i class="d" style="background:#96343c"></i>gave up</span>
      </div>
    </div>
    <div id="info" class="card"></div>
    <div id="loading">loading ...</div>
  </div>
  <footer>
    <button id="play" title="play / pause (space)" aria-label="play or pause"></button>
    <button id="restart" title="back to the start" aria-label="back to the start"><svg viewBox="0 0 16 16"><path d="M3 2.5h2v11H3zM13.5 2.5v11L6 8z"/></svg></button>
    <span class="sep"></span>
    <button id="slower" title="slower ( [ )" aria-label="slower"><svg viewBox="0 0 16 16"><path d="M3 7h10v2H3z"/></svg></button>
    <span id="speed"></span>
    <button id="faster" title="faster ( ] )" aria-label="faster"><svg viewBox="0 0 16 16"><path d="M7 3h2v4h4v2H9v4H7V9H3V7h4z"/></svg></button>
    <span class="sep"></span>
    <input id="time" type="range" min="0" max="10000" value="0" aria-label="time">
    <span id="clock"></span>
    <span id="counts"></span>
    <span class="sep"></span>
    <button id="fit" title="the whole structure (f)" aria-label="the whole structure"><svg viewBox="0 0 16 16"><path d="M2 2h5v1.6H3.6V7H2zM14 2v5h-1.6V3.6H9V2zM2 14V9h1.6v3.4H7V14zM14 14H9v-1.6h3.4V9H14z"/></svg></button>
    <button id="action" title="go to where modules are moving, and slow down (a)" aria-label="go to where modules are moving"><svg viewBox="0 0 16 16"><circle cx="8" cy="8" r="5.4" fill="none" stroke="currentColor" stroke-width="1.6"/><circle cx="8" cy="8" r="2"/></svg></button>
    <button id="follow" title="keep the selected module in the middle" aria-label="follow the selected module"><svg viewBox="0 0 16 16"><path fill-rule="evenodd" d="M7.2 1h1.6v3.1a4 4 0 0 1 3.1 3.1H15v1.6h-3.1a4 4 0 0 1-3.1 3.1V15H7.2v-3.1a4 4 0 0 1-3.1-3.1H1V7.2h3.1a4 4 0 0 1 3.1-3.1zM8 5.6a2.4 2.4 0 1 0 0 4.8 2.4 2.4 0 0 0 0-4.8z"/></svg></button>
  </footer>
</div>
<script>
/*RUN_DATA*/
</script>
<script>
(function () {
"use strict";
const S3 = Math.sqrt(3) / 2, TAU = 2 * Math.PI;
const WAIT = 0, KEPT = 1, ARRIVED = 2, MOVING = 3, GAVEUP = 4;
const BASE = [[178, 176, 168], [42, 120, 214], [27, 175, 122], [235, 104, 52], [150, 52, 60]];
const BG = [246, 245, 241], GHOST = [233, 231, 225], GHOST_RIM = [216, 214, 207], SHADOW = [205, 204, 199];
const DEPTH = 0.46, SHIFT = 58 * Math.PI / 180, COS = Math.cos(SHIFT), SIN = Math.sin(SHIFT);
const SPEEDS = [1, 5, 30, 120, 600, 3600, 6 * 3600, 86400, 7 * 86400, 30 * 86400];
const PHASE_TEXT = ["waiting", "magnet retracting", "magnet turning", "magnet extending", "rolling"];
const ICON = { play: '<svg viewBox="0 0 16 16"><path d="M4 2.5v11l9-5.5z"/></svg>', pause: '<svg viewBox="0 0 16 16"><path d="M3.5 2.5h3v11h-3zM9.5 2.5h3v11h-3z"/></svg>' };
const $ = id => document.getElementById(id);

function bytes(s) {
  const bin = atob(s), n = bin.length, u = new Uint8Array(n);
  for (let i = 0; i < n; i++) u[i] = bin.charCodeAt(i);
  return u;
}
function human(s) {
  if (s < 120) return s.toFixed(0) + " s";
  if (s < 7200) return (s / 60).toFixed(1) + " min";
  if (s < 172800) return (s / 3600).toFixed(1) + " h";
  if (s < 2 * 365 * 86400) return (s / 86400).toFixed(1) + " days";
  return (s / 86400 / 365).toFixed(1) + " years";
}
function clock(s) {
  s = Math.max(0, Math.floor(s));
  const d = Math.floor(s / 86400), h = Math.floor(s % 86400 / 3600), m = Math.floor(s % 3600 / 60), x = s % 60;
  const p = v => String(v).padStart(2, "0");
  return (d ? "day " + d + ", " : "") + p(h) + ":" + p(m) + ":" + p(x);
}
function big(n) {
  if (n >= 1e9) return (n / 1e9).toFixed(1) + " billion";
  if (n >= 1e6) return (n / 1e6).toFixed(1) + " million";
  return Math.round(n).toLocaleString("en-US");
}
const rgb = (c, f) => "rgb(" + c.map(v => Math.max(0, Math.min(255, Math.round(v * (f === undefined ? 1 : f))))).join(",") + ")";
const u32 = c => (255 << 24 | c[2] << 16 | c[1] << 8 | c[0]) >>> 0;

// ---------------------------------------------------------------- the run
let G, W, OFF, N, M, T, tRoll, tStroke, tRepoint, tSwitch;
)LSV"
R"LSV(let start, startHold, target, isTarget, keeper, mMod, mSrc, mDst, mDep, mArr, mHold, mFirst, mWait, sCode, sWait, sSup = null, supStep = 0, moveOf, byDep, byArr;
// motions that push a standing module out of place: the physics of each (RUN.slides), at which step each starts,
// and in time order when each is over and around which site it was
let slides = null, slideAt = null, slEnd = null, slPiv = null, slipMark = null, nSl = 0;
const shift = new Map();           // site -> where the module of that site really is right now (while it is being pushed)
// A run that goes on from where the modules really are (RUN.carry): a module that a motion has moved has a place of
// its own, in the coordinates of the lattice (pitches), and a direction of its magnet; RUN.ru* say when each changes.
// realF: 0 on its lattice site, 1 at realX, realY, 2 the same and it has given up (it stays there whatever the plan
// does with it afterwards; such modules are kept in `strays`, because they can be far from the site the plan has them on).
let carry = false, realF = null, realX = null, realY = null, realA = null, ruT = null, ruM = null, ruX = null, ruY = null, ruA = null, ruF = null,
    nRu = 0, maxOff = 0, stopT = -1;
const strays = new Set(), extra = [];             // extra: places (pitches) whose surroundings have to be drawn again
const offOf = m => !carry || !realF[m] || msite[m] < 0 ? 0 : Math.hypot(realX[m] - siteX(msite[m]), realY[m] - siteY(msite[m]));
const isOff = m => carry && (realF[m] === 2 || offOf(m) * RUN.pitchMm > RUN.slipMm);
function applyReal(k) {
  const m = ruM[k];
  if (realF[m]) extra.push(realX[m], realY[m]);
  realF[m] = ruF[k]; realX[m] = ruX[k]; realY[m] = ruY[k]; realA[m] = ruA[k];
  if (realF[m] === 2) strays.add(m);
  if (realF[m]) extra.push(realX[m], realY[m]);
  return m;
}
const PUSH = [208, 59, 59];
// the state at the time simT
let simT = 0, occ, msite, mcol, mhold, nDep = 0, nArr = 0;
const active = new Map();          // move index -> the decoded move of a module in transit
const DIRX = [], DIRY = [];
for (let k = 0; k < 6; k++) DIRX.push(Math.cos(k * Math.PI / 3)), DIRY.push(Math.sin(k * Math.PI / 3));

const siteX = s => (s % W + G.q0) + 0.5 * (Math.floor(s / W) + G.r0);
const siteY = s => S3 * (Math.floor(s / W) + G.r0);
function dirOf(delta) {
  for (let k = 0; k < 6; k++) if (OFF[k] === delta) return k;
  return -1;
}

function load() {
  G = RUN.grid; W = G.W; N = RUN.n; M = RUN.moves;
  OFF = [1, W, W - 1, -1, -W, -W + 1];
  tRoll = RUN.t.roll; tStroke = RUN.t.stroke; tRepoint = RUN.t.repoint; tSwitch = 2 * tStroke + tRepoint;
  const arr = (s, Type) => { const u = bytes(s); return new Type(u.buffer, 0, Math.floor(u.length / Type.BYTES_PER_ELEMENT)); };
  start = arr(RUN.start, Int32Array); startHold = arr(RUN.hold, Int8Array); target = arr(RUN.target, Int32Array);
  mMod = arr(RUN.mMod, Int32Array); mSrc = arr(RUN.mSrc, Int32Array); mDst = arr(RUN.mDst, Int32Array);
  mDep = arr(RUN.mDep, Float64Array); mArr = arr(RUN.mArr, Float64Array); mHold = arr(RUN.mHold, Int8Array);
  mFirst = arr(RUN.mFirst, Uint32Array); sCode = bytes(RUN.sCode);
  sWait = arr(RUN.sWait, RUN.waitBytes === 4 ? Float32Array : Float64Array);
  if (RUN.sSup) { sSup = bytes(RUN.sSup); supStep = RUN.supCap / 200; }   // how well the structure holds the pivot of each roll: 200 = supCap or more
  for (const k of ["start", "hold", "target", "mMod", "mSrc", "mDst", "mDep", "mArr", "mHold", "mFirst", "sCode", "sWait", "sSup"]) RUN[k] = null;
  T = RUN.info.robot_time_s || 0;
  for (let i = 0; i < M; i++) T = Math.max(T, mArr[i]);
  isTarget = new Uint8Array(W * G.H);
  for (let i = 0; i < target.length; i++) isTarget[target[i]] = 1;
  keeper = new Uint8Array(N);
  for (let i = 0; i < N; i++) keeper[i] = isTarget[start[i]];
  moveOf = new Int32Array(N).fill(-1);
  for (let i = 0; i < M; i++) moveOf[mMod[i]] = i;
  mWait = new Uint32Array(M + 1);                       // how many waits come before the first step of each move
  let w = 0, mi = 0;
  for (let i = 0, n = sCode.length; i <= n; i++) {
    while (mi <= M && mFirst[mi] === i) mWait[mi++] = w;
    if (i < n && sCode[i] & 128) w++;
  }
  const order = (key) => { const a = new Int32Array(M); for (let i = 0; i < M; i++) a[i] = i; return a.sort((x, y) => key[x] - key[y]); };
  byDep = order(mDep); byArr = order(mArr);
  if (RUN.carry) {
    carry = true;
    realF = new Uint8Array(N); realX = new Float32Array(N); realY = new Float32Array(N); realA = new Float32Array(N).fill(NaN);
    ruT = arr(RUN.ruT, Float64Array); ruM = arr(RUN.ruM, Uint32Array); ruX = arr(RUN.ruX, Float32Array); ruY = arr(RUN.ruY, Float32Array); ruA = arr(RUN.ruA, Float32Array);
    ruF = arr(RUN.ruF, Uint8Array);
    maxOff = Math.min(RUN.maxOff || 0, 3);
    if (RUN.stopT >= 0) { stopT = RUN.stopT; T = Math.min(T, stopT); }
    if (ruF.includes(2)) $("lgGave").style.display = "";
    RUN.ruT = RUN.ruM = RUN.ruX = RUN.ruY = RUN.ruA = RUN.ruF = null;
    $("lgPush").style.display = ""; $("lgPush").lastChild.textContent = "off the lattice"; $("lgPush").title = "more than " + RUN.slipMm + " mm from its lattice site";
  }
  if (RUN.slides && RUN.slides.length) {
    slides = RUN.slides;
    const st = arr(RUN.slStep, Uint32Array), id = arr(RUN.slId, Uint16Array), n = st.length;
    slideAt = new (slides.length > 65534 ? Uint32Array : Uint16Array)(sCode.length);   // per step: 0, or the number of the motion that starts there + 1
    for (let k = 0; k < n; k++) slideAt[st[k]] = id[k] + 1;
    // when each of them is over and around which site it was, in time order (for the marks)
    const hasOne = new Uint8Array(M), tEnd = new Float64Array(n), piv = new Int32Array(n);
    for (let k = 0; k < n; k++) {                        // the move each of them belongs to
      let lo = 0, hi = M - 1;
      while (lo < hi) { const mid = (lo + hi + 1) >> 1; if (mFirst[mid] <= st[k]) lo = mid; else hi = mid - 1; }
      hasOne[lo] = 1;
    }
    let c = 0;
    for (let mi = 0; mi < M; mi++) {
      if (!hasOne[mi]) continue;
      const d = decode(mi);
      for (const e of d.sl) { tEnd[c] = d.t0[e.i] + e.n * tRoll; piv[c++] = d.site[e.i] + OFF[d.hold[e.i]]; }
    }
    const ord = new Uint32Array(c);
    for (let k = 0; k < c; k++) ord[k] = k;
    ord.sort((x, y) => tEnd[x] - tEnd[y]);
    slEnd = new Float64Array(c); slPiv = new Int32Array(c);
    for (let k = 0; k < c; k++) { slEnd[k] = tEnd[ord[k]]; slPiv[k] = piv[ord[k]]; }
    if (!carry) { slipMark = new Uint8Array(W * G.H); $("lgPush").style.display = ""; }
    RUN.slStep = RUN.slId = null;
  }
  occ = new Int32Array(W * G.H); msite = new Int32Array(N); mcol = new Uint8Array(N); mhold = new Int8Array(N);
  let x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9;
  const grow = s => { const x = siteX(s), y = siteY(s); x0 = Math.min(x0, x); x1 = Math.max(x1, x); y0 = Math.min(y0, y); y1 = Math.max(y1, y); };
  for (let i = 0; i < N; i++) grow(start[i]);
  for (let i = 0; i < target.length; i++) grow(target[i]);
  box = { x0: x0 - 0.5, x1: x1 + 0.5, y0: y0 - 0.5, y1: y1 + 0.5 };
}

// every step of one move: when it starts, where the module is before it, which neighbour its magnet holds before it
function decode(mi) {
  const a = mFirst[mi], n = mFirst[mi + 1] - a;
  const t0 = new Float64Array(n), site = new Int32Array(n + 1), hold = new Int8Array(n + 1);
  let t = mDep[mi], s = mSrc[mi], h = startHold[mMod[mi]], wi = mWait[mi], rolls = 0, weakest = Infinity;
  for (let i = 0; i < n; i++) {
    const c = sCode[a + i];
    if (c & 128) t += sWait[wi++];
    t0[i] = t; site[i] = s; hold[i] = h;
    const d = c & 15;
    if (d < 6) { const piv = s + OFF[h]; s += OFF[d]; h = dirOf(piv - s); t += tRoll; rolls++; if (sSup) weakest = Math.min(weakest, sSup[a + i] * supStep); }
    else { h = d - 6; t += tSwitch; }
  }
  site[n] = s; hold[n] = h;
  let sl = null, pushMax = 0, stuck = 0, pushes = 0;
  if (slideAt) for (let i = 0; i < n; i++) {
    const id = slideAt[a + i] - 1;
    if (id < 0) continue;
)LSV"
R"LSV(    (sl = sl || []).push({ i, id, n: slides[id].u });
    pushMax = Math.max(pushMax, slides[id].push); if (!slides[id].ok) stuck++;
    if (slides[id].push > RUN.slipMm) pushes++;
  }
  return { mi, mod: mMod[mi], a, n, t0, site, hold, rolls, switches: n - rolls, weakest, sl, pushMax, stuck, pushes, slide: null, x: 0, y: 0, ang: 0, ext: 1, phase: 0, step: 0 };
}

// where a module in transit is at time t, and what its magnet does
function pose(mv, t) {
  let lo = 0, hi = mv.n - 1, i = -1;
  while (lo <= hi) { const mid = (lo + hi) >> 1; if (mv.t0[mid] <= t) { i = mid; lo = mid + 1; } else hi = mid - 1; }
  let s = mv.site[Math.max(i, 0)], h = mv.hold[Math.max(i, 0)];
  let x = siteX(s), y = siteY(s), ang = h >= 0 ? h * Math.PI / 3 : NaN, ext = 1, phase = 0;
  if (i >= 0) {
    const el = t - mv.t0[i], d = sCode[mv.a + i] & 15, s2 = mv.site[i + 1], h2 = mv.hold[i + 1];
    if (d < 6) {
      if (el < tRoll) {
        const p = s + OFF[h], px = siteX(p), py = siteY(p);
        const a0 = Math.atan2(y - py, x - px);
        let da = Math.atan2(siteY(s2) - py, siteX(s2) - px) - a0;
        da = ((da + Math.PI) % TAU + TAU) % TAU - Math.PI;
        const th = a0 + da * el / tRoll;
        x = px + Math.cos(th); y = py + Math.sin(th); ang = th + Math.PI; phase = 4;
      } else { x = siteX(s2); y = siteY(s2); ang = h2 * Math.PI / 3; }
    } else if (el < tStroke) { ext = 1 - el / tStroke; phase = 1; }
    else if (el < tStroke + tRepoint) {
      const f = (el - tStroke) / tRepoint, a1 = h2 * Math.PI / 3;
      let da = isNaN(ang) ? 0 : a1 - ang;
      da = ((da + Math.PI) % TAU + TAU) % TAU - Math.PI;
      ang = isNaN(ang) ? a1 : ang + da * f; ext = 0; phase = 2;
    } else if (el < tSwitch) { ang = h2 * Math.PI / 3; ext = (el - tStroke - tRepoint) / tStroke; phase = 3; }
    else ang = h2 * Math.PI / 3;
  }
  mv.slide = null;
  if (mv.sl && phase === 4) for (const e of mv.sl) {
    if (i < e.i || i >= e.i + e.n) continue;
    const sld = slides[e.id], tr = sld.tr[0], f = ((i - e.i) * tRoll + (t - mv.t0[i])) / (e.n * tRoll) * (tr.x.length - 1);
    const k = Math.min(tr.x.length - 2, Math.floor(f)), w = f - k, piv = mv.site[e.i] + OFF[mv.hold[e.i]];
    x = siteX(piv) + tr.x[k] + (tr.x[k + 1] - tr.x[k]) * w; y = siteY(piv) + tr.y[k] + (tr.y[k + 1] - tr.y[k]) * w;
    if (tr.a[k] !== null && tr.a[k + 1] !== null) ang = tr.a[k] + (tr.a[k + 1] - tr.a[k]) * w;
    mv.slide = { sld, piv, k, w, frac: f / (tr.x.length - 1), real: e.n * tRoll / sld.s };
    break;
  }
  if (carry && !mv.slide && realF[mv.mod]) {             // between its motions it is where the last one left it
    x = realX[mv.mod]; y = realY[mv.mod];
    if (!isNaN(realA[mv.mod]) && (realF[mv.mod] === 2 || (phase <= 1 && !isNaN(ang)))) ang = realA[mv.mod];
  }
  mv.x = x; mv.y = y; mv.ang = ang; mv.ext = ext; mv.phase = phase; mv.step = Math.max(i, 0);
  return mv;
}

// ---------------------------------------------------------------- time
let staticDirty = true;            // the picture of the modules that stand still has to be drawn again
const changed = [];                // sites whose picture changed since the last frame

function rebuild(t) {
  occ.fill(-1); active.clear();
  for (let i = 0; i < N; i++) { msite[i] = start[i]; occ[start[i]] = i; mcol[i] = keeper[i] ? KEPT : WAIT; mhold[i] = startHold[i]; }
  for (let i = 0; i < M; i++) {
    if (mDep[i] > t) continue;
    const m = mMod[i];
    if (occ[mSrc[i]] === m) occ[mSrc[i]] = -1;         // (a module can have several moves, and another one may stand there by now)
    if (mArr[i] <= t) { msite[m] = mDst[i]; occ[mDst[i]] = m; mcol[m] = isTarget[mDst[i]] ? ARRIVED : WAIT; mhold[m] = mHold[i]; }
    else { msite[m] = -1; active.set(i, decode(i)); }
  }
  const count = (order, key) => { let lo = 0, hi = M; while (lo < hi) { const mid = (lo + hi) >> 1; if (key[order[mid]] <= t) lo = mid + 1; else hi = mid; } return lo; };
  nDep = count(byDep, mDep); nArr = count(byArr, mArr);
  if (slEnd) {
    if (slipMark) slipMark.fill(0);
    let lo = 0, hi = slEnd.length;
    while (lo < hi) { const mid = (lo + hi) >> 1; if (slEnd[mid] <= t) lo = mid + 1; else hi = mid; }
    nSl = lo;
    if (slipMark) for (let k = 0; k < nSl; k++) if (slipMark[slPiv[k]] < 255) slipMark[slPiv[k]]++;
  }
  if (carry) {
    realF.fill(0); realA.fill(NaN); strays.clear();
    for (nRu = 0; nRu < ruT.length && ruT[nRu] <= t; nRu++) applyReal(nRu);
    extra.length = 0;
  }
  simT = t; staticDirty = true; changed.length = 0;
}

function setTime(t) {
  t = Math.max(0, Math.min(T, t));
  if (t < simT) { rebuild(t); return; }
  let events = 0;
  while (nDep < M && mDep[byDep[nDep]] <= t) {
    const i = byDep[nDep++], m = mMod[i];
    occ[mSrc[i]] = -1; msite[m] = -1; active.set(i, decode(i)); changed.push(mSrc[i]); events++;
    if (events > 3000) { rebuild(t); return; }
  }
  while (nArr < M && mArr[byArr[nArr]] <= t) {
    const i = byArr[nArr++], m = mMod[i];
    active.delete(i); occ[mDst[i]] = m; msite[m] = mDst[i]; mcol[m] = isTarget[mDst[i]] ? ARRIVED : WAIT; mhold[m] = mHold[i]; changed.push(mDst[i]); events++;
    if (carry && realF[m]) extra.push(realX[m], realY[m]);
    if (events > 3000) { rebuild(t); return; }
  }
  if (slEnd) while (nSl < slEnd.length && slEnd[nSl] <= t) {
    if (slipMark && slipMark[slPiv[nSl]] < 255) slipMark[slPiv[nSl]]++;
    changed.push(slPiv[nSl++]);
  }
  if (carry) while (nRu < ruT.length && ruT[nRu] <= t) {
    const m = applyReal(nRu++);
    if (msite[m] >= 0) changed.push(msite[m]);
  }
  simT = t;
}

// ---------------------------------------------------------------- the camera and the pictures of one module
const canvas = $("view"), ctx = canvas.getContext("2d");
let still = document.createElement("canvas"), sctx = still.getContext("2d");       // the modules that stand still
let spare = document.createElement("canvas"), spareCtx = spare.getContext("2d");
let dpr = 1, cw = 0, ch = 0, box = null, dotImg = null;
const cam = { x: 0, y: 0, p: 10 };          // centre in lattice units, pixels per module (CSS pixels)
let P = 10, R = 5, spr = null;              // the same in device pixels; the pictures for this size
const dots = () => P < 5;

const SX = x => (x - cam.x) * P + cw / 2, SY = y => ch / 2 - (y - cam.y) * P;

function makeSprites() {
  P = cam.p * dpr; R = P / 2 - (P >= 9 ? 0.45 : 0);
  if (dots()) { spr = { glow: glowSprite() }; return; }
  const L = DEPTH * P, ax = L * COS, ay = L * SIN, pad = 2;
  const w = Math.ceil(2 * R + ax) + 2 * pad, h = Math.ceil(2 * R + ay) + 2 * pad, ox = R + pad, oy = h - R - pad;
  const mk = (ww, hh) => { const c = document.createElement("canvas"); c.width = Math.max(1, Math.ceil(ww)); c.height = Math.max(1, Math.ceil(hh)); return c; };
  spr = { w, h, ox, oy, body: [], mag: [], magO: R + 1 };
  for (let c = 0; c < BASE.length; c++) {
    const cv = mk(w, h), g = cv.getContext("2d"), col = BASE[c];
    // the side: lit from the upper left
    let gr = g.createLinearGradient(ox - R * SIN, oy - R * COS, ox + R * SIN, oy + R * COS);
    gr.addColorStop(0, rgb(col, 0.80)); gr.addColorStop(0.25, rgb(col, 0.70)); gr.addColorStop(0.5, rgb(col, 0.55));
    gr.addColorStop(0.75, rgb(col, 0.40)); gr.addColorStop(1, rgb(col, 0.31));
    g.fillStyle = gr;
    g.beginPath();
    g.moveTo(ox - R * SIN, oy - R * COS); g.lineTo(ox + ax - R * SIN, oy - ay - R * COS);
    g.lineTo(ox + ax + R * SIN, oy - ay + R * COS); g.lineTo(ox + R * SIN, oy + R * COS); g.closePath(); g.fill();
    g.beginPath(); g.arc(ox + ax, oy - ay, R, 0, TAU); g.fill();
    if (P >= 10) {
      g.strokeStyle = "rgba(0,0,0,0.22)"; g.lineWidth = Math.max(1, 0.07 * R);
      g.beginPath(); g.arc(ox + ax, oy - ay, R - g.lineWidth / 2, -SHIFT - Math.PI / 2, -SHIFT + Math.PI / 2); g.stroke();
    }
    // the face
    gr = g.createLinearGradient(ox - 0.7 * R, oy - 0.7 * R, ox + 0.7 * R, oy + 0.7 * R);
    gr.addColorStop(0, rgb(col, 1.11)); gr.addColorStop(1, rgb(col, 0.89));
)LSV"
R"LSV(    g.fillStyle = gr; g.beginPath(); g.arc(ox, oy, R, 0, TAU); g.fill();
    if (P >= 7) { g.strokeStyle = rgb(col, 0.70); g.lineWidth = 0.13 * R; g.beginPath(); g.arc(ox, oy, R - 0.065 * R, 0, TAU); g.stroke(); }
    if (P >= 10) {
      const hx = ox - 0.30 * R, hy = oy - 0.36 * R;
      gr = g.createRadialGradient(hx, hy, 0, hx, hy, 0.62 * R);
      gr.addColorStop(0, "rgba(255,255,255,0.30)"); gr.addColorStop(1, "rgba(255,255,255,0)");
      g.save(); g.beginPath(); g.arc(ox, oy, 0.87 * R, 0, TAU); g.clip(); g.fillStyle = gr; g.fillRect(ox - R, oy - R, 2 * R, 2 * R); g.restore();
    }
    if (P >= 16) { g.fillStyle = rgb(col, 0.60); g.beginPath(); g.arc(ox, oy, 0.16 * R, 0, TAU); g.fill(); }
    spr.body.push(cv);
    // the magnet at the rim, for each of the six directions
    const row = [];
    if (P >= 22) for (let d = 0; d < 6; d++) { const m = mk(2 * R + 2, 2 * R + 2); magnet(m.getContext("2d"), R + 1, R + 1, d * Math.PI / 3, 1, c); row.push(m); }
    spr.mag.push(row);
  }
  // an empty target site
  const gh = mk(2 * R + 2, 2 * R + 2), gg = gh.getContext("2d");
  gg.fillStyle = rgb(GHOST); gg.beginPath(); gg.arc(R + 1, R + 1, 0.84 * R, 0, TAU); gg.fill();
  if (P >= 7) { gg.strokeStyle = rgb(GHOST_RIM); gg.lineWidth = 0.14 * R; gg.beginPath(); gg.arc(R + 1, R + 1, 0.77 * R, 0, TAU); gg.stroke(); }
  spr.ghost = gh;
  // the shadow on the paper
  const sr = 1.3 * R, sh = mk(2 * sr + 2, 2 * sr + 2), sg = sh.getContext("2d");
  const gr = sg.createRadialGradient(sr + 1, sr + 1, 0.8 * R, sr + 1, sr + 1, sr);
  gr.addColorStop(0, "rgba(" + SHADOW.join(",") + ",1)"); gr.addColorStop(1, "rgba(" + SHADOW.join(",") + ",0)");
  sg.fillStyle = gr; sg.fillRect(0, 0, sh.width, sh.height);
  spr.shadow = sh; spr.shO = sr + 1; spr.shX = 0.30 * P; spr.shY = 0.42 * P;
}

function glowSprite() {
  const rad = Math.max(6, Math.round(2.2 * P + 4)), c = document.createElement("canvas");
  c.width = c.height = 2 * rad + 1;
  const g = c.getContext("2d"), gr = g.createRadialGradient(rad, rad, 0, rad, rad, rad);
  gr.addColorStop(0, "rgba(235,104,52,0.75)"); gr.addColorStop(0.35, "rgba(235,104,52,0.35)"); gr.addColorStop(1, "rgba(235,104,52,0)");
  g.fillStyle = gr; g.fillRect(0, 0, c.width, c.height);
  g.fillStyle = rgb(BASE[MOVING]); g.beginPath(); g.arc(rad, rad, Math.max(1.5, 0.8 * P), 0, TAU); g.fill();
  c.rad = rad;
  return c;
}

// the magnet of a module whose face has its centre at (cx, cy): a slot from the hub to the rim and the magnet block in it
function magnet(g, cx, cy, ang, ext, c) {
  const ca = Math.cos(ang), sa = -Math.sin(ang);
  g.strokeStyle = rgb(BASE[c], 0.52); g.lineWidth = 0.17 * R; g.lineCap = "butt";
  g.beginPath(); g.moveTo(cx + 0.10 * R * ca, cy + 0.10 * R * sa); g.lineTo(cx + 0.86 * R * ca, cy + 0.86 * R * sa); g.stroke();
  const d = (0.30 + 0.46 * ext) * R;
  g.save(); g.translate(cx + d * ca, cy + d * sa); g.rotate(Math.atan2(sa, ca));
  g.fillStyle = "#fafaf8"; g.fillRect(-0.12 * R, -0.15 * R, 0.24 * R, 0.30 * R); g.restore();
}

// ---------------------------------------------------------------- drawing
// the sites whose centre lies in a rectangle of the lattice plane
function eachSite(wx0, wy0, wx1, wy1, f) {
  const ra = Math.max(G.r0, Math.ceil(wy0 / S3)), rb = Math.min(G.r0 + G.H - 1, Math.floor(wy1 / S3));
  for (let r = ra; r <= rb; r++) {
    const qa = Math.max(G.q0, Math.ceil(wx0 - r / 2)), qb = Math.min(G.q0 + W - 1, Math.floor(wx1 - r / 2));
    const rowStart = (r - G.r0) * W - G.q0;
    for (let q = qa; q <= qb; q++) f(rowStart + q, q + r / 2, r * S3);
  }
}

// everything inside a rectangle of the picture, drawn again from the state (device pixels)
function drawRegion(g, x0, y0, x1, y1, withMovers) {
  g.save(); g.beginPath(); g.rect(x0, y0, x1 - x0, y1 - y0); g.clip();
  g.fillStyle = rgb(BG); g.fillRect(x0, y0, x1 - x0, y1 - y0);
  const m = 1.5 + maxOff;                              // a module reaches this many pitches into its surroundings
  const wx0 = (x0 - cw / 2) / P + cam.x - m, wx1 = (x1 - cw / 2) / P + cam.x + m;
  const wy0 = cam.y - (y1 - ch / 2) / P - m, wy1 = cam.y - (y0 - ch / 2) / P + m;
  const list = [];
  eachSite(wx0, wy0, wx1, wy1, (s, x, y) => {
    const mod = occ[s];
    if (mod >= 0) {
      if (carry && realF[mod] === 2) {                 // it is not here (see the strays below): the site is empty
        if (isTarget[s]) g.drawImage(spr.ghost, SX(x) - R - 1, SY(y) - R - 1);
        return;
      }
      const sh = withMovers && shift.size ? shift.get(s) : undefined, mark = carry ? isOff(mod) : slipMark ? slipMark[s] : 0;
      if (sh) list.push({ x: SX(sh.x), y: SY(sh.y), c: mcol[mod], h: -1, ang: sh.ang, key: sh.x * COS + sh.y * SIN, mv: null, mark });
      else if (carry && realF[mod]) {
        const rx = realX[mod], ry = realY[mod], a = realA[mod];
        list.push({ x: SX(rx), y: SY(ry), c: mcol[mod], h: isNaN(a) ? mhold[mod] : -1, ang: isNaN(a) ? undefined : a, key: rx * COS + ry * SIN, mv: null, mark });
      } else list.push({ x: SX(x), y: SY(y), c: mcol[mod], h: mhold[mod], key: x * COS + y * SIN, mv: null, mark });
    } else if (isTarget[s]) g.drawImage(spr.ghost, SX(x) - R - 1, SY(y) - R - 1);
  });
  for (const mod of strays) {                           // the modules that gave up and stand somewhere else than the plan has them
    if (msite[mod] < 0) continue;                       // (still on its way by the plan: it is drawn with the moving ones)
    const sh = withMovers && shift.size ? shift.get(msite[mod]) : undefined;
    const rx = sh ? sh.x : realX[mod], ry = sh ? sh.y : realY[mod], a = sh ? sh.ang : realA[mod];
    if (rx >= wx0 && rx <= wx1 && ry >= wy0 && ry <= wy1)
      list.push({ x: SX(rx), y: SY(ry), c: GAVEUP, h: -1, ang: isNaN(a) ? undefined : a, key: rx * COS + ry * SIN, mv: null, mark: 0 });
  }
  if (withMovers) for (const mv of active.values())
    if (mv.x >= wx0 && mv.x <= wx1 && mv.y >= wy0 && mv.y <= wy1)
      list.push({ x: SX(mv.x), y: SY(mv.y), c: carry && realF[mv.mod] === 2 ? GAVEUP : MOVING, h: -1, key: mv.x * COS + mv.y * SIN, mv });
  paint(g, list, withMovers);
  g.restore();
}

function paint(g, list, sort) {
  if (sort) list.sort((a, b) => a.key - b.key);        // far to near; the lattice order is already one
  if (P >= 12) {
    g.globalCompositeOperation = "darken";
    for (const o of list) g.drawImage(spr.shadow, o.x + spr.shX - spr.shO, o.y + spr.shY - spr.shO);
    g.globalCompositeOperation = "source-over";
  }
  for (const o of list) g.drawImage(spr.body[o.c], o.x - spr.ox, o.y - spr.oy);
  if (P >= 22) for (const o of list) {
    if (o.mv) { if (!isNaN(o.mv.ang)) magnet(g, o.x, o.y, o.mv.ang, o.mv.ext, MOVING); }
    else if (o.ang !== undefined) { if (o.ang !== null && !isNaN(o.ang)) magnet(g, o.x, o.y, o.ang, 1, o.c); }
    else if (o.h >= 0) g.drawImage(spr.mag[o.c][o.h], o.x - spr.magO, o.y - spr.magO);
  }
  for (const o of list) if (o.mark) {                    // a module passing here pushed this one out of place: a red ring
    g.strokeStyle = rgb(PUSH); g.lineWidth = Math.max(1.5, 0.16 * R);
    g.beginPath(); g.arc(o.x, o.y, Math.max(1.5, 0.60 * R), 0, TAU); g.stroke();
  }
}

function drawStill() {
  if (still.width !== cw || still.height !== ch) { still.width = cw; still.height = ch; }
  if (!dots()) { drawRegion(sctx, 0, 0, cw, ch, false); return; }
  // tiny modules: one coloured block each, in the order of the lattice
  if (!dotImg || dotImg.width !== cw || dotImg.height !== ch) dotImg = sctx.createImageData(cw, ch);
  const img = dotImg, px = new Uint32Array(img.data.buffer), b = Math.max(1, Math.ceil(P));
  px.fill(u32(BG));
  const gh = u32(GHOST), cols = BASE.map(c => u32(c)), red = u32(PUSH);
  eachSite((0 - cw / 2) / P + cam.x - 2, cam.y - (ch / 2) / P - 2, (cw / 2) / P + cam.x + 2, cam.y + (ch / 2) / P + 2, (s, x, y) => {
    const mod = occ[s], colour = mod >= 0 ? ((carry ? isOff(mod) : slipMark && slipMark[s]) ? red : cols[mcol[mod]]) : isTarget[s] ? gh : 0;
    if (!colour) return;
)LSV"
R"LSV(    const X = Math.round(SX(x) - b / 2), Y = Math.round(SY(y) - b / 2);
    const xa = Math.max(0, X), xb = Math.min(cw, X + b), ya = Math.max(0, Y), yb = Math.min(ch, Y + b);
    for (let j = ya; j < yb; j++) { const o = j * cw; for (let i = xa; i < xb; i++) px[o + i] = colour; }
  });
  sctx.putImageData(img, 0, 0);
}

function siteBox(s) {                                   // the part of the picture a module on this site can touch
  const x = SX(siteX(s)), y = SY(siteY(s));
  const e = (1.4 + maxOff) * P;
  return [Math.floor(x - e), Math.floor(y - e), Math.ceil(x + e), Math.ceil(y + e)];
}

function updateStill() {
  if (staticDirty || changed.length + extra.length > 1500) { drawStill(); staticDirty = false; changed.length = 0; extra.length = 0; return; }
  if (extra.length && !dots()) {                       // around the real places that changed
    const e = 1.4 * P;
    for (let k = 0; k < extra.length; k += 2) {
      const x = SX(extra[k]), y = SY(extra[k + 1]), r = [Math.floor(x - e), Math.floor(y - e), Math.ceil(x + e), Math.ceil(y + e)];
      if (r[2] > 0 && r[3] > 0 && r[0] < cw && r[1] < ch) drawRegion(sctx, Math.max(0, r[0]), Math.max(0, r[1]), Math.min(cw, r[2]), Math.min(ch, r[3]), false);
    }
  }
  extra.length = 0;
  if (!changed.length) return;
  if (dots()) {
    const b = Math.max(1, Math.ceil(P));
    for (const s of changed) {                         // the block of this site again, with what its neighbours cover of it
      const wx = siteX(s), wy = siteY(s), X = Math.round(SX(wx) - b / 2), Y = Math.round(SY(wy) - b / 2);
      sctx.save(); sctx.beginPath(); sctx.rect(X, Y, b, b); sctx.clip();
      sctx.fillStyle = rgb(BG); sctx.fillRect(X, Y, b, b);
      eachSite(wx - 1.6, wy - 1.6, wx + 1.6, wy + 1.6, (s2, x, y) => {
        const mod = occ[s2];
        if (mod < 0 && !isTarget[s2]) return;
        sctx.fillStyle = mod >= 0 ? rgb((carry ? isOff(mod) : slipMark && slipMark[s2]) ? PUSH : BASE[mcol[mod]]) : rgb(GHOST);
        sctx.fillRect(Math.round(SX(x) - b / 2), Math.round(SY(y) - b / 2), b, b);
      });
      sctx.restore();
    }
  } else for (const s of changed) {
    const r = siteBox(s);
    if (r[2] > 0 && r[3] > 0 && r[0] < cw && r[1] < ch) drawRegion(sctx, Math.max(0, r[0]), Math.max(0, r[1]), Math.min(cw, r[2]), Math.min(ch, r[3]), false);
  }
  changed.length = 0;
}

let selected = -1, following = false, route = null;

function draw() {
  updateStill();
  ctx.drawImage(still, 0, 0);
  shift.clear();
  for (const mv of active.values()) {
    pose(mv, simT);
    if (!mv.slide) continue;
    const s = mv.slide, px = siteX(s.piv), py = siteY(s.piv);
    let x0 = mv.x, x1 = mv.x, y0 = mv.y, y1 = mv.y;
    for (let j = 1; j < s.sld.tr.length; j++) {
      const tr = s.sld.tr[j], site = s.piv + tr.q + tr.r * W, fk = s.frac * (tr.x.length - 1), k = Math.max(0, Math.min(tr.x.length - 2, Math.floor(fk))), w = fk - k;
      const x = px + tr.x[k] + (tr.x[k + 1] - tr.x[k]) * w, y = py + tr.y[k] + (tr.y[k + 1] - tr.y[k]) * w;
      const a = tr.a[k] === null || tr.a[k + 1] === null ? NaN : tr.a[k] + (tr.a[k + 1] - tr.a[k]) * w;
      shift.set(site, { x, y, ang: a });
      const xa = px + tr.x[0], ya = py + tr.y[0];        // where it stood when the motion began
      x0 = Math.min(x0, x, xa); x1 = Math.max(x1, x, xa); y0 = Math.min(y0, y, ya); y1 = Math.max(y1, y, ya);
    }
    s.box = [x0, y0, x1, y1];
  }
  if (dots()) {
    const gl = spr.glow;
    for (const mv of active.values()) {
      const x = SX(mv.x), y = SY(mv.y);
      if (x > -gl.rad && y > -gl.rad && x < cw + gl.rad && y < ch + gl.rad) ctx.drawImage(gl, Math.round(x) - gl.rad, Math.round(y) - gl.rad);
    }
  } else {
    for (const mv of active.values()) {
      const x = SX(mv.x), y = SY(mv.y);
      if (mv.slide) {                                    // everything that is being pushed, where it was and where it is
        const b = mv.slide.box, ax = SX(b[0]) - 1.4 * P, bx = SX(b[2]) + 1.4 * P, ay = SY(b[3]) - 1.4 * P, by = SY(b[1]) + 1.4 * P;
        if (bx > 0 && by > 0 && ax < cw && ay < ch) drawRegion(ctx, Math.max(0, Math.floor(ax)), Math.max(0, Math.floor(ay)), Math.min(cw, Math.ceil(bx)), Math.min(ch, Math.ceil(by)), true);
        continue;
      }
      if (x < -2 * P || y < -2 * P || x > cw + 2 * P || y > ch + 2 * P) continue;
      drawRegion(ctx, Math.max(0, Math.floor(x - 1.4 * P)), Math.max(0, Math.floor(y - 1.4 * P)), Math.min(cw, Math.ceil(x + 1.4 * P)), Math.min(ch, Math.ceil(y + 1.4 * P)), true);
    }
  }
  if (RUN.groups) drawGroups();
  if (selected >= 0) drawSelection();
}

// several groups on the floor: under each its number, how many modules it has and what it turns into
function drawGroups() {
  ctx.save();
  ctx.font = Math.round(12 * dpr) + "px system-ui, -apple-system, 'Segoe UI', Helvetica, Arial, sans-serif";
  ctx.textAlign = "center"; ctx.textBaseline = "top";
  for (let k = 0; k < RUN.groups.length; k++) {
    const g = RUN.groups[k], xa = SX(g.x0), xb = SX(g.x1), y = SY(g.y0) + 0.75 * P + 4 * dpr;
    if (xb < 0 || xa > cw || y > ch || y < -20 * dpr) continue;
    const room = xb - xa + 3 * P, done = simT >= g.t - 1e-9;
    let text = (k + 1) + " · " + g.n + " modules · " + g.name + (done ? " · done" : "");
    if (ctx.measureText(text).width > room) text = (k + 1) + " · " + g.n + (done ? " · done" : "");
    if (ctx.measureText(text).width > room) text = String(k + 1);
    ctx.fillStyle = done ? "#8c8a84" : "#52514e";
    ctx.fillText(text, (xa + xb) / 2, y);
  }
  ctx.restore();
}
const groupOf = m => { if (!RUN.groups) return -1; let k = 0; while (k + 1 < RUN.groups.length && m >= RUN.groups[k + 1].first) k++; return k; };

function modulePlace(m) {                               // where a module is right now
  if (carry && realF[m] && (msite[m] >= 0 || realF[m] === 2)) return [realX[m], realY[m]];
  if (msite[m] >= 0) return [siteX(msite[m]), siteY(msite[m])];
  const mv = active.get(moveOf[m]);
  return mv ? [mv.x, mv.y] : null;
}

function drawSelection() {
  const at = modulePlace(selected);
  if (route && route.n) {
    ctx.save(); ctx.lineWidth = Math.max(1.5, 1.5 * dpr); ctx.strokeStyle = "rgba(11,11,11,0.55)"; ctx.setLineDash([5 * dpr, 4 * dpr]); ctx.lineJoin = "round";
    ctx.beginPath();
    let last = -1;
    for (let i = 0; i <= route.n; i++) {
      const s = route.site[i];
      if (s === last) continue;
      last = s;
      if (i === 0) ctx.moveTo(SX(siteX(s)), SY(siteY(s))); else ctx.lineTo(SX(siteX(s)), SY(siteY(s)));
    }
    ctx.stroke(); ctx.setLineDash([]);
    if (sSup) {                                          // rolls whose pivot is not held well enough, or is pushed out of place: red
      const need = RUN.info.min_support || 0;
      const pushing = i => { if (route.sl) for (const e of route.sl) if (i >= e.i && i < e.i + e.n) return true; return false; };
      ctx.strokeStyle = "#c0392b"; ctx.lineWidth = Math.max(3, 3 * dpr); ctx.lineCap = "round";
      ctx.beginPath();
      for (let i = 0; i < route.n; i++) {
        if ((sCode[route.a + i] & 15) >= 6 || (sSup[route.a + i] * supStep >= need - 1e-9 && !pushing(i))) continue;
        ctx.moveTo(SX(siteX(route.site[i])), SY(siteY(route.site[i]))); ctx.lineTo(SX(siteX(route.site[i + 1])), SY(siteY(route.site[i + 1])));
      }
      ctx.stroke();
    }
    const d = route.site[route.n];
    ctx.strokeStyle = rgb(BASE[ARRIVED], 0.8); ctx.lineWidth = Math.max(2, 2 * dpr);
    ctx.beginPath(); ctx.arc(SX(siteX(d)), SY(siteY(d)), Math.max(R + 3, 5 * dpr), 0, TAU); ctx.stroke();
    ctx.restore();
  }
  if (at) {
    ctx.save(); ctx.strokeStyle = "#0b0b0b"; ctx.lineWidth = Math.max(2, 2 * dpr);
    ctx.beginPath(); ctx.arc(SX(at[0]), SY(at[1]), Math.max(R + 2, 6 * dpr), 0, TAU); ctx.stroke(); ctx.restore();
  }
}

// ---------------------------------------------------------------- the camera
function resize() {
  const r = canvas.getBoundingClientRect();
  dpr = window.devicePixelRatio || 1;
)LSV"
R"LSV(  cw = Math.max(50, Math.round(r.width * dpr)); ch = Math.max(50, Math.round(r.height * dpr));
  canvas.width = cw; canvas.height = ch;
  makeSprites(); staticDirty = true;
}
// move the camera by whole pixels: the picture of the standing modules is shifted, only the new edges are drawn
function panTo(nx, ny) {
  const kx = Math.round((nx - cam.x) * P), ky = Math.round((ny - cam.y) * P);
  if (!kx && !ky) return;
  cam.x += kx / P; cam.y += ky / P;
  if (staticDirty || dots() || still.width !== cw || still.height !== ch || Math.abs(kx) > cw * 0.7 || Math.abs(ky) > ch * 0.7) { staticDirty = true; return; }
  const dx = -kx, dy = ky;                             // the picture moves the other way (y of the lattice points up)
  if (spare.width !== cw || spare.height !== ch) { spare.width = cw; spare.height = ch; }
  spareCtx.globalCompositeOperation = "copy"; spareCtx.drawImage(still, dx, dy); spareCtx.globalCompositeOperation = "source-over";
  [still, spare] = [spare, still]; [sctx, spareCtx] = [spareCtx, sctx];
  if (dx > 0) drawRegion(sctx, 0, 0, dx, ch, false); else if (dx < 0) drawRegion(sctx, cw + dx, 0, cw, ch, false);
  if (dy > 0) drawRegion(sctx, 0, 0, cw, dy, false); else if (dy < 0) drawRegion(sctx, 0, ch + dy, cw, ch, false);
}
const TOP = 78;                                          // room for the title and the colours, in CSS pixels
function fitPitch() { return Math.min(cw / dpr / (box.x1 - box.x0 + 4), (ch / dpr - TOP) / (box.y1 - box.y0 + 3)); }
function fit() {
  cam.p = Math.min(90, fitPitch());
  cam.x = (box.x0 + box.x1) / 2 + 0.3; cam.y = (box.y0 + box.y1) / 2 + TOP / 2 / cam.p;
  makeSprites(); staticDirty = true;
}
function zoomAt(cssX, cssY, factor) {
  const p = Math.max(Math.min(fitPitch() * 0.6, 4), Math.min(140, cam.p * factor));
  const wx = (cssX * dpr - cw / 2) / P + cam.x, wy = cam.y - (cssY * dpr - ch / 2) / P;
  cam.p = p; makeSprites();
  cam.x = wx - (cssX * dpr - cw / 2) / P; cam.y = wy + (cssY * dpr - ch / 2) / P;
  staticDirty = true;
}
function pick(cssX, cssY) {
  const wx = (cssX * dpr - cw / 2) / P + cam.x, wy = cam.y - (cssY * dpr - ch / 2) / P;
  let best = -1, bd = dots() ? Math.pow(Math.max(0.6, 5 / cam.p), 2) : 0.3;
  for (const mv of active.values()) { const d = (mv.x - wx) ** 2 + (mv.y - wy) ** 2; if (d < bd) { bd = d; best = mv.mod; } }
  if (best >= 0) return best;
  eachSite(wx - 1, wy - 1, wx + 1, wy + 1, (s, x, y) => { const d = (x - wx) ** 2 + (y - wy) ** 2; if (d < bd && occ[s] >= 0) { bd = d; best = occ[s]; } });
  return best;
}
function goToAction() {                                  // the place with the most modules in transit, large enough to see them
  if (!active.size) { if (nDep < M) seek(mDep[byDep[nDep]] + 1); else return; }
  for (const mv of active.values()) pose(mv, simT);
  const p = Math.max(cam.p, 30), wv = cw / dpr / p, hv = ch / dpr / p, cell = Math.max(2, Math.min(wv, hv) / 2), bins = new Map();
  for (const mv of active.values()) {
    const k = Math.floor(mv.x / cell) + "," + Math.floor(mv.y / cell);
    const b = bins.get(k) || { n: 0, x: 0, y: 0 };
    b.n++; b.x += mv.x; b.y += mv.y; bins.set(k, b);
  }
  let top = null;
  for (const b of bins.values()) if (!top || b.n > top.n) top = b;
  if (!top) return;
  cam.x = top.x / top.n; cam.y = top.y / top.n; cam.p = p; makeSprites(); staticDirty = true;
  if (speed > 1) setSpeed(Math.min(speedIndex, 2));
  following = false;
}

// ---------------------------------------------------------------- the controls
let playing = false, speedIndex = 3, speed = 120, lastFrame = 0, lastHud = 0;

function setSpeed(i) {
  speedIndex = Math.max(0, Math.min(SPEEDS.length - 1, i)); speed = SPEEDS[speedIndex];
  $("speed").textContent = big(speed) + "×";
  $("speed").title = "1 s here = " + human(speed) + " on the real robot";
}
function setPlaying(on) {
  if (on && simT >= T) seek(0);
  playing = on; $("play").innerHTML = on ? ICON.pause : ICON.play; $("play").classList.toggle("on", on);
}
function seek(t) { rebuild(Math.max(0, Math.min(T, t))); }

function select(m) {
  selected = m; route = null; following = following && m >= 0;
  if (m >= 0 && moveOf[m] >= 0) route = active.get(moveOf[m]) || decode(moveOf[m]);
  $("info").style.display = m >= 0 ? "block" : "none";
  hud(true);
}

function infoText() {
  const m = selected, mi = moveOf[m];
  let h = "<h2>Module " + m + "<button id='close' title='close' aria-label='close'>×</button></h2>";
  if (RUN.groups) { const k = groupOf(m); h += "<div>group " + (k + 1) + " · " + RUN.groups[k].name + "</div>"; }
  const offLine = !carry ? "" : realF[m] === 2 ? "<div style='color:#c0392b;font-weight:600' title='a roll of it ended far short of its site, or it had no pivot to hold on to: it stays where it is'>gave up · stays here</div>"
                : "<div title='where it really is now, from its lattice site'" + (isOff(m) ? " style='color:#c0392b;font-weight:600'" : "") + ">" + (offOf(m) * RUN.pitchMm).toFixed(1) + " mm off the lattice</div>";
  if (mi < 0) return h + "<div>in place from the start</div>" + offLine;
  const dep = mDep[mi], arr = mArr[mi];
  const need = RUN.info.min_support || 0, cap = RUN.supCap || 0;
  const hold = !sSup || !isFinite(route.weakest) ? "" : "<div title='how many times the drag of its weakest roll the structure can hold; below 1 the pivot is pushed away'" +
               (route.weakest < need - 1e-9 ? " style='color:#c0392b;font-weight:600'" : "") + ">support " + (route.weakest >= cap - 1e-9 ? "≥ " + cap : route.weakest.toFixed(2)) + "</div>";
  const off = offLine;
  const push = !route.sl || !route.pushes && !route.stuck ? "" : "<div style='color:#c0392b;font-weight:600' title='rolling motions of this module that push a standing module more than " +
               RUN.slipMm + " mm out of place, and the largest such push'>pushes " + route.pushes + " × · " + route.pushMax.toFixed(1) + " mm" +
               (route.stuck ? " · stuck " + route.stuck + " ×" : "") + "</div>";
  const facts = "<div>" + clock(dep) + " → " + clock(arr) + "</div><div>" + route.rolls + " rolls · " + route.switches + " magnet switches</div>" + hold + push + off;
  if (simT < dep) return h + "<div>still has to leave</div>" + facts;
  if (simT >= arr) return h + "<div>arrived</div>" + facts;
  const mv = active.get(mi);
  if (!mv) return h + facts;
  return h + "<div>moving · step " + (mv.step + 1) + " / " + mv.n + "</div><div class='now'>" + PHASE_TEXT[mv.phase] + "</div>" + facts;
}

// what the footer counts: a module that gave up is neither moving nor arrived, whatever the plan has it doing
function movingNow() { if (!strays.size) return active.size; let k = 0; for (const mv of active.values()) if (!strays.has(mv.mod)) k++; return k; }
function arrivedNow() {
  if (RUN.adaptive) { let k = 0; for (let m = 0; m < N; m++) if (mcol[m] === ARRIVED && msite[m] >= 0 && !strays.has(m)) k++; return k; }   // modules that got into the target
  if (!strays.size) return nArr; let k = 0; for (const m of strays) if (msite[m] >= 0 && mcol[m] === ARRIVED) k++; return nArr - k; }

function offNow() {
  let n = 0, far = 0;
  for (let m = 0; m < N; m++) { if (realF[m] !== 1) continue; const d = offOf(m); if (d > far) far = d; if (d * RUN.pitchMm > RUN.slipMm) n++; }
  return big(n) + " off · " + (far * RUN.pitchMm).toFixed(1) + " mm" + (strays.size ? " · " + big(strays.size) + " gave up" : "");
}

function hud(force) {
  const now = performance.now();
  if (!force && now - lastHud < 120) return;
  lastHud = now;
  $("clock").textContent = (speed <= 3600 ? clock(simT) : human(simT)) + " / " + human(T);
  $("counts").innerHTML = "<span title='moving now'><i class='d' style='background:#eb6834'></i>" + movingNow() + "</span><span title='arrived'><i class='d' style='background:#1baf7a'></i>" +
                          big(arrivedNow()) + " / " + big(RUN.adaptive ? RUN.goal : M) + "</span>" +
)LSV"
R"LSV(                          (carry ? "<span title='modules that are more than " + RUN.slipMm + " mm from their lattice site now, and the furthest'><i class='d push'></i>" + offNow() + "</span>" +
                                   (stopT >= 0 && simT >= stopT - 1e-9 ? "<span style='color:#c0392b;font-weight:600' title='" + RUN.stopWhy + "'>the run stops here</span>" : "")
                           : slEnd ? "<span title='rolling motions so far that pushed a standing module out of place'><i class='d push'></i>" + big(nSl) + " / " + big(slEnd.length) + "</span>" : "");
  if (document.activeElement !== $("time") || !dragTime) $("time").value = T > 0 ? Math.round(simT / T * 10000) : 0;
  $("follow").classList.toggle("on", following);
  if (selected >= 0) { $("info").innerHTML = infoText(); const c = $("close"); if (c) c.onclick = () => select(-1); }
}

let dragTime = false;
function onScreen(mv) { const x = SX(mv.x), y = SY(mv.y); return x > -2 * P && y > -2 * P && x < cw + 2 * P && y < ch + 2 * P; }
function frame(now) {
  const dt = Math.min(0.1, (now - lastFrame) / 1000);
  lastFrame = now;
  if (playing) {
    let next = simT + dt * speed;
    if (slides && speed <= 30 && !dots()) {              // looking closely: do not step over the start of a push, and show it in real time
      let real = 0, start = Infinity;
      for (const mv of active.values()) {
        if (mv.slide && onScreen(mv)) real = real ? Math.min(real, mv.slide.real) : mv.slide.real;
        if (mv.sl) for (const e of mv.sl) if (mv.t0[e.i] > simT && mv.t0[e.i] < start && onScreen(mv)) start = mv.t0[e.i];
      }
      if (real) next = simT + dt * Math.min(speed, real);
      if (start < next) next = start + 1e-4;
    }
    setTime(next); if (simT >= T) setPlaying(false);
  }
  if (following && selected >= 0) {
    for (const mv of active.values()) if (mv.mod === selected) pose(mv, simT);
    const at = modulePlace(selected);
    if (at) panTo(at[0], at[1]);
  }
  draw(); hud(false);
  requestAnimationFrame(frame);
}

function wire() {
  $("play").onclick = () => setPlaying(!playing);
  $("restart").onclick = () => { seek(0); };
  $("slower").onclick = () => setSpeed(speedIndex - 1);
  $("faster").onclick = () => setSpeed(speedIndex + 1);
  $("fit").onclick = () => { following = false; fit(); };
  $("action").onclick = goToAction;
  $("follow").onclick = () => { following = !following && selected >= 0; hud(true); };
  const time = $("time");
  time.oninput = () => { dragTime = true; seek(time.value / 10000 * T); hud(true); };
  time.onchange = () => { dragTime = false; };
  let down = null;
  canvas.addEventListener("pointerdown", e => { down = { x: e.clientX, y: e.clientY, cx: cam.x, cy: cam.y, moved: false }; canvas.setPointerCapture(e.pointerId); canvas.classList.add("dragging"); });
  canvas.addEventListener("pointermove", e => {
    if (!down) return;
    const dx = e.clientX - down.x, dy = e.clientY - down.y;
    if (Math.abs(dx) + Math.abs(dy) > 4) down.moved = true;
    if (down.moved) { following = false; panTo(down.cx - dx / cam.p, down.cy + dy / cam.p); }
  });
  canvas.addEventListener("pointerup", e => {
    canvas.classList.remove("dragging");
    if (down && !down.moved) { const r = canvas.getBoundingClientRect(); select(pick(e.clientX - r.left, e.clientY - r.top)); }
    down = null;
  });
  canvas.addEventListener("wheel", e => {
    e.preventDefault();
    const r = canvas.getBoundingClientRect();
    zoomAt(e.clientX - r.left, e.clientY - r.top, Math.exp(-e.deltaY * (e.deltaMode ? 0.05 : 0.0016)));
  }, { passive: false });
  window.addEventListener("resize", resize);
  window.addEventListener("keydown", e => {
    if (e.target && e.target.tagName === "INPUT") return;
    const r = canvas.getBoundingClientRect();
    if (e.key === " ") { e.preventDefault(); setPlaying(!playing); }
    else if (e.key === "[" || e.key === ",") setSpeed(speedIndex - 1);
    else if (e.key === "]" || e.key === ".") setSpeed(speedIndex + 1);
    else if (e.key === "f") { following = false; fit(); }
    else if (e.key === "a") goToAction();
    else if (e.key === "+" || e.key === "=") zoomAt(r.width / 2, r.height / 2, 1.3);
    else if (e.key === "-") zoomAt(r.width / 2, r.height / 2, 1 / 1.3);
    else if (e.key === "ArrowRight") seek(simT + speed * 2);
    else if (e.key === "ArrowLeft") seek(simT - speed * 2);
    else if (e.key === "Escape") select(-1);
  });
}

function begin() {
  load();
  const i = RUN.info, short = t => String(t).split(",")[0].replace(/\s+\d+\s*[x×]\s*\d+\s*$/, "");
  const name = big(N) + " modules · " + short(i.start) + " → " + short(i.target);
  document.title = name;
  $("title").textContent = name;
  resize(); fit(); rebuild(0); wire();
  let best = 0;                                         // a speed that shows the whole run in a minute or two
  for (let k = 0; k < SPEEDS.length; k++) if (Math.abs(Math.log(SPEEDS[k] / (T / 90 + 1e-9))) < Math.abs(Math.log(SPEEDS[best] / (T / 90 + 1e-9)))) best = k;
  setSpeed(best);
  $("loading").style.display = "none";
  // for scripts and tests
  window.viewer = { seek, setPlaying, setSpeed, fit, zoomAt, select, goToAction, cam, state: () => ({ t: simT, T, active: active.size, arrived: nArr, reallyMoving: movingNow(), reallyArrived: arrivedNow(), moves: M, p: cam.p, x: cam.x, y: cam.y, dots: dots(), selected, playing, following, speed }),
                    look: (x, y, p) => { cam.x = x; cam.y = y; cam.p = p; makeSprites(); staticDirty = true; }, follow: on => { following = on; }, redraw: () => { draw(); hud(true); }, step: dt => setTime(simT + dt), panTo,
                    movers: () => Array.from(active.values()).map(mv => ({ mod: mv.mod, x: mv.x, y: mv.y, phase: mv.phase })),
                    support: () => {                     // for tests: the rolls of the whole run as the page holds them
                      if (!sSup) return null;
                      const need = RUN.info.min_support || 0;
                      let rolls = 0, weak = 0, failing = 0, lowest = Infinity;
                      for (let i = 0; i < sCode.length; i++) {
                        if ((sCode[i] & 15) >= 6) continue;
                        const f = sSup[i] * supStep;
                        rolls++; if (f < need - 1e-9) weak++; if (f < 1 - 1e-9) failing++; if (f < lowest) lowest = f;
                      }
                      return { rolls, weak, failing, lowest, selected: route ? route.weakest : null };
                    },
                    real: () => carry ? { events: ruT.length, applied: nRu, stopT, gaveUp: strays.size, off: Array.from(realF, (f, m) => offOf(m) * RUN.pitchMm) } : null,
                    slides: () => slides ? { patterns: slides.length, events: slEnd.length, marked: nSl, sites: slipMark ? slipMark.reduce((a, b) => a + (b ? 1 : 0), 0) : 0,
                                             first: slEnd.length ? slEnd[0] : null,
                                             now: Array.from(active.values()).filter(mv => mv.slide).map(mv => ({ mod: mv.mod, x: mv.x, y: mv.y, real: mv.slide.real,
                                               pushed: Array.from(shift.entries()).map(([s, p]) => ({ site: s, dx: p.x - siteX(s), dy: p.y - siteY(s) })) })) } : null };
  setPlaying(M > 0);
  lastFrame = performance.now();
  requestAnimationFrame(frame);
}
setTimeout(() => { try { begin(); } catch (e) { $("loading").textContent = "could not show the run: " + e.message; throw e; } }, 30);
})();
</script>
</body>
</html>
)LSV"
