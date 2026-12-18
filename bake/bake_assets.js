// Builds hexbound.dat, the GameCube version's data file (it sits beside default.dol), from
// the PC game's own 3D code: terrain textures (with the bump relief and glow baked into the
// colour, since the GameCube has no PBR), and every miniature (see bake_figs.js).
//   node bake_assets.js <out.dat> [trianglesPerFigure]
// Layout (big-endian): "HXDT", u32 version, u32 count, then count x {char name[24], u32 offset,
// u32 size}; each entry 32-byte aligned.
//   tex/<name>: u16 w, u16 h, u8 format (GX_TF_*), u8 levels, u16 0, then the GX texture data
//   fig/<card>: as in bake_figs.js's pack, one figure
const fs = require('fs');
const G = require('./load3d.js');
const { MeshoptSimplifier: MS } = require('meshoptimizer');
const { weld, simplify, compact } = require('./bake_figs.js');

const GX_TF_RGB565 = 4, GX_TF_RGBA8 = 6, GX_TF_CMPR = 14;
const L = [-0.55, 0.9, -0.7]; { const n = Math.hypot(...L); L[0] /= n; L[1] /= n; L[2] /= n; }

function pixels(tex) { const c = tex.image; return c.getContext('2d').getImageData(0, 0, c.width, c.height).data; }
function relief(bumpPx, N, strength) {   // a lambert shade from the bump map, around 1
  const h = i => bumpPx[i * 4] / 255, out = new Float32Array(N * N);
  for (let y = 0; y < N; y++) for (let x = 0; x < N; x++) {
    const l = h(y * N + (x + N - 1) % N), r = h(y * N + (x + 1) % N), u = h(((y + N - 1) % N) * N + x), d = h(((y + 1) % N) * N + x);
    const nx = (l - r) * strength, nz = (u - d) * strength, ny = 1, len = Math.hypot(nx, ny, nz);
    const lam = Math.max(0, (nx * L[0] + ny * L[1] + nz * L[2]) / len), flat = L[1];
    out[y * N + x] = .7 + .3 * lam / flat;
  }
  return out;
}
function bakeTerrain(t) {
  const s = G.TX[t]; const N = s.map.image.width; const d = pixels(s.map);
  const rel = s.bump ? relief(pixels(s.bump), N, (s.bs || 1) * 2.2) : null;
  const em = s.emis ? pixels(s.emis) : null, ek = t === 'l' ? 1.1 : .8;
  const o = new Float32Array(N * N * 3);
  for (let i = 0; i < N * N; i++) for (let k = 0; k < 3; k++) {
    let v = d[i * 4 + k] / 255 * (rel ? rel[i] : 1);
    if (em) v += em[i * 4 + k] / 255 * ek;
    o[i * 3 + k] = Math.min(1, v);
  }
  return { N, rgb: o };
}
function plain(tex) { const N = tex.image.width, d = pixels(tex), o = new Float32Array(N * N * 3); for (let i = 0; i < N * N; i++) for (let k = 0; k < 3; k++) o[i * 3 + k] = d[i * 4 + k] / 255; return { N, rgb: o }; }
function half({ N, rgb }) {
  const M = N >> 1, o = new Float32Array(M * M * 3);
  for (let y = 0; y < M; y++) for (let x = 0; x < M; x++) for (let k = 0; k < 3; k++)
    o[(y * M + x) * 3 + k] = (rgb[((2 * y) * N + 2 * x) * 3 + k] + rgb[((2 * y) * N + 2 * x + 1) * 3 + k] + rgb[((2 * y + 1) * N + 2 * x) * 3 + k] + rgb[((2 * y + 1) * N + 2 * x + 1) * 3 + k]) / 4;
  return { N: M, rgb: o };
}
function rgb565Tiles({ N, rgb }) {   // GX RGB565: 4x4 tiles, big-endian
  const b = Buffer.alloc(N * N * 2); let o = 0;
  for (let ty = 0; ty < N; ty += 4) for (let tx = 0; tx < N; tx += 4) for (let y = 0; y < 4; y++) for (let x = 0; x < 4; x++) {
    const i = ((ty + y) * N + tx + x) * 3;
    const r = Math.round(rgb[i] * 31), g = Math.round(rgb[i + 1] * 63), bl = Math.round(rgb[i + 2] * 31);
    b.writeUInt16BE((r << 11) | (g << 5) | bl, o); o += 2;
  }
  return b;
}
/* GX CMPR (S3TC/DXT1, 4 bits a pixel): 8x8 tiles of four 4x4 blocks, big-endian colours.
 * Each block's two end colours come from the block's main colour axis, then are refined
 * by a couple of least-squares passes so the four-colour palette fits the pixels best. */
