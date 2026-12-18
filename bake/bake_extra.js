// Adds to hexbound.dat what bake_assets.js doesn't make: the PC game's structures, scenery
// and holiday decorations (from its own makeStructure / DECOR / makeDeco), the character
// portraits, the dice, the effect textures, and the sound (snd.pack from bake_audio.js).
//   node bake_extra.js <hexbound.dat> <snd.pack>     (rewrites hexbound.dat in place)
//
// New entry kinds:
//   msh/<name>: u16 groups; per group: u8 kind (0 lit, 1 unlit, 2 unlit see-through, 3 glowing
//     crystal), u8 alpha, char tex[14] (a tex/ name, or ""), u16 nv, u16 nt, f32 scale,
//     s16 pos[nv*3] (x scale/32767), s8 nrm[nv*3] (x127), u8 rgb[nv*3], s16 uv[nv*2] (x1024,
//     textured groups only), u16 idx[nt*3]
//   por/<card>: a tex entry (64x76 RGB5A3)
//   dat/d20: 20 x {f32 normal[3], f32 apex[3]}
const fs = require('fs');
const path = require('path');
const { createCanvas, loadImage } = require('@napi-rs/canvas');
const G = require('./load3d.js');
const { THREE } = G;

/* ---------------------------------------------------------- textures */
const GX_TF_I8 = 1, GX_TF_IA8 = 3, GX_TF_RGB565 = 4, GX_TF_RGB5A3 = 5;
function texHead(w, h, fmt, levels) { const b = Buffer.alloc(8); b.writeUInt16BE(w, 0); b.writeUInt16BE(h, 2); b[4] = fmt; b[5] = levels; return b; }
function tiles(w, h, bw, bh, bpp, px) {   // px(x, y) -> Buffer of bpp bytes
  const out = Buffer.alloc(w * h * bpp); let o = 0;
  for (let ty = 0; ty < h; ty += bh) for (let tx = 0; tx < w; tx += bw) for (let y = 0; y < bh; y++) for (let x = 0; x < bw; x++) { px(tx + x, ty + y).copy(out, o); o += bpp; }
  return out;
}
function rgba(cv) { const d = cv.getContext('2d').getImageData(0, 0, cv.width, cv.height).data; return { w: cv.width, h: cv.height, d }; }
function halfImg(im) {
  const w = im.w >> 1, h = im.h >> 1, d = new Uint8ClampedArray(w * h * 4);
  for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) for (let k = 0; k < 4; k++) {
    const s = (a, b) => im.d[((2 * y + b) * im.w + 2 * x + a) * 4 + k];
    d[(y * w + x) * 4 + k] = (s(0, 0) + s(1, 0) + s(0, 1) + s(1, 1)) / 4;
  }
  return { w, h, d };
}
function enc(im, fmt) {
  const at = (x, y) => (y * im.w + x) * 4;
  if (fmt === GX_TF_RGB565) return tiles(im.w, im.h, 4, 4, 2, (x, y) => { const i = at(x, y), b = Buffer.alloc(2); b.writeUInt16BE((im.d[i] >> 3) << 11 | (im.d[i + 1] >> 2) << 5 | im.d[i + 2] >> 3); return b; });
  if (fmt === GX_TF_RGB5A3) return tiles(im.w, im.h, 4, 4, 2, (x, y) => {
    const i = at(x, y), a = im.d[i + 3], b = Buffer.alloc(2);
    if (a >= 248) b.writeUInt16BE(0x8000 | (im.d[i] >> 3) << 10 | (im.d[i + 1] >> 3) << 5 | im.d[i + 2] >> 3);
    else b.writeUInt16BE((a >> 5) << 12 | (im.d[i] >> 4) << 8 | (im.d[i + 1] >> 4) << 4 | im.d[i + 2] >> 4);
    return b;
  });
  if (fmt === GX_TF_IA8) return tiles(im.w, im.h, 4, 4, 2, (x, y) => { const i = at(x, y); return Buffer.from([im.d[i + 3], im.d[i]]); });
  if (fmt === GX_TF_I8) return tiles(im.w, im.h, 8, 4, 1, (x, y) => Buffer.from([im.d[at(x, y)]]));
}
function texEntry(im, fmt, levels) {
  const parts = []; let n = 0, cur = im;
  for (let l = 0; l < levels && cur.w >= 8 && cur.h >= 8; l++, n++) { parts.push(enc(cur, fmt)); cur = halfImg(cur); }
  return Buffer.concat([texHead(im.w, im.h, fmt, n), ...parts]);
}

