#!/usr/bin/env node
// tools/unified_style_pass.mjs
//
// Unified hull style pass for astro-voyager 3D assets.
//
// The benchmark look is the Alcubierre warp cruiser (warp_ship): weathered
// light-grey/white segmented panels with visible panel lines, brushed metal,
// dark mechanical greebles, small orange warning-stripe accents and blue
// emissive glow. Procedural generators bake *flat* albedo/rough/metal swatches
// (only the normal map carries real detail), so every other hull reads as
// clean plastic next to it. This tool post-processes the baked PBR sets in
// res/models/ in UV space and adds that same industrial language:
//
//   albedo : per-panel tone, seam grooves, rivets, grime, streaks, paint
//            chips exposing bare metal, cool steel palette harmonisation
//   rough  : seam/grime/streak roughening, polished chips, panel variation
//   metal  : chips -> bare metal, grime/seams -> dielectric dirt
//   normal : seam grooves + micro bumps folded into the baked normal map
//   emissive: untouched (glow keeps its exact colour and coverage)
//
// Deterministic: all noise is hash based on pixel/lattice coordinates and a
// per-asset seed derived from the asset name. No wall-clock, no Math.random.
//
// Usage:
//   node tools/unified_style_pass.mjs --stats
//   node tools/unified_style_pass.mjs [--dir res/models] [--only dart,shuttle]
//        [--exclude warp_ship] [--backup <dir>] [--dry-run]
//        [--write-doc docs/UNIFIED-STYLE.md]
//
// The reference asset (warp_ship) is excluded by default: it is the style
// benchmark and must stay byte-identical.

import fs from 'node:fs';
import path from 'node:path';
import zlib from 'node:zlib';
import { fileURLToPath } from 'node:url';

const SCRIPT_DIR = path.dirname(fileURLToPath(import.meta.url));
const REPO_ROOT = path.dirname(SCRIPT_DIR);

// ---------------------------------------------------------------------------
// Style specification (single source of truth)
// ---------------------------------------------------------------------------
export const STYLE = {
  name: 'Astro Voyager Unified Hull Style',
  version: 1,
  // Panels per UV edge are derived from texture resolution so the panel pitch
  // stays ~72 px on every asset (1024 -> 14, 2048 -> 28, 4096 -> 56).
  panelPitchPx: 72,
  seamCore: 0.008,        // cell units, groove core
  seamFalloff: 0.036,     // cell units, groove wall
  panelTone: 0.055,       // +-5.5% albedo per panel
  seamDarken: 0.25,       // seam groove albedo multiplier drop
  seam2Darken: 0.11,      // secondary (hatch) seams
  rivetDarken: 0.16,
  grimeAmount: 0.15,      // darkening in grime patches
  streakAmount: 0.10,     // vertical-ish dirt streaks
  chipAmount: 0.50,       // paint chip blend toward bare metal
  microAmount: 0.05,      // fine noise albedo variation
  bareMetal: [0.60, 0.63, 0.67],
  roughSeam: 0.16,
  roughGrime: 0.11,
  roughStreak: 0.07,
  roughChip: -0.14,
  metalChip: 0.22,
  metalGrime: -0.07,
  // Palette harmonisation: push saturated hull colours toward the warp
  // cruiser's steel/white + copper-orange accents.
  desatBlue: 0.42,        // hue 170..290 saturation multiplier
  desatGreen: 0.55,       // hue 60..170
  copperHueTarget: 28,    // degrees
  copperHuePull: 0.35,
  hullValueGain: 0.94,
  steelTint: [0.955, 0.98, 1.02],
  normalSeamK: 1.9,
  normalMicroK: 0.9,
};

// Assets that are not manufactured hulls (or are the benchmark itself) and
// must never receive panel/grime treatment.
export const DEFAULT_EXCLUDE = [
  'warp_ship',        // benchmark, byte-identical
  'asteroid',         // natural rock
  'warp_bubble', 'warp_tunnel', 'warp_tunnel_tube', 'warp_tunnel_cloud',
  'warp_tunnel_scrap', 'warp_drive_vis', // warp effects
  'bridge_interior',  // cockpit/bridge interior
  'ring_skin',        // tileable procedural skin (no metal/normal set)
  'earth_map',        // planet map
];