function to565(c) { const r = Math.max(0, Math.min(31, Math.round(c[0] * 31))), g = Math.max(0, Math.min(63, Math.round(c[1] * 63))), b = Math.max(0, Math.min(31, Math.round(c[2] * 31))); return (r << 11) | (g << 5) | b; }
function from565(v) { return [((v >> 11) & 31) * 255 / 31 / 255, ((v >> 5) & 63) * 255 / 63 / 255, (v & 31) * 255 / 31 / 255]; }
function cmprBlock(px) {
  const n = 16, m = [0, 0, 0];
  for (const p of px) for (let k = 0; k < 3; k++) m[k] += p[k] / n;
  // principal axis by power iteration on the covariance
  const C = [[0,0,0],[0,0,0],[0,0,0]];
  for (const p of px) for (let i = 0; i < 3; i++) for (let j = 0; j < 3; j++) C[i][j] += (p[i] - m[i]) * (p[j] - m[j]);
  let ax = [.577, .577, .577];
  for (let it = 0; it < 8; it++) { const v = [0, 0, 0]; for (let i = 0; i < 3; i++) for (let j = 0; j < 3; j++) v[i] += C[i][j] * ax[j]; const l = Math.hypot(...v); if (l < 1e-9) break; ax = v.map(x => x / l); }
  let lo = 1e9, hi = -1e9;
  for (const p of px) { const t = (p[0] - m[0]) * ax[0] + (p[1] - m[1]) * ax[1] + (p[2] - m[2]) * ax[2]; lo = Math.min(lo, t); hi = Math.max(hi, t); }
  let e0 = m.map((v, k) => v + ax[k] * hi), e1 = m.map((v, k) => v + ax[k] * lo);
  const W = [0, 1, 2 / 3, 1 / 3];   // weight of e0 for palette entries 0..3 (entry 1 is e1)
  let best = null;
  for (let pass = 0; pass < 3; pass++) {
    let c0 = to565(e0), c1 = to565(e1);
    if (c0 < c1) { [c0, c1] = [c1, c0]; [e0, e1] = [e1, e0]; }
    if (c0 === c1) { if (c1 > 0) c1--; else c0++; }
    const a = from565(c0), b = from565(c1), pal = [a, b, a.map((v, k) => (2 * v + b[k]) / 3), a.map((v, k) => (v + 2 * b[k]) / 3)];
    const idx = []; let err = 0;
    for (const p of px) { let bi = 0, bd = 1e9; for (let i = 0; i < 4; i++) { const d = (p[0] - pal[i][0]) ** 2 + (p[1] - pal[i][1]) ** 2 + (p[2] - pal[i][2]) ** 2; if (d < bd) { bd = d; bi = i; } } idx.push(bi); err += bd; }
    if (!best || err < best.err) best = { c0, c1, idx, err };
    // least squares: p ~ w*e0 + (1-w)*e1
    let aa = 0, ab = 0, bb = 0; const ax_ = [0, 0, 0], bx_ = [0, 0, 0];
    idx.forEach((i, j) => { const w = i === 0 ? 1 : W[i], u = 1 - w; aa += w * w; ab += w * u; bb += u * u; for (let k = 0; k < 3; k++) { ax_[k] += w * px[j][k]; bx_[k] += u * px[j][k]; } });
    const det = aa * bb - ab * ab; if (Math.abs(det) < 1e-9) break;
    e0 = [0, 1, 2].map(k => (ax_[k] * bb - bx_[k] * ab) / det); e1 = [0, 1, 2].map(k => (bx_[k] * aa - ax_[k] * ab) / det);
  }
  const out = Buffer.alloc(8); out.writeUInt16BE(best.c0, 0); out.writeUInt16BE(best.c1, 2);
  for (let y = 0; y < 4; y++) { let r = 0; for (let x = 0; x < 4; x++) r |= best.idx[y * 4 + x] << (6 - 2 * x); out[4 + y] = r; }
  return out;
}
function cmprTiles({ N, rgb }) {
  const parts = [];
  for (let ty = 0; ty < N; ty += 8) for (let tx = 0; tx < N; tx += 8) for (let sb = 0; sb < 4; sb++) {
    const ox = tx + (sb & 1) * 4, oy = ty + (sb >> 1) * 4, px = [];
    for (let y = 0; y < 4; y++) for (let x = 0; x < 4; x++) { const X = Math.min(N - 1, ox + x), Y = Math.min(N - 1, oy + y), i = (Y * N + X) * 3; px.push([rgb[i], rgb[i + 1], rgb[i + 2]]); }
    parts.push(cmprBlock(px));
  }
  return Buffer.concat(parts);
}
function texEntryC(img, size, levels) {
  let cur = img; while (cur.N > size) cur = half(cur);
  size = cur.N;
  const parts = []; let n = 0;
  for (let l = 0; l < levels && cur.N >= 8; l++, n++) { parts.push(cmprTiles(cur)); cur = half(cur); }
  const head = Buffer.alloc(8); head.writeUInt16BE(size, 0); head.writeUInt16BE(size, 2); head[4] = GX_TF_CMPR; head[5] = n;
  return Buffer.concat([head, ...parts]);
}
function texEntry(img, size, levels) {
  let cur = img; while (cur.N > size) cur = half(cur);
  const parts = []; let n = 0;
  for (let l = 0; l < levels && cur.N >= 4; l++, n++) { parts.push(rgb565Tiles(cur)); cur = half(cur); }
  const head = Buffer.alloc(8); head.writeUInt16BE(size, 0); head.writeUInt16BE(size, 2); head[4] = GX_TF_RGB565; head[5] = n;
  return Buffer.concat([head, ...parts]);
}

