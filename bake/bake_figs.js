// Bakes every miniature from the game's own builder (figure() in index.html) into a
// GameCube-ready pack: welded, simplified per material with colours kept, positions as
// 16-bit fixed point and normals as 8-bit, ready for GX indexed display lists.
//   node bake_figs.js <out.pak> [trianglesPerFigure] [previewIds]
const fs = require('fs');
const G = require('./load3d.js');
const { MeshoptSimplifier: MS } = require('meshoptimizer');
const SEATC = ['#e0533d', '#3d8fe0', '#e0b13d', '#4cb86a', '#9a6ae0', '#2ec4b6'];
const MATS = ['paint', 'cloth', 'skin', 'leather', 'hair', 'gloss', 'metal', 'glow', 'ghost', 'clear'];

function weld(geoBySeat) {
  // geoBySeat[s] = BufferGeometry for seat s (same positions/normals, colours may differ)
  const g0 = geoBySeat[0], P = g0.attributes.position.array, N = g0.attributes.normal.array;
  const C = geoBySeat.map(g => g.attributes.color.array);
  const n = g0.attributes.position.count, src = g0.index ? g0.index.array : null;
  const map = new Map(), pos = [], nrm = [], col = SEATC.map(() => []), idx = [];
  const q = v => Math.round(v * 4096);
  for (let t = 0; t < (src ? src.length : n); t++) {
    const i = src ? src[t] : t;
    let key = q(P[i * 3]) + ',' + q(P[i * 3 + 1]) + ',' + q(P[i * 3 + 2]) + '|' + Math.round(N[i * 3] * 127) + ',' + Math.round(N[i * 3 + 1] * 127) + ',' + Math.round(N[i * 3 + 2] * 127);
    for (let s = 0; s < C.length; s++) key += '|' + Math.round(C[s][i * 3] * 255) + ',' + Math.round(C[s][i * 3 + 1] * 255) + ',' + Math.round(C[s][i * 3 + 2] * 255);
    let v = map.get(key);
    if (v === undefined) {
      v = pos.length / 3; map.set(key, v);
      pos.push(P[i * 3], P[i * 3 + 1], P[i * 3 + 2]); nrm.push(N[i * 3], N[i * 3 + 1], N[i * 3 + 2]);
      for (let s = 0; s < C.length; s++) col[s].push(C[s][i * 3], C[s][i * 3 + 1], C[s][i * 3 + 2]);
    }
    idx.push(v);
  }
  // drop triangles that welded to a point or a line
  const out = [];
  for (let t = 0; t < idx.length; t += 3) { const a = idx[t], b = idx[t + 1], c = idx[t + 2]; if (a !== b && b !== c && a !== c) out.push(a, b, c); }
  return { pos: new Float32Array(pos), nrm: new Float32Array(nrm), col: col.map(c => new Float32Array(c)), idx: new Uint32Array(out) };
}
function simplify(m, target) {
  const tris = m.idx.length / 3;
  if (tris <= target) return m.idx;
  const attrs = new Float32Array(m.pos.length / 3 * 6);
  for (let v = 0; v < m.pos.length / 3; v++) { for (let k = 0; k < 3; k++) { attrs[v * 6 + k] = m.col[0][v * 3 + k]; attrs[v * 6 + 3 + k] = m.nrm[v * 3 + k]; } }
  const [idx] = MS.simplifyWithAttributes(m.idx, m.pos, 3, attrs, 6, [1, 1, 1, .3, .3, .3], null, target * 3, 0.02, ['LockBorder']);
  return idx;
}
function compact(m, idx) {
  const remap = new Map(), pos = [], nrm = [], col = m.col.map(() => []), out = [];
  for (const i of idx) {
    let v = remap.get(i);
    if (v === undefined) { v = pos.length / 3; remap.set(i, v); pos.push(m.pos[i * 3], m.pos[i * 3 + 1], m.pos[i * 3 + 2]); nrm.push(m.nrm[i * 3], m.nrm[i * 3 + 1], m.nrm[i * 3 + 2]); for (let s = 0; s < m.col.length; s++) col[s].push(m.col[s][i * 3], m.col[s][i * 3 + 1], m.col[s][i * 3 + 2]); }
    out.push(v);
  }
  return { pos, nrm, col, idx: out };
}
async function bake(outFile, budget, previewIds) {
  await MS.ready; MS.useExperimentalFeatures = true;
  const ids = Object.keys(G.CARD);
  const figs = {};
  let totalIn = 0, totalOut = 0;
  for (const id of ids) {
    const card = G.CARD[id];
    const bySeat = SEATC.map(c => G.figure(card, c));
    const groups = [];
    let inTris = 0;
    for (const m of MATS) if (bySeat[0].geos[m]) inTris += (bySeat[0].geos[m].index ? bySeat[0].geos[m].index.count : bySeat[0].geos[m].attributes.position.count) / 3;
    for (const m of MATS) {
      if (!bySeat[0].geos[m]) continue;
      const w = weld(bySeat.map(f => f.geos[m]));
      const share = w.idx.length / 3 / inTris;
      const target = Math.max(24, Math.round(budget * share));
      const idx = simplify(w, target);
      const c = compact(w, idx);
      groups.push({ mat: m, ...c });
      totalOut += c.idx.length / 3;
    }
    totalIn += inTris;
    figs[id] = { groups, top: bySeat[0].top, lift: bySeat[0].lift || 0 };
  }
  console.error('figures', ids.length, 'triangles in', totalIn, 'out', totalOut, 'avg', Math.round(totalOut / ids.length));
  fs.writeFileSync(outFile, writePak(figs));
  if (previewIds) fs.writeFileSync(outFile + '.preview.json', JSON.stringify(Object.fromEntries(previewIds.map(id => [id, figs[id]]))));
}
/* pack layout (big-endian, as the GameCube reads it):
   "HXFG" u32 version u32 count, then per figure: u8 idlen, id, f32 top, f32 lift, f32 scale, u16 ngroups,
   per group: u8 material, u16 nverts, u16 ntris, s16 pos[3*nv] (pos/scale*32767), s8 nrm[3*nv],
   u8 rgb[3*nv] (seat 0), u16 nseatverts, then per seat-coloured vert: u16 v, u8 rgb[5*3] (seats 1-5),
   u16 idx[3*nt] */