/* ---------------------------------------------------------- meshes */
const lin2s = v => Math.max(0, Math.min(255, Math.round(Math.pow(Math.max(0, Math.min(1, v)), 1 / 2.2) * 255)));
function texName(mat) {
  const m = mat.map; if (!m) return '';
  for (const k of ['brick', 'side', 'felt', 'flock']) if (G.TX[k] === m || (G.TX[k] && G.TX[k].map === m)) return k;
  return m.userData && m.userData.hxName || '';
}
function collect(obj, opts = {}) {
  obj.updateMatrixWorld(true);
  const groups = new Map();
  obj.traverse(o => {
    if (!o.isMesh) return;
    let geo = o.geometry.index ? o.geometry.toNonIndexed() : o.geometry;
    const mats = Array.isArray(o.material) ? o.material : [o.material];
    const ranges = geo.groups && geo.groups.length ? geo.groups : [{ start: 0, count: geo.attributes.position.count, materialIndex: 0 }];
    const nm = new THREE.Matrix3().getNormalMatrix(o.matrixWorld);
    for (const rg of ranges) {
      const mat = mats[rg.materialIndex] || mats[0];
      let kind = 0, alpha = 255;
      if (mat.isMeshBasicMaterial) { kind = mat.transparent ? 2 : 1; if (mat.transparent) alpha = Math.round((mat.opacity ?? 1) * 255); }
      if (mat.emissive && (mat.emissive.r + mat.emissive.g + mat.emissive.b) > 0 && (mat.emissiveIntensity || 0) > .5) kind = 3;
      const tex = opts.tex || texName(mat);
      const key = kind + '|' + alpha + '|' + tex;
      if (!groups.has(key)) groups.set(key, { kind, alpha, tex, p: [], n: [], c: [], u: [] });
      const g = groups.get(key);
      const P = geo.attributes.position, N = geo.attributes.normal, C = geo.attributes.color, U = geo.attributes.uv;
      const rep = mat.map && mat.map.repeat ? mat.map.repeat : { x: 1, y: 1 };
      const base = mat.color ? mat.color.clone() : new THREE.Color(1, 1, 1);
      if (kind === 3) base.multiplyScalar(.35).add(mat.emissive.clone().multiplyScalar(Math.min(1.2, mat.emissiveIntensity * .55)));
      const v = new THREE.Vector3(), n = new THREE.Vector3();
      for (let i = rg.start; i < rg.start + rg.count; i++) {
        v.fromBufferAttribute(P, i).applyMatrix4(o.matrixWorld); g.p.push(v.x, v.y, v.z);
        if (N) n.fromBufferAttribute(N, i).applyMatrix3(nm).normalize(); else n.set(0, 1, 0);
        g.n.push(n.x, n.y, n.z);
        let r = base.r, gg = base.g, b = base.b;
        if (C && mat.vertexColors) { r *= C.getX(i); gg *= C.getY(i); b *= C.getZ(i); }
        g.c.push(lin2s(r), lin2s(gg), lin2s(b));
        if (tex) g.u.push(U ? U.getX(i) * rep.x : 0, U ? 1 - U.getY(i) * rep.y : 0);
      }
    }
  });
  return [...groups.values()];
}
function meshEntry(groups) {
  const chunks = []; const u16 = n => { const b = Buffer.alloc(2); b.writeUInt16BE(n); chunks.push(b); };
  u16(groups.length);
  for (const g of groups) {
    // weld identical vertices
    const map = new Map(), V = [], idx = [];
    for (let i = 0; i < g.p.length / 3; i++) {
      const key = [g.p[i * 3].toFixed(4), g.p[i * 3 + 1].toFixed(4), g.p[i * 3 + 2].toFixed(4), g.n[i * 3].toFixed(2), g.n[i * 3 + 1].toFixed(2), g.n[i * 3 + 2].toFixed(2), g.c[i * 3], g.c[i * 3 + 1], g.c[i * 3 + 2], g.tex ? g.u[i * 2].toFixed(3) + ',' + g.u[i * 2 + 1].toFixed(3) : ''].join();
      let j = map.get(key); if (j === undefined) { j = V.length; map.set(key, j); V.push(i); } idx.push(j);
    }
    if (V.length > 65535) throw new Error('mesh too big');
    let mx = 1e-6; for (const i of V) for (let k = 0; k < 3; k++) mx = Math.max(mx, Math.abs(g.p[i * 3 + k]));
    const h = Buffer.alloc(24); h[0] = g.kind; h[1] = g.alpha; h.write(g.tex.slice(0, 13), 2); h.writeUInt16BE(V.length, 16); h.writeUInt16BE(idx.length / 3, 18); h.writeFloatBE(mx, 20); chunks.push(h);
    const P = Buffer.alloc(V.length * 6), N = Buffer.alloc(V.length * 3), C = Buffer.alloc(V.length * 3), U = Buffer.alloc(g.tex ? V.length * 4 : 0);
    V.forEach((i, j) => {
      for (let k = 0; k < 3; k++) { P.writeInt16BE(Math.round(g.p[i * 3 + k] / mx * 32767), j * 6 + k * 2); N.writeInt8(Math.max(-127, Math.min(127, Math.round(g.n[i * 3 + k] * 127))), j * 3 + k); C[j * 3 + k] = g.c[i * 3 + k]; }
      if (g.tex) for (let k = 0; k < 2; k++) U.writeInt16BE(Math.max(-32767, Math.min(32767, Math.round(g.u[i * 2 + k] * 1024))), j * 4 + k * 2);
    });
    const I = Buffer.alloc(idx.length * 2); idx.forEach((v, i) => I.writeUInt16BE(v, i * 2));
    chunks.push(P, N, C, U, I);
  }
  return Buffer.concat(chunks);
}
const group = (...objs) => { const g = new THREE.Group(); for (const o of objs) g.add(o); return g; };

