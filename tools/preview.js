// Contact sheet: each miniature from the game's own builder (left) beside its GameCube bake (right),
// lit the same way, so simplification problems show up.  node preview.js figs.pak.preview.json out.png
const fs = require('fs');
const { createCanvas } = require('@napi-rs/canvas');
const G = require('./load3d.js');
const prev = JSON.parse(fs.readFileSync(process.argv[2], 'utf8'));
const W = 220, H = 260;
const ids = Object.keys(prev);
const cv = createCanvas(W * 2 * 4, H * Math.ceil(ids.length / 4)); const g = cv.getContext('2d');
g.fillStyle = '#1b2925'; g.fillRect(0, 0, cv.width, cv.height);
const L = [-0.55, 0.9, -0.7]; { const n = Math.hypot(...L); L[0] /= n; L[1] /= n; L[2] /= n; }
function render(tris, ox, oy, top) {   // tris: [ax,ay,az, bx,..., nx,ny,nz (per vertex), r,g,b (per vertex)]
  const img = g.getImageData(ox, oy, W, H), zb = new Float32Array(W * H).fill(-1e9);
  const yaw = -0.6, cy = Math.cos(yaw), sy = Math.sin(yaw), sc = (H * 0.8) / Math.max(40, top);
  const proj = (x, y, z) => { const rx = x * cy - z * sy, rz = x * sy + z * cy; return [W / 2 + rx * sc, H * 0.92 - (y * 0.95 + rz * 0.18) * sc, rz]; };
  for (const t of tris) {
    const P = [0, 1, 2].map(i => proj(t.p[i * 3], t.p[i * 3 + 1], t.p[i * 3 + 2]));
    const C = [0, 1, 2].map(i => { const nx = t.n[i * 3], ny = t.n[i * 3 + 1], nz = t.n[i * 3 + 2]; const d = Math.max(0, nx * L[0] + ny * L[1] + nz * L[2]); const k = .35 + .75 * d; return [t.c[i * 3] * k, t.c[i * 3 + 1] * k, t.c[i * 3 + 2] * k]; });
    const minx = Math.max(0, Math.floor(Math.min(P[0][0], P[1][0], P[2][0]))), maxx = Math.min(W - 1, Math.ceil(Math.max(P[0][0], P[1][0], P[2][0])));
    const miny = Math.max(0, Math.floor(Math.min(P[0][1], P[1][1], P[2][1]))), maxy = Math.min(H - 1, Math.ceil(Math.max(P[0][1], P[1][1], P[2][1])));
    const area = (P[1][0] - P[0][0]) * (P[2][1] - P[0][1]) - (P[2][0] - P[0][0]) * (P[1][1] - P[0][1]); if (Math.abs(area) < 1e-9) continue;
    for (let y = miny; y <= maxy; y++) for (let x = minx; x <= maxx; x++) {
      const px = x + .5, py = y + .5;
      const w0 = ((P[1][0] - px) * (P[2][1] - py) - (P[2][0] - px) * (P[1][1] - py)) / area, w1 = ((P[2][0] - px) * (P[0][1] - py) - (P[0][0] - px) * (P[2][1] - py)) / area, w2 = 1 - w0 - w1;
      if (w0 < 0 || w1 < 0 || w2 < 0) continue;
      const z = w0 * P[0][2] + w1 * P[1][2] + w2 * P[2][2]; const o = y * W + x; if (z <= zb[o]) continue; zb[o] = z;
      for (let k = 0; k < 3; k++) img.data[o * 4 + k] = Math.max(0, Math.min(255, Math.round(Math.pow(Math.max(0, w0 * C[0][k] + w1 * C[1][k] + w2 * C[2][k]), 1 / 2.2) * 255)));
      img.data[o * 4 + 3] = 255;
    }
  }
  g.putImageData(img, ox, oy);
}
ids.forEach((id, n) => {
  const ox = (n % 4) * W * 2, oy = Math.floor(n / 4) * H;
  const f = G.figure(G.CARD[id], '#e0533d'); const A = [];
  for (const m in f.geos) { const ge = f.geos[m], p = ge.attributes.position.array, nn = ge.attributes.normal.array, c = ge.attributes.color.array, ix = ge.index ? ge.index.array : null, cnt = ix ? ix.length : p.length / 3;
    for (let t = 0; t < cnt; t += 3) { const tri = { p: [], n: [], c: [] }; for (let k = 0; k < 3; k++) { const i = ix ? ix[t + k] : t + k; tri.p.push(p[i * 3], p[i * 3 + 1], p[i * 3 + 2]); tri.n.push(nn[i * 3], nn[i * 3 + 1], nn[i * 3 + 2]); tri.c.push(c[i * 3], c[i * 3 + 1], c[i * 3 + 2]); } A.push(tri); } }
  render(A, ox, oy, f.top);
  const B = []; let nt = 0;
  for (const gr of prev[id].groups) for (let t = 0; t < gr.idx.length; t += 3) { const tri = { p: [], n: [], c: [] }; for (let k = 0; k < 3; k++) { const i = gr.idx[t + k]; tri.p.push(gr.pos[i * 3], gr.pos[i * 3 + 1], gr.pos[i * 3 + 2]); tri.n.push(gr.nrm[i * 3], gr.nrm[i * 3 + 1], gr.nrm[i * 3 + 2]); tri.c.push(gr.col[0][i * 3], gr.col[0][i * 3 + 1], gr.col[0][i * 3 + 2]); } B.push(tri); nt++; }
  render(B, ox + W, oy, f.top);
  g.fillStyle = '#fff'; g.font = '13px sans-serif'; g.fillText(id + '  ' + A.length + ' → ' + nt, ox + 6, oy + 16);
});
fs.writeFileSync(process.argv[3] || 'preview.png', cv.toBuffer('image/png'));