async function main() {
  const out = process.argv[2] || 'hexbound.dat', budget = +(process.argv[3] || 2600);
  const entries = [];
  // CMPR is a quarter the size of RGB565, so the textures go up to 256x256 and still take
  // less memory and texture cache than the old 128x128 ones did
  for (const t of 'gdrswlnimpcx') { const im = bakeTerrain(t); console.error('tex', t, im.N); entries.push(['tex/' + t, texEntryC(im, 256, 6)]); }
  for (const k of ['side', 'brick', 'felt', 'flock']) entries.push(['tex/' + k, texEntryC(plain(G.TX[k]), 256, 6)]);
  console.error('textures', entries.length);
  // miniatures
  await MS.ready; MS.useExperimentalFeatures = true;
  const SEATC = ['#e0533d', '#3d8fe0', '#e0b13d', '#4cb86a', '#9a6ae0', '#2ec4b6'];
  const MATS = ['paint', 'cloth', 'skin', 'leather', 'hair', 'gloss', 'metal', 'glow', 'ghost', 'clear'];
  const c8 = v => Math.max(0, Math.min(255, Math.round(Math.pow(Math.max(0, v), 1 / 2.2) * 255)));
  let ntri = 0, shTri = 0;
  for (const id of Object.keys(G.CARD)) {
    const bySeat = SEATC.map(c => G.figure(G.CARD[id], c));
    let inTris = 0; for (const m of MATS) { const g = bySeat[0].geos[m]; if (g) inTris += (g.index ? g.index.count : g.attributes.position.count) / 3; }
    const groups = [];
    for (const m of MATS) {
      if (!bySeat[0].geos[m]) continue;
      const w = weld(bySeat.map(f => f.geos[m]));
      const idx = simplify(w, Math.max(24, Math.round(budget * w.idx.length / 3 / inTris)));
      groups.push({ mat: m, ...compact(w, idx) });
    }
    const chunks = [];
    const u8 = n => { const b = Buffer.alloc(1); b.writeUInt8(n); chunks.push(b); }, u16 = n => { const b = Buffer.alloc(2); b.writeUInt16BE(n); chunks.push(b); }, f32 = n => { const b = Buffer.alloc(4); b.writeFloatBE(n); chunks.push(b); };
    let mx = 1; for (const g of groups) for (const p of g.pos) mx = Math.max(mx, Math.abs(p));
    f32(bySeat[0].top); f32(bySeat[0].lift || 0); f32(mx); u16(groups.length);
    for (const g of groups) {
      const nv = g.pos.length / 3, nt = g.idx.length / 3; ntri += nt;
      u8(MATS.indexOf(g.mat)); u16(nv); u16(nt);
      const P = Buffer.alloc(nv * 6); for (let i = 0; i < nv * 3; i++) P.writeInt16BE(Math.round(g.pos[i] / mx * 32767), i * 2); chunks.push(P);
      const Nn = Buffer.alloc(nv * 3); for (let i = 0; i < nv * 3; i++) Nn.writeInt8(Math.max(-127, Math.min(127, Math.round(g.nrm[i] * 127))), i); chunks.push(Nn);
      const C = Buffer.alloc(nv * 3); for (let i = 0; i < nv * 3; i++) C[i] = c8(g.col[0][i]); chunks.push(C);
      const sv = []; for (let v = 0; v < nv; v++) { let d = false; for (let s = 1; s < 6; s++) for (let k = 0; k < 3; k++) if (c8(g.col[s][v * 3 + k]) !== c8(g.col[0][v * 3 + k])) d = true; if (d) sv.push(v); }
      u16(sv.length); for (const v of sv) { u16(v); for (let s = 1; s < 6; s++) for (let k = 0; k < 3; k++) u8(c8(g.col[s][v * 3 + k])); }
      const I = Buffer.alloc(nt * 6); for (let i = 0; i < nt * 3; i++) I.writeUInt16BE(g.idx[i], i * 2); chunks.push(I);
    }
    entries.push(['fig/' + id, Buffer.concat(chunks)]);
    // a shadow stand-in: every group welded by position alone and cut to a few hundred
    // triangles; the sun's pass draws only its outline, so colour and normals aren't kept
    {
      const map = new Map(), P = [], I = [], q = v => Math.round(v * 2048);
      for (const g of groups) for (const i of g.idx) {
        const k = q(g.pos[i * 3]) + ',' + q(g.pos[i * 3 + 1]) + ',' + q(g.pos[i * 3 + 2]);
        let v = map.get(k); if (v === undefined) { v = P.length / 3; map.set(k, v); P.push(g.pos[i * 3], g.pos[i * 3 + 1], g.pos[i * 3 + 2]); } I.push(v);
      }
      const clean = []; for (let t = 0; t < I.length; t += 3) if (I[t] !== I[t + 1] && I[t + 1] !== I[t + 2] && I[t] !== I[t + 2]) clean.push(I[t], I[t + 1], I[t + 2]);
      const pos = new Float32Array(P), SH = 420;
      let si = new Uint32Array(clean);
      if (si.length / 3 > SH) { [si] = MS.simplify(si, pos, 3, SH * 3, 0.03, []); }
      if (si.length / 3 > SH * 1.5) si = MS.simplifySloppy(si, pos, 3, null, SH * 3, 0.05)[0];
      const rm = new Map(), sp = [], sidx = [];
      for (const i of si) { let v = rm.get(i); if (v === undefined) { v = sp.length / 3; rm.set(i, v); sp.push(pos[i * 3], pos[i * 3 + 1], pos[i * 3 + 2]); } sidx.push(v); }
      const nv = sp.length / 3, nt = sidx.length / 3; shTri += nt;
      const b = Buffer.alloc(8 + nv * 6 + nt * 6);
      b.writeFloatBE(mx, 0); b.writeUInt16BE(nv, 4); b.writeUInt16BE(nt, 6);
      for (let i = 0; i < nv * 3; i++) b.writeInt16BE(Math.round(sp[i] / mx * 32767), 8 + i * 2);
      for (let i = 0; i < nt * 3; i++) b.writeUInt16BE(sidx[i], 8 + nv * 6 + i * 2);
      entries.push(['fsh/' + id, b]);
    }
  }
  console.error('figures', Object.keys(G.CARD).length, 'avg tris', Math.round(ntri / Object.keys(G.CARD).length), 'shadow tris', Math.round(shTri / Object.keys(G.CARD).length));
  // write
  const head = Buffer.alloc(12 + entries.length * 32);
  head.write('HXDT', 0); head.writeUInt32BE(1, 4); head.writeUInt32BE(entries.length, 8);
  let off = (head.length + 31) & ~31; const body = [];
  entries.forEach(([name, data], i) => {
    const o = 12 + i * 32; head.write(name.slice(0, 23), o); head.writeUInt32BE(off, o + 24); head.writeUInt32BE(data.length, o + 28);
    body.push({ off, data }); off = (off + data.length + 31) & ~31;
  });
  const file = Buffer.alloc(off); head.copy(file, 0); for (const b of body) b.data.copy(file, b.off);
  fs.writeFileSync(out, file);
  console.error('wrote', out, (file.length / 1048576).toFixed(2), 'MB,', entries.length, 'entries');
}
main().catch(e => { console.error(e); process.exit(1); });