/* ---------------------------------------------------------- the dice (as the PC game draws them) */
function faceTex(kind) {
  const c = createCanvas(256, 256), g = c.getContext('2d');
  const gr = g.createRadialGradient(110, 100, 20, 128, 128, 190); gr.addColorStop(0, '#fffaf0'); gr.addColorStop(1, '#e2d6bb'); g.fillStyle = gr; g.fillRect(0, 0, 256, 256);
  g.strokeStyle = 'rgba(120,100,70,.35)'; g.lineWidth = 6; g.strokeRect(22, 22, 212, 212);
  if (kind === 'sk') { g.fillStyle = '#b3261e'; g.beginPath(); g.arc(128, 112, 62, Math.PI * .95, Math.PI * .05); g.lineTo(178, 150); g.quadraticCurveTo(178, 168, 162, 172); g.lineTo(162, 196); g.lineTo(94, 196); g.lineTo(94, 172); g.quadraticCurveTo(78, 168, 78, 150); g.closePath(); g.fill();
    g.fillStyle = '#f3ead6'; g.beginPath(); g.ellipse(103, 122, 17, 20, 0, 0, 7); g.ellipse(153, 122, 17, 20, 0, 0, 7); g.fill(); g.beginPath(); g.moveTo(128, 140); g.lineTo(118, 160); g.lineTo(138, 160); g.closePath(); g.fill();
    for (const x of [106, 122, 138]) g.fillRect(x, 178, 9, 18); }
  else if (kind === 'sh') { g.fillStyle = '#1f4f88'; g.beginPath(); g.moveTo(128, 52); g.lineTo(194, 76); g.lineTo(194, 128); g.quadraticCurveTo(190, 180, 128, 208); g.quadraticCurveTo(66, 180, 62, 128); g.lineTo(62, 76); g.closePath(); g.fill();
    g.strokeStyle = '#e9eef7'; g.lineWidth = 8; g.beginPath(); g.moveTo(128, 78); g.lineTo(128, 184); g.moveTo(84, 112); g.lineTo(172, 112); g.stroke(); }
  return c;
}
function scaled(cv, w, h) { const c = createCanvas(w, h), g = c.getContext('2d'); g.drawImage(cv, 0, 0, w, h); return c; }
function makeD20() {
  const R0 = .78, geo = new THREE.IcosahedronGeometry(R0, 0), pos = geo.attributes.position, uv = new Float32Array(pos.count * 2), info = [];
  const c = createCanvas(1280, 1024), x = c.getContext('2d'); x.fillStyle = '#fff'; x.fillRect(0, 0, 1280, 1024);
  for (let f = 0; f < 20; f++) {
    const n = f + 1, col = f % 5, row = Math.floor(f / 5), cx = col * 256, cy = row * 256;
    const A = [cx + 128, cy + 20], B = [cx + 18, cy + 210], C = [cx + 238, cy + 210];
    x.fillStyle = '#ffffff'; x.strokeStyle = 'rgba(0,0,0,.18)'; x.lineWidth = 6; x.beginPath(); x.moveTo(...A); x.lineTo(...B); x.lineTo(...C); x.closePath(); x.fill(); x.stroke();
    x.fillStyle = '#16110a'; x.font = '900 78px serif'; x.textAlign = 'center'; x.textBaseline = 'middle'; x.fillText(String(n), cx + 128, cy + 150);
    if (n === 6 || n === 9) x.fillRect(cx + 108, cy + 190, 40, 7);
    const toUV = p => [p[0] / 1280, 1 - p[1] / 1024]; uv.set([...toUV(A), ...toUV(B), ...toUV(C)], f * 6);
    const a = new THREE.Vector3().fromBufferAttribute(pos, f * 3), b = new THREE.Vector3().fromBufferAttribute(pos, f * 3 + 1), cc = new THREE.Vector3().fromBufferAttribute(pos, f * 3 + 2);
    const ctr = a.clone().add(b).add(cc).divideScalar(3); info.push({ normal: ctr.clone().normalize(), apex: a.clone().sub(ctr).normalize() });
  }
  geo.setAttribute('uv', new THREE.BufferAttribute(uv, 2)); geo.computeVertexNormals();
  // flat shading, as the PC game's d20 material
  const flat = geo.toNonIndexed(); flat.computeVertexNormals();
  return { geo: flat, canvas: c, info };
}