// ---------------------------------------------------------------------------
// PNG codec (8-bit RGB/RGBA/grey, non-interlaced; enough for all baked maps)
// ---------------------------------------------------------------------------
const CRC_TABLE = (() => {
  const t = new Uint32Array(256);
  for (let n = 0; n < 256; n++) {
    let c = n;
    for (let k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1;
    t[n] = c >>> 0;
  }
  return t;
})();
function crc32(buf) {
  let c = 0xffffffff;
  for (let i = 0; i < buf.length; i++) c = CRC_TABLE[(c ^ buf[i]) & 0xff] ^ (c >>> 8);
  return (c ^ 0xffffffff) >>> 0;
}
function paeth(a, b, c) {
  const p = a + b - c;
  const pa = Math.abs(p - a), pb = Math.abs(p - b), pc = Math.abs(p - c);
  return pa <= pb && pa <= pc ? a : pb <= pc ? b : c;
}
export function decodePNG(buf) {
  if (buf.readUInt32BE(0) !== 0x89504e47) throw new Error('not a PNG');
  let pos = 8, w = 0, h = 0, bitDepth = 0, colorType = 0, interlace = 0;
  const idat = [];
  while (pos < buf.length) {
    const len = buf.readUInt32BE(pos);
    const type = buf.toString('ascii', pos + 4, pos + 8);
    const data = buf.subarray(pos + 8, pos + 8 + len);
    if (type === 'IHDR') {
      w = data.readUInt32BE(0); h = data.readUInt32BE(4);
      bitDepth = data[8]; colorType = data[9]; interlace = data[12];
    } else if (type === 'IDAT') idat.push(data);
    else if (type === 'IEND') break;
    pos += 12 + len;
  }
  if (bitDepth !== 8 || interlace !== 0) throw new Error(`unsupported PNG (bd${bitDepth} il${interlace})`);
  const ch = colorType === 2 ? 3 : colorType === 6 ? 4 : colorType === 0 ? 1 : 0;
  if (!ch) throw new Error(`unsupported PNG colour type ${colorType}`);
  const raw = zlib.inflateSync(Buffer.concat(idat));
  const stride = w * ch;
  const out = new Uint8Array(w * h * 3);
  const cur = new Uint8Array(stride);
  const prev = new Uint8Array(stride);
  let p = 0;
  for (let y = 0; y < h; y++) {
    const ft = raw[p++];
    for (let x = 0; x < stride; x++) {
      const v = raw[p++];
      const a = x >= ch ? cur[x - ch] : 0;
      const b = prev[x];
      const c = x >= ch ? prev[x - ch] : 0;
      let r;
      if (ft === 0) r = v;
      else if (ft === 1) r = v + a;
      else if (ft === 2) r = v + b;
      else if (ft === 3) r = v + ((a + b) >> 1);
      else if (ft === 4) r = v + paeth(a, b, c);
      else throw new Error('bad PNG filter ' + ft);
      cur[x] = r & 0xff;
    }
    const o = y * w * 3;
    if (ch === 3) out.set(cur, o);
    else if (ch === 1) {
      for (let x = 0; x < w; x++) { const g = cur[x]; out[o + x * 3] = g; out[o + x * 3 + 1] = g; out[o + x * 3 + 2] = g; }
    } else {
      for (let x = 0; x < w; x++) {
        out[o + x * 3] = cur[x * 4]; out[o + x * 3 + 1] = cur[x * 4 + 1]; out[o + x * 3 + 2] = cur[x * 4 + 2];
      }
    }
    prev.set(cur);
  }
  return { w, h, data: out };
}
function chunk(type, data) {
  const out = Buffer.alloc(12 + data.length);
  out.writeUInt32BE(data.length, 0);
  out.write(type, 4, 'ascii');
  data.copy(out, 8);
  out.writeUInt32BE(crc32(out.subarray(4, 8 + data.length)), 8 + data.length);
  return out;
}
export function encodePNG(w, h, rgb, level = 6) {
  const stride = w * 3;
  const raw = Buffer.alloc((stride + 1) * h);
  const cand = [new Uint8Array(stride), new Uint8Array(stride), new Uint8Array(stride), new Uint8Array(stride)];
  const sum = [0, 0, 0, 0];
  for (let y = 0; y < h; y++) {
    const o = y * stride;
    const po = (y - 1) * stride;
    sum.fill(0);
    for (let x = 0; x < stride; x++) {
      const cur = rgb[o + x];
      const a = x >= 3 ? rgb[o + x - 3] : 0;
      const b = y > 0 ? rgb[po + x] : 0;
      const c = x >= 3 && y > 0 ? rgb[po + x - 3] : 0;
      const v0 = cur;
      const v1 = (cur - a) & 0xff;
      const v2 = (cur - b) & 0xff;
      const v3 = (cur - paeth(a, b, c)) & 0xff;
      cand[0][x] = v0; cand[1][x] = v1; cand[2][x] = v2; cand[3][x] = v3;
      sum[0] += v0 < 128 ? v0 : 256 - v0;
      sum[1] += v1 < 128 ? v1 : 256 - v1;
      sum[2] += v2 < 128 ? v2 : 256 - v2;
      sum[3] += v3 < 128 ? v3 : 256 - v3;
    }
    let best = 0;
    for (let k = 1; k < 4; k++) if (sum[k] < sum[best]) best = k;
    const ft = [0, 1, 2, 4][best];
    const ro = y * (stride + 1);
    raw[ro] = ft;
    raw.set(cand[best], ro + 1);
  }
  const ihdr = Buffer.alloc(13);
  ihdr.writeUInt32BE(w, 0); ihdr.writeUInt32BE(h, 4);
  ihdr[8] = 8; ihdr[9] = 2; ihdr[10] = 0; ihdr[11] = 0; ihdr[12] = 0;
  const idat = zlib.deflateSync(raw, { level });
  return Buffer.concat([
    Buffer.from([0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a]),
    chunk('IHDR', ihdr), chunk('IDAT', idat), chunk('IEND', Buffer.alloc(0)),
  ]);
}

// ---------------------------------------------------------------------------
// Deterministic hash / noise helpers
// ---------------------------------------------------------------------------
function hashString(s) {
  let h = 2166136261 >>> 0;
  for (let i = 0; i < s.length; i++) { h ^= s.charCodeAt(i); h = Math.imul(h, 16777619) >>> 0; }
  return h >>> 0;
}
function hash2i(x, y, seed) {
  let h = Math.imul(x | 0, 374761393) ^ Math.imul(y | 0, 668265263) ^ seed;
  h = Math.imul(h ^ (h >>> 13), 1274126177);
  h ^= h >>> 16;
  return (h >>> 0) / 4294967296;
}
const smooth = (a, b, x) => {
  const t = Math.min(1, Math.max(0, (x - a) / (b - a)));
  return t * t * (3 - 2 * t);
};
const clamp01 = (x) => (x < 0 ? 0 : x > 1 ? 1 : x);
const mix = (a, b, t) => a + (b - a) * t;
const frac = (x) => x - Math.floor(x);

// Periodic value noise: u,v in [0,1), cells per axis, seamless wrap.
function valueNoise(u, v, cx, cy, seed) {
  const x = u * cx, y = v * cy;
  const x0 = Math.floor(x), y0 = Math.floor(y);
  const fx = x - x0, fy = y - y0;
  const sx = fx * fx * (3 - 2 * fx), sy = fy * fy * (3 - 2 * fy);
  const wx0 = ((x0 % cx) + cx) % cx, wx1 = (wx0 + 1) % cx;
  const wy0 = ((y0 % cy) + cy) % cy, wy1 = (wy0 + 1) % cy;
  const a = hash2i(wx0, wy0, seed), b = hash2i(wx1, wy0, seed);
  const c = hash2i(wx0, wy1, seed), d = hash2i(wx1, wy1, seed);
  return mix(mix(a, b, sx), mix(c, d, sx), sy);
}
function fbm(u, v, cells, octaves, seed) {
  let amp = 0.5, sum = 0, norm = 0;
  for (let o = 0; o < octaves; o++) {
    const c = cells * (1 << o);
    sum += amp * valueNoise(u, v, c, c, (seed + o * 7919) >>> 0);
    norm += amp; amp *= 0.5;
  }
  return sum / norm;
}

// ---------------------------------------------------------------------------
// Palette harmonisation (HSV round trip)
// ---------------------------------------------------------------------------
function rgb2hsv(r, g, b) {
  const mx = Math.max(r, g, b), mn = Math.min(r, g, b), d = mx - mn;
  let h = 0;
  if (d > 1e-6) {
    if (mx === r) h = ((g - b) / d) % 6;
    else if (mx === g) h = (b - r) / d + 2;
    else h = (r - g) / d + 4;
    h *= 60; if (h < 0) h += 360;
  }
  return [h, mx > 1e-6 ? d / mx : 0, mx];
}
function hsv2rgb(h, s, v) {
  h = ((h % 360) + 360) % 360;
  const c = v * s, x = c * (1 - Math.abs(((h / 60) % 2) - 1)), m = v - c;
  let r = 0, g = 0, b = 0;
  if (h < 60) { r = c; g = x; }
  else if (h < 120) { r = x; g = c; }
  else if (h < 180) { g = c; b = x; }
  else if (h < 240) { g = x; b = c; }
  else if (h < 300) { r = x; b = c; }
  else { r = c; b = x; }
  return [r + m, g + m, b + m];
}
export function gradeColor(r, g, b, strength, st = STYLE) {
  const [h, s, v] = rgb2hsv(r, g, b);
  if (s < 0.12) {
    // Neutral grey/white hull: slight cool steel tint, keep value.
    return [
      clamp01(mix(r, r * st.steelTint[0], strength)),
      clamp01(mix(g, g * st.steelTint[1], strength)),
      clamp01(mix(b, b * st.steelTint[2], strength)),
    ];
  }
  let h2 = h, s2 = s, v2 = v;
  if (h >= 170 && h <= 290) { s2 = s * mix(1, st.desatBlue, strength); v2 = v * mix(1, 0.94, strength); }
  else if (h >= 60 && h < 170) { s2 = s * mix(1, st.desatGreen, strength); v2 = v * mix(1, 0.96, strength); }
  else if (h >= 12 && h < 60) {
    // Warm orange/gold -> copper warning accent.
    let dh = st.copperHueTarget - h;
    if (dh > 180) dh -= 360; if (dh < -180) dh += 360;
    h2 = h + dh * st.copperHuePull * strength;
    s2 = s * mix(1, 0.92, strength);
    v2 = v * mix(1, 0.92, strength);
  } else if (h >= 290 && h < 345) { s2 = s * mix(1, 0.7, strength); }
  let [rr, gg, bb] = hsv2rgb(h2, clamp01(s2), clamp01(v2));
  if (strength > 0.01) {
    rr = mix(rr, rr * st.steelTint[0], 0.6 * strength);
    gg = mix(gg, gg * st.steelTint[1], 0.6 * strength);
    bb = mix(bb, bb * st.steelTint[2], 0.6 * strength);
  }
  return [clamp01(rr), clamp01(gg), clamp01(bb)];
}

// ---------------------------------------------------------------------------
// Core pass over one PBR set (in-memory Uint8Array maps, 0..255)
// ---------------------------------------------------------------------------
// Bilinear resize of an RGB map to (tw, th).
function resizeMap(img, tw, th) {
  if (img.w === tw && img.h === th) return img;
  const src = img.data, sw = img.w, sh = img.h;
  const out = new Uint8Array(tw * th * 3);
  for (let y = 0; y < th; y++) {
    const fy = ((y + 0.5) * sh / th) - 0.5;
    const y0 = Math.max(0, Math.min(sh - 1, Math.floor(fy)));
    const y1 = Math.max(0, Math.min(sh - 1, y0 + 1));
    const ty = Math.max(0, Math.min(1, fy - y0));
    for (let x = 0; x < tw; x++) {
      const fx = ((x + 0.5) * sw / tw) - 0.5;
      const x0 = Math.max(0, Math.min(sw - 1, Math.floor(fx)));
      const x1 = Math.max(0, Math.min(sw - 1, x0 + 1));
      const tx = Math.max(0, Math.min(1, fx - x0));
      const o = (y * tw + x) * 3;
      for (let c = 0; c < 3; c++) {
        const a = src[(y0 * sw + x0) * 3 + c], b = src[(y0 * sw + x1) * 3 + c];
        const d = src[(y1 * sw + x0) * 3 + c], e = src[(y1 * sw + x1) * 3 + c];
        out[o + c] = Math.round((a + (b - a) * tx) * (1 - ty) + (d + (e - d) * tx) * ty);
      }
    }
  }
  return { w: tw, h: th, data: out };
}

export function restyleMaps(name, maps, st = STYLE) {
  const { w, h } = maps.albedo;
  const n = w * h;
  const alb = maps.albedo.data;
  // Maps may have different native sizes (station: albedo/normal 4096,
  // rough/metal/emissive 2048). Work at albedo resolution, then resize the
  // per-channel outputs back to each map's native size.
  const roughImg = resizeMap(maps.rough, w, h);
  const metalImg = resizeMap(maps.metal, w, h);
  const normalImg = resizeMap(maps.normal, w, h);
  const emiImg = maps.emissive ? resizeMap(maps.emissive, w, h) : null;
  const rgh = roughImg.data, met = metalImg.data, nrm = normalImg.data;
  const emi = emiImg ? emiImg.data : null;
  const seed = hashString(name);
  const panels = Math.max(4, Math.round(w / st.panelPitchPx));
  const panels2 = panels * 2;
  const outAlb = new Uint8Array(n * 3);
  const outRgh = new Uint8Array(n * 3);
  const outMet = new Uint8Array(n * 3);
  const outNrm = new Uint8Array(n * 3);
  // Scratch height field for normal perturbation.
  const height = new Float32Array(n);
  const seamField = new Float32Array(n);
  const hullField = new Float32Array(n);
  const tmp = new Float32Array(n);

  // Pass 1: fields + albedo/rough/metal.
  for (let y = 0; y < h; y++) {
    const v = (y + 0.5) / h;
    for (let x = 0; x < w; x++) {
      const i = y * w + x, o = i * 3;
      const u = (x + 0.5) / w;
      const er = emi ? Math.max(emi[o], emi[o + 1], emi[o + 2]) / 255 : 0;
      const emiMask = smooth(0.03, 0.12, er);
      const m0 = met[o] / 255, r0 = rgh[o] / 255;
      // Glossy dielectric = glass/canopy: leave untouched. Everything else
      // manufactured (painted or bare metal) gets the hull treatment.
      const glass = (m0 < 0.22 && r0 < 0.16) ? 1 : 0;
      const hull = (1 - emiMask) * (1 - glass);
      hullField[i] = hull;
      const detail = hull;

      // --- panel grid ---
      const pu = u * panels, pv = v * panels;
      const cx = Math.floor(pu), cy = Math.floor(pv);
      const fx = pu - cx, fy = pv - cy;
      const du = Math.min(fx, 1 - fx), dv = Math.min(fy, 1 - fy);
      const d = Math.min(du, dv);
      const seam = 1 - smooth(st.seamCore, st.seamFalloff, d);
      // secondary hatch grid
      const p2u = u * panels2 + 0.37, p2v = v * panels2 + 0.11;
      const f2x = frac(p2u), f2y = frac(p2v);
      const d2 = Math.min(Math.min(f2x, 1 - f2x), Math.min(f2y, 1 - f2y));
      const seam2 = (1 - smooth(st.seamCore * 0.7, st.seamFalloff * 0.7, d2)) * 0.7;
      // rivets near panel corners
      const rd = Math.hypot(Math.min(fx, 1 - fx) - 0.075, Math.min(fy, 1 - fy) - 0.075);
      const rivet = 1 - smooth(0.012, 0.028, rd);
      // per-panel tone / replacement panel
      const tone = hash2i(cx, cy, seed) * 2 - 1;
      const repl = hash2i(cx + 17, cy + 31, seed) > 0.90 ? 1 : 0;

      // --- weathering fields ---
      const nLow = fbm(u, v, 5, 3, (seed + 11) >>> 0);
      const grime = smooth(0.50, 0.78, nLow);
      const streakN = valueNoise(u, v, 160, 5, (seed + 23) >>> 0);
      const streak = smooth(0.60, 0.86, streakN) * (0.4 + 0.6 * valueNoise(u, v, 32, 32, (seed + 29) >>> 0));
      const chipN = valueNoise(u, v, 190, 190, (seed + 37) >>> 0) * 0.62 +
                    valueNoise(u, v, 380, 380, (seed + 41) >>> 0) * 0.38;
      const nearSeam = 1 - smooth(0.03, 0.14, d);
      const chip = smooth(0.715, 0.80, chipN) * (0.30 + 0.70 * nearSeam);
      const nHi = valueNoise(u, v, 256, 256, (seed + 43) >>> 0);
      const micro = nHi - 0.5;

      seamField[i] = seam + 0.5 * seam2;

      // --- albedo ---
      let r = alb[o] / 255, g = alb[o + 1] / 255, b = alb[o + 2] / 255;
      if (emiMask < 0.999) {
        const gradeStrength = hull;
        const [gr, gg, gb] = gradeColor(r, g, b, gradeStrength, st);
        r = mix(r, gr, 1 - emiMask); g = mix(g, gg, 1 - emiMask); b = mix(b, gb, 1 - emiMask);
        if (detail > 0.001) {
          const toneMul = 1 + st.panelTone * tone - (repl ? 0.13 : 0);
          const seamMul = (1 - st.seamDarken * seam) * (1 - st.seam2Darken * seam2) * (1 - st.rivetDarken * rivet);
          const grimeMul = 1 - st.grimeAmount * grime;
          const streakMul = 1 - st.streakAmount * streak;
          const microMul = 1 + st.microAmount * micro;
          let ar = r * toneMul * seamMul * grimeMul * streakMul * microMul;
          let ag = g * toneMul * seamMul * grimeMul * streakMul * microMul;
          let ab = b * toneMul * seamMul * grimeMul * streakMul * microMul;
          // grime leans warm brown-grey; seams gather dark dirt
          ag *= 1 - 0.06 * grime; ab *= 1 - 0.10 * grime;
          if (repl) { const l = (ar + ag + ab) / 3; ar = mix(ar, l, 0.35); ag = mix(ag, l, 0.35); ab = mix(ab, l, 0.35); }
          const ca = st.chipAmount * chip;
          ar = mix(ar, st.bareMetal[0], ca); ag = mix(ag, st.bareMetal[1], ca); ab = mix(ab, st.bareMetal[2], ca);
          r = mix(r, ar, detail); g = mix(g, ag, detail); b = mix(b, ab, detail);
        }
      }
      outAlb[o] = Math.round(clamp01(r) * 255);
      outAlb[o + 1] = Math.round(clamp01(g) * 255);
      outAlb[o + 2] = Math.round(clamp01(b) * 255);

      // --- roughness ---
      let rv = r0;
      if (detail > 0.001 && !glass) {
        let r1 = r0 + 0.055 * tone + st.roughSeam * seam + 0.11 * seam2 +
                 st.roughGrime * grime + st.roughStreak * streak + st.roughChip * chip +
                 0.05 * micro + (repl ? 0.06 : 0);
        r1 = Math.min(0.97, Math.max(0.05, r1));
        rv = mix(r0, r1, detail);
      }
      const r8 = Math.round(clamp01(rv) * 255);
      outRgh[o] = r8; outRgh[o + 1] = r8; outRgh[o + 2] = r8;

      // --- metallic ---
      let mv = m0;
      if (detail > 0.001 && !glass) {
        let m1 = m0 + st.metalChip * chip + st.metalGrime * grime - 0.08 * seam;
        m1 = Math.min(1, Math.max(0, m1));
        m1 = Math.max(m1, chip * 0.94);
        mv = mix(m0, m1, detail);
      }
      const m8 = Math.round(clamp01(mv) * 255);
      outMet[o] = m8; outMet[o + 1] = m8; outMet[o + 2] = m8;

      // --- height for normal perturbation ---
      height[i] = detail * (
        -(1.0 * seam + 0.45 * seam2 + 0.35 * rivet) +
        0.30 * micro + 0.55 * chip - 0.25 * grime
      );
      tmp[i] = detail;
    }
  }

  // Pass 2: normal map perturbation (central differences on height).
  for (let y = 0; y < h; y++) {
    const y0 = y > 0 ? y - 1 : 0, y1 = y < h - 1 ? y + 1 : h - 1;
    for (let x = 0; x < w; x++) {
      const i = y * w + x, o = i * 3;
      const x0 = x > 0 ? x - 1 : 0, x1 = x < w - 1 ? x + 1 : w - 1;
      let nx = nrm[o] / 127.5 - 1, ny = nrm[o + 1] / 127.5 - 1, nz = nrm[o + 2] / 127.5 - 1;
      const det = tmp[i];
      if (det > 0.001) {
        const gx = height[y * w + x1] - height[y * w + x0];
        const gy = height[y1 * w + x] - height[y0 * w + x];
        nx -= st.normalSeamK * gx;
        ny += st.normalSeamK * gy; // image rows grow downward, OpenGL +Y up
        const len = Math.hypot(nx, ny, nz) || 1;
        nx /= len; ny /= len; nz /= len;
        // blend perturbed normal with baked one by detail mask
        const bx = nrm[o] / 127.5 - 1, by = nrm[o + 1] / 127.5 - 1, bz = nrm[o + 2] / 127.5 - 1;
        nx = mix(bx, nx, det); ny = mix(by, ny, det); nz = mix(bz, nz, det);
        const l2 = Math.hypot(nx, ny, nz) || 1;
        nx /= l2; ny /= l2; nz /= l2;
      }
      outNrm[o] = Math.round(clamp01(nx * 0.5 + 0.5) * 255);
      outNrm[o + 1] = Math.round(clamp01(ny * 0.5 + 0.5) * 255);
      outNrm[o + 2] = Math.round(clamp01(nz * 0.5 + 0.5) * 255);
    }
  }
  return {
    albedo: { w, h, data: outAlb },
    rough: resizeMap({ w, h, data: outRgh }, maps.rough.w, maps.rough.h),
    metal: resizeMap({ w, h, data: outMet }, maps.metal.w, maps.metal.h),
    normal: resizeMap({ w, h, data: outNrm }, maps.normal.w, maps.normal.h),
  };
}

// ---------------------------------------------------------------------------
// Statistics (for --stats / docs)
// ---------------------------------------------------------------------------
export function mapStats(img) {
  const d = img.data, n = img.w * img.h;
  let sum = 0, sum2 = 0, sat = 0, hull = 0, nHull = 0;
  const step = Math.max(1, Math.floor(Math.sqrt(n / 262144))); // sample ~512^2
  let count = 0;
  for (let y = 0; y < img.h; y += step) {
    for (let x = 0; x < img.w; x += step) {
      const o = (y * img.w + x) * 3;
      const r = d[o] / 255, g = d[o + 1] / 255, b = d[o + 2] / 255;
      const l = 0.2126 * r + 0.7152 * g + 0.0722 * b;
      sum += l; sum2 += l * l;
      const mx = Math.max(r, g, b), mn = Math.min(r, g, b);
      sat += mx > 0.02 ? (mx - mn) / mx : 0;
      count++;
    }
  }
  const mean = sum / count;
  return { mean, std: Math.sqrt(Math.max(0, sum2 / count - mean * mean)), sat: sat / count };
}
export function grayStats(img, maskMetal) {
  const d = img.data, m = maskMetal ? maskMetal.data : null;
  let sum = 0, sum2 = 0, count = 0, sumM = 0;
  const step = Math.max(1, Math.floor(Math.sqrt((img.w * img.h) / 262144)));
  for (let y = 0; y < img.h; y += step) {
    for (let x = 0; x < img.w; x += step) {
      const o = (y * img.w + x) * 3;
      const v = d[o] / 255;
      if (m && m[o] / 255 < 0.25) continue;
      sum += v; sum2 += v * v; count++;
    }
  }
  if (!count) return { mean: 0, std: 0 };
  const mean = sum / count;
  return { mean, std: Math.sqrt(Math.max(0, sum2 / count - mean * mean)) };
}

// ---------------------------------------------------------------------------
// Asset discovery / IO
// ---------------------------------------------------------------------------
function readMap(file) {
  return decodePNG(fs.readFileSync(file));
}
function loadSet(dir, base) {
  const p = (m) => path.join(dir, `${base}_${m}.png`);
  const need = ['albedo', 'rough', 'metal', 'normal'];
  for (const m of need) if (!fs.existsSync(p(m))) return null;
  const maps = {};
  for (const m of need) maps[m] = readMap(p(m));
  if (fs.existsSync(p('emissive'))) maps.emissive = readMap(p('emissive'));
  return maps;
}
function discover(dir, only, exclude) {
  const bases = new Set();
  for (const f of fs.readdirSync(dir)) {
    const m = f.match(/^(.+)_albedo\.png$/);
    if (m) bases.add(m[1]);
  }
  let list = [...bases].sort();
  if (only) list = list.filter((b) => only.includes(b));
  else list = list.filter((b) => !exclude.includes(b));
  return list;
}
function parseArgs(argv) {
  const flags = {};
  const pos = [];
  for (let i = 0; i < argv.length; i++) {
    if (argv[i].startsWith('--')) {
      const k = argv[i].slice(2);
      const nx = argv[i + 1];
      if (nx === undefined || nx.startsWith('--')) flags[k] = '1';
      else { flags[k] = nx; i++; }
    } else pos.push(argv[i]);
  }
  return { flags, pos };
}

function defaultBackupDir() {
  // `recover/` is gitignored in the generators repo; keeps originals reversible.
  return path.resolve(REPO_ROOT, '..', 'astro-voyager-generators', 'recover', 'pbr_pre_unified');
}

function main() {
  const { flags } = parseArgs(process.argv.slice(2));
  const dir = path.resolve(REPO_ROOT, flags.dir || 'res/models');
  const only = flags.only ? flags.only.split(',').map((s) => s.trim()).filter(Boolean) : null;
  const exclude = flags.exclude ? flags.exclude.split(',').map((s) => s.trim()).filter(Boolean) : DEFAULT_EXCLUDE;
  const list = discover(dir, only, exclude);
  const statsMode = flags.stats === '1';
  const dry = flags['dry-run'] === '1';
  const backupDir = path.resolve(flags.backup || defaultBackupDir());

  if (flags.stats === '1') {
    const ref = loadSet(dir, 'warp_ship');
    if (ref) {
      const a = mapStats(ref.albedo), r = grayStats(ref.rough, ref.metal), m = grayStats(ref.metal);
      console.log(`REF warp_ship: albedo sat=${a.sat.toFixed(3)} lumStd=${a.std.toFixed(3)} roughStd=${r.std.toFixed(3)} metalStd=${m.std.toFixed(3)}`);
    }
    for (const base of list) {
      const maps = loadSet(dir, base);
      if (!maps) continue;
      const a = mapStats(maps.albedo), r = grayStats(maps.rough, maps.metal), m = grayStats(maps.metal);
      console.log(`${base.padEnd(24)} albedo sat=${a.sat.toFixed(3)} lumStd=${a.std.toFixed(3)} roughStd=${r.std.toFixed(3)} metalStd=${m.std.toFixed(3)} size=${maps.albedo.w}`);
    }
    return;
  }

  // --doc <path>: rebuild the report from the current maps vs the pre-pass
  // backup without touching any asset.
  if (flags.doc) {
    const report = [];
    for (const base of list) {
      const maps = loadSet(dir, base);
      if (!maps) continue;
      const beforeMaps = loadSet(backupDir, base) || maps;
      const stat = (m) => {
        const rough = resizeMap(m.rough, m.albedo.w, m.albedo.h);
        const metal = resizeMap(m.metal, m.albedo.w, m.albedo.h);
        return {
          sat: mapStats(m.albedo).sat,
          roughStd: grayStats(rough, metal).std,
          metalStd: grayStats(m.metal).std,
        };
      };
      report.push({ base, size: maps.albedo.w, before: stat(beforeMaps), after: stat(maps) });
    }
    const docPath = path.resolve(REPO_ROOT, flags.doc);
    writeDoc(docPath, report, dir);
    console.log(`wrote ${docPath} (${report.length} assets)`);
    return;
  }

  if (!dry) fs.mkdirSync(backupDir, { recursive: true });
  const report = [];
  let processed = 0;
  for (const base of list) {
    const maps = loadSet(dir, base);
    if (!maps) { console.log(`skip ${base}: incomplete PBR set`); continue; }
    const before = {
      sat: mapStats(maps.albedo).sat,
      roughStd: grayStats(resizeMap(maps.rough, maps.albedo.w, maps.albedo.h), resizeMap(maps.metal, maps.albedo.w, maps.albedo.h)).std,
      metalStd: grayStats(maps.metal).std,
    };
    const out = restyleMaps(base, maps);
    const after = {
      sat: mapStats(out.albedo).sat,
      roughStd: grayStats(out.rough, out.metal).std,
      metalStd: grayStats(out.metal).std,
    };
    report.push({ base, size: maps.albedo.w, before, after });
    console.log(`${base.padEnd(24)} ${maps.albedo.w}px sat ${before.sat.toFixed(3)}->${after.sat.toFixed(3)} roughStd ${before.roughStd.toFixed(3)}->${after.roughStd.toFixed(3)} metalStd ${before.metalStd.toFixed(3)}->${after.metalStd.toFixed(3)}`);
    if (dry) continue;
    for (const m of ['albedo', 'rough', 'metal', 'normal']) {
      const dst = path.join(dir, `${base}_${m}.png`);
      const bak = path.join(backupDir, `${base}_${m}.png`);
      if (!fs.existsSync(bak)) fs.copyFileSync(dst, bak);
      const png = encodePNG(out[m].w, out[m].h, out[m].data);
      fs.writeFileSync(dst, png);
    }
    processed++;
  }
  console.log(`\n${dry ? 'DRY RUN: ' : ''}processed ${processed}/${list.length} PBR sets${dry ? '' : ` (backup: ${backupDir})`}`);

  if (flags['write-doc'] && !dry) {
    const docPath = path.resolve(REPO_ROOT, flags['write-doc']);
    writeDoc(docPath, report, dir);
    console.log(`wrote ${docPath}`);
  }
}

function writeDoc(docPath, report, dir) {
  const ref = loadSet(dir, 'warp_ship');
  const lines = [];
  lines.push('# Unified Hull Style');
  lines.push('');
  lines.push('Generated by `node tools/unified_style_pass.mjs --write-doc docs/UNIFIED-STYLE.md` — regenerate, do not hand-edit.');
  lines.push('');
  lines.push('The style benchmark is the Alcubierre warp cruiser (`res/models/warp_ship.obj`,');
  lines.push('Tripo PBR set): weathered light-grey/white segmented panels with visible panel');
  lines.push('lines, brushed metal, dark mechanical greebles, small copper-orange warning');
  lines.push('accents and blue emissive glow. Every other manufactured hull gets the same');
  lines.push('language baked into its PBR set by the style pass:');
  lines.push('');
  lines.push('| Map | Treatment |');
  lines.push('|---|---|');
  lines.push(`| albedo | per-panel tone (+-${Math.round(STYLE.panelTone * 100)}%), seam grooves (darken ${Math.round(STYLE.seamDarken * 100)}%), hatch seams, corner rivets, grime patches (${Math.round(STYLE.grimeAmount * 100)}%), dirt streaks, paint chips to bare metal (${Math.round(STYLE.chipAmount * 100)}%), palette harmonisation toward steel/white + copper accents |`);
  lines.push(`| rough | seam/grime/streak roughening, polished paint chips, per-panel variation |`);
  lines.push(`| metal | paint chips expose bare metal (+${Math.round(STYLE.metalChip * 100)}%), grime and seams drop toward dielectric |`);
  lines.push(`| normal | seam grooves + micro bumps folded into the baked tangent-space normal map |`);
  lines.push(`| emissive | untouched (glow colour and coverage stay exact) |`);
  lines.push('');
  lines.push(`Panel pitch: ~${STYLE.panelPitchPx} px on every map (scaled per map resolution). Deterministic per-asset seed.`);
  lines.push('Maps with different native sizes (station: albedo/normal 4096, rough/metal/emissive 2048) are resampled for the pass and written back at their native size.');
  lines.push('');
  if (ref) {
    const a = mapStats(ref.albedo), r = grayStats(ref.rough, ref.metal), m = grayStats(ref.metal);
    lines.push('Reference (`warp_ship`, excluded from the pass, must stay byte-identical):');
    lines.push(`- albedo saturation ${a.sat.toFixed(3)}, luminance std ${a.std.toFixed(3)}; roughness std ${r.std.toFixed(3)}; metal std ${m.std.toFixed(3)}`);
    lines.push('');
  }
  lines.push('## Measured effect per asset');
  lines.push('');
  lines.push('| Asset | Size | Saturation before -> after | Roughness std before -> after | Metal std before -> after |');
  lines.push('|---|---:|---:|---:|---:|');
  for (const r of report) {
    lines.push(`| ${r.base} | ${r.size} | ${r.before.sat.toFixed(3)} -> ${r.after.sat.toFixed(3)} | ${r.before.roughStd.toFixed(3)} -> ${r.after.roughStd.toFixed(3)} | ${r.before.metalStd.toFixed(3)} -> ${r.after.metalStd.toFixed(3)} |`);
  }
  lines.push('');
  fs.mkdirSync(path.dirname(docPath), { recursive: true });
  fs.writeFileSync(docPath, lines.join('\n'));
}

if (process.argv[1] && path.resolve(process.argv[1]) === fileURLToPath(import.meta.url)) {
  main();
}