function writePak(figs) {
  const chunks = [];
  const u8 = n => { const b = Buffer.alloc(1); b.writeUInt8(n); chunks.push(b); };
  const u16 = n => { const b = Buffer.alloc(2); b.writeUInt16BE(n); chunks.push(b); };
  const u32 = n => { const b = Buffer.alloc(4); b.writeUInt32BE(n); chunks.push(b); };
  const f32 = n => { const b = Buffer.alloc(4); b.writeFloatBE(n); chunks.push(b); };
  chunks.push(Buffer.from('HXFG')); u32(1); u32(Object.keys(figs).length);
  const c8 = v => Math.max(0, Math.min(255, Math.round(Math.pow(Math.max(0, v), 1 / 2.2) * 255)));   // linear -> sRGB bytes
  for (const id in figs) {
    const f = figs[id];
    let mx = 1; for (const g of f.groups) for (const p of g.pos) mx = Math.max(mx, Math.abs(p));
    u8(id.length); chunks.push(Buffer.from(id)); f32(f.top); f32(f.lift); f32(mx); u16(f.groups.length);
    for (const g of f.groups) {
      const nv = g.pos.length / 3, nt = g.idx.length / 3;
      if (nv > 65535) throw new Error('too many verts ' + id);
      u8(MATS.indexOf(g.mat)); u16(nv); u16(nt);
      const P = Buffer.alloc(nv * 6); for (let i = 0; i < nv * 3; i++) P.writeInt16BE(Math.round(g.pos[i] / mx * 32767), i * 2); chunks.push(P);
      const N = Buffer.alloc(nv * 3); for (let i = 0; i < nv * 3; i++) N.writeInt8(Math.max(-127, Math.min(127, Math.round(g.nrm[i] * 127))), i); chunks.push(N);
      const C = Buffer.alloc(nv * 3); for (let i = 0; i < nv * 3; i++) C[i] = c8(g.col[0][i]); chunks.push(C);
      const sv = []; for (let v = 0; v < nv; v++) { let d = false; for (let s = 1; s < 6; s++) for (let k = 0; k < 3; k++) if (c8(g.col[s][v * 3 + k]) !== c8(g.col[0][v * 3 + k])) d = true; if (d) sv.push(v); }
      u16(sv.length);
      for (const v of sv) { u16(v); for (let s = 1; s < 6; s++) for (let k = 0; k < 3; k++) u8(c8(g.col[s][v * 3 + k])); }
      const I = Buffer.alloc(nt * 6); for (let i = 0; i < nt * 3; i++) I.writeUInt16BE(g.idx[i], i * 2); chunks.push(I);
    }
  }
  return Buffer.concat(chunks);
}
if (require.main === module) bake(process.argv[2] || 'figs.pak', +(process.argv[3] || 2600), (process.argv[4] || '').split(',').filter(Boolean)).catch(e => { console.error(e); process.exit(1); });
module.exports = { weld, simplify, compact };