/* ---------------------------------------------------------- effect textures */
function soft(N, stops) { const c = createCanvas(N, N), g = c.getContext('2d'); const r = g.createRadialGradient(N / 2, N / 2, 0, N / 2, N / 2, N / 2 - 1); for (const [o, col] of stops) r.addColorStop(o, col); g.fillStyle = r; g.fillRect(0, 0, N, N); return c; }
function mistCanvas() {
  const c = createCanvas(64, 64), g = c.getContext('2d'); let seed = 7; const rnd = () => (seed = (seed * 16807) % 2147483647) / 2147483647;
  for (let i = 0; i < 5; i++) { const x = 20 + rnd() * 24, y = 20 + rnd() * 24, r = g.createRadialGradient(x, y, 0, x, y, 22 + rnd() * 8); r.addColorStop(0, 'rgba(255,255,255,.55)'); r.addColorStop(1, 'rgba(255,255,255,0)'); g.fillStyle = r; g.fillRect(0, 0, 64, 64); }
  return c;
}

(async () => {
  const datPath = process.argv[2], sndPath = process.argv[3];
  const add = [];
  // structures
  const K = G.K;
  const wall = G.makeStructure('wall', K(0, 0), { [K(0, 0)]: 'wall' }, { [K(0, 0)]: 'gg' }, { [K(0, 0)]: 2 }); if (wall.children[0]) wall.children[0].rotation.y = 0;
  add.push(['msh/st_wall', meshEntry(collect(wall))]);
  const wmap = { [K(0, 0)]: 'gw' }; for (const [dq, dr] of [[1, -1], [1, 0], [0, 1], [-1, 1], [-1, 0], [0, -1]]) wmap[K(dq, dr)] = 'gw';
  const bridge = G.makeStructure('bridge', K(0, 0), { [K(0, 0)]: 'bridge' }, wmap, { [K(0, 0)]: 2 }); if (bridge.children[0]) bridge.children[0].rotation.y = 0;
  add.push(['msh/st_bridge', meshEntry(collect(bridge))]);
  add.push(['msh/st_tower', meshEntry(collect(G.makeStructure('tower', K(0, 0), {}, {}, {})))]);
  const VK = [[0, 0], [3, 1], [5, -2], [1, 4]];
  for (const t of ['ruins', 'shrine']) VK.forEach(([q, r], i) => add.push(['msh/st_' + t + i, meshEntry(collect(G.makeStructure(t, K(q, r), {}, {}, {})))]));
  // holiday decorations
  const KINDS = ['lights', 'gift', 'cane', 'snowman', 'pumpkin', 'grave', 'heart', 'rose', 'hay', 'corn', 'egg', 'flower'];
  for (const kd of KINDS) for (let i = 0; i < 3; i++) { const [q, r] = VK[i]; const g = G.makeDeco(kd, K(q, r), kd === 'lights'); if (g) add.push(['msh/dc_' + kd + i, meshEntry(collect(g))]); }
  // scenery prototypes (the trees, grass, reeds, pebbles, crystals and merlons)
  for (const [kd, d] of Object.entries(G.DECOR)) { const m = new THREE.Mesh(d.geo, d.mat); add.push(['msh/d_' + kd, meshEntry(collect(group(m), kd === 'merlon' ? {} : {}))]); }
  console.error('meshes', add.length);
  // dice
  for (const k of ['sk', 'sh', 'b']) add.push(['tex/die_' + k, texEntry(rgba(scaled(faceTex(k), 64, 64)), GX_TF_RGB565, 4)]);
  const die = new G.ADD.RoundedBoxGeometry(1, 1, 1, 4, .16);
  const TYPES = ['sk', 'sh', 'sk', 'b', 'sh', 'sk'];
  const dmats = TYPES.map(t => { const m = new THREE.MeshStandardMaterial({ color: 0xffffff }); m.map = new THREE.Texture(); m.map.userData.hxName = 'die_' + t; return m; });
  add.push(['msh/die', meshEntry(collect(group(new THREE.Mesh(die, dmats))))]);
  const d20 = makeD20();
  add.push(['tex/d20', texEntry(rgba(scaled(d20.canvas, 320, 256)), GX_TF_I8, 1)]);
  { const m = new THREE.MeshStandardMaterial({ color: 0xffffff }); m.map = new THREE.Texture(); m.map.userData.hxName = 'd20'; add.push(['msh/d20', meshEntry(collect(group(new THREE.Mesh(d20.geo, m))))]); }
  { const b = Buffer.alloc(20 * 24); d20.info.forEach((f, i) => { [f.normal.x, f.normal.y, f.normal.z, f.apex.x, f.apex.y, f.apex.z].forEach((v, k) => b.writeFloatBE(v, i * 24 + k * 4)); }); add.push(['dat/d20', b]); }
  // effects
  add.push(['tex/mist', texEntry(rgba(mistCanvas()), GX_TF_IA8, 1)]);
  add.push(['tex/drop', texEntry(rgba(soft(32, [[0, 'rgba(255,255,255,1)'], [.45, 'rgba(225,242,255,.9)'], [1, 'rgba(200,230,255,0)']])), GX_TF_IA8, 1)]);
  add.push(['tex/blob', texEntry(rgba(soft(64, [[0, 'rgba(255,255,255,1)'], [.5, 'rgba(255,255,255,.55)'], [1, 'rgba(255,255,255,0)']])), GX_TF_IA8, 1)]);
  // portraits
  global.window = global.window || {}; eval(fs.readFileSync(path.join(__dirname, '..', 'js', 'portraits.js'), 'utf8'));
  let np = 0;
  for (const [id, b64] of Object.entries(window.PORTRAITS)) {
    const img = await loadImage(Buffer.from(b64, 'base64'));
    const c = createCanvas(64, 76), g = c.getContext('2d'); g.drawImage(img, 0, 0, 64, 76);
    add.push(['por/' + id, texEntry(rgba(c), GX_TF_RGB5A3, 1)]); np++;
  }
  console.error('portraits', np);
  // sound
  if (sndPath) { const s = fs.readFileSync(sndPath); let o = 4; const n = s.readUInt32BE(0); for (let i = 0; i < n; i++) { const name = s.toString('latin1', o, o + 24).replace(/\0.*$/, ''); const sz = s.readUInt32BE(o + 24); add.push([name, s.subarray(o + 28, o + 28 + sz)]); o += 28 + sz; } console.error('sounds', n); }
  // merge into hexbound.dat
  const old = fs.readFileSync(datPath); const cnt = old.readUInt32BE(8); const keep = [];
  const names = new Set(add.map(a => a[0]));
  for (let i = 0; i < cnt; i++) { const o = 12 + i * 32; const name = old.toString('latin1', o, o + 24).replace(/\0.*$/, ''); if (names.has(name)) continue; keep.push([name, old.subarray(old.readUInt32BE(o + 24), old.readUInt32BE(o + 24) + old.readUInt32BE(o + 28))]); }
  const entries = [...keep, ...add];
  for (const [n] of entries) if (n.length > 23) throw new Error('name too long: ' + n);
  const head = Buffer.alloc(12 + entries.length * 32); head.write('HXDT', 0); head.writeUInt32BE(2, 4); head.writeUInt32BE(entries.length, 8);
  let off = (head.length + 31) & ~31; const body = [];
  entries.forEach(([name, data], i) => { const o = 12 + i * 32; head.write(name, o); head.writeUInt32BE(off, o + 24); head.writeUInt32BE(data.length, o + 28); body.push({ off, data }); off = (off + data.length + 31) & ~31; });
  const file = Buffer.alloc(off); head.copy(file, 0); for (const b of body) b.data.copy(file, b.off);
  fs.writeFileSync(datPath, file);
  console.error('wrote', datPath, (file.length / 1048576).toFixed(2), 'MB,', entries.length, 'entries');
})().catch(e => { console.error(e); process.exit(1); });
