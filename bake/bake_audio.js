// Renders the PC game's music and sound effects with its own synthesizer (the AUD block of
// game.js, run on a Web Audio implementation for node) and packs them for the GameCube as
// 4-bit IMA ADPCM at 32 kHz.
//   node bake_audio.js <out.json-list dir>
// Writes snd/<name> entries (see adpcm()) into a JSON-free pack file that bake_extra.js adds
// to hexbound.dat:  snd.pack = u32 count, then {char name[24], u32 size, data}.
//
// Music: each looping song is rendered for two of its 32-bar cycles; the second cycle is
// kept, so it already carries the first cycle's reverb and release tails and loops
// seamlessly. Victory and defeat play once.
const fs = require('fs');
const path = require('path');
const WA = require('node-web-audio-api');
const RATE = 32000;
const MUSIC_GAIN = .78;   // the battle song peaks at 1.24 as rendered; this keeps every song inside 16 bits

const gamejs = fs.readFileSync(path.join(__dirname, '..', 'js', 'game.js'), 'utf8').split('\n');
let src = gamejs.slice(1861, 2030).join('\n');
src = src.replace(/44100/g, String(RATE));
const env = `var localStorage={getItem(){return null},setItem(){}};var addEventListener=()=>{};var document={addEventListener(){}};
var window={AudioContext:null};var OfflineAudioContext=WA.OfflineAudioContext;`;
const AUD = new Function('WA', env + src + '\nreturn AUD;')(WA);
AUD.cfg.music = 1; AUD.cfg.sfx = 1; AUD.cfg.mute = false;

/* ---------------------------------------------------------- IMA ADPCM */
const STEP = [7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,73,80,88,97,107,118,130,143,157,173,190,209,230,253,279,307,337,371,408,449,494,544,598,658,724,796,876,963,1060,1166,1282,1411,1552,1707,1878,2066,2272,2499,2749,3024,3327,3660,4026,4428,4871,5358,5894,6484,7132,7845,8630,9493,10442,11487,12635,13899,15289,16818,18500,20350,22385,24623,27086,29794,32767];
const IDX = [-1,-1,-1,-1,2,4,6,8,-1,-1,-1,-1,2,4,6,8];
const BLOCK = 1024;   // samples per channel per block; each block restarts the predictor
// one channel's block: s16 predictor, u8 step index, u8 0, then BLOCK/2 bytes (low nibble first)
function encBlock(x, out) {
  let pred = x[0] | 0, idx = 0;
  // a good starting step for this block
  let best = 0; for (let i = 1; i < Math.min(8, x.length); i++) best = Math.max(best, Math.abs(x[i] - x[i - 1]));
  while (idx < 88 && STEP[idx] < best / 2) idx++;
  out.writeInt16BE(pred, 0); out[2] = idx; out[3] = 0;
  for (let i = 0; i < BLOCK; i++) {
    const s = i < x.length ? x[i] : 0; const step = STEP[idx];
    let d = s - pred, code = 0; if (d < 0) { code = 8; d = -d; }
    let diff = step >> 3;
    if (d >= step) { code |= 4; d -= step; diff += step; }
    if (d >= step >> 1) { code |= 2; d -= step >> 1; diff += step >> 1; }
    if (d >= step >> 2) { code |= 1; diff += step >> 2; }
    pred += (code & 8) ? -diff : diff; pred = Math.max(-32768, Math.min(32767, pred));
    idx = Math.max(0, Math.min(88, idx + IDX[code]));
    const b = 4 + (i >> 1); if (i & 1) out[b] |= code << 4; else out[b] = code;
  }
}
// "snd": u32 rate, u8 channels, u8 loop, u16 0, u32 samples, u32 blocks; then per block, per channel, 4+512 bytes
function adpcm(chans, loop) {
  const n = chans[0].length, nb = Math.ceil(n / BLOCK), nc = chans.length;
  const head = Buffer.alloc(16); head.writeUInt32BE(RATE, 0); head[4] = nc; head[5] = loop ? 1 : 0; head.writeUInt32BE(n, 8); head.writeUInt32BE(nb, 12);
  const body = Buffer.alloc(nb * nc * (4 + BLOCK / 2));
  const pcm = chans.map(c => Int16Array.from(c, v => Math.max(-32768, Math.min(32767, Math.round(v * 32767)))));
  let o = 0;
  for (let b = 0; b < nb; b++) for (let c = 0; c < nc; c++) { encBlock(pcm[c].subarray(b * BLOCK, b * BLOCK + BLOCK), body.subarray(o, o + 4 + BLOCK / 2)); o += 4 + BLOCK / 2; }
  return Buffer.concat([head, body]);
}
function trim(chans, floor) {   // cut the silent end (sound effects)
  let end = chans[0].length;
  while (end > 1 && chans.every(c => Math.abs(c[end - 1]) < floor)) end--;
  end = Math.min(chans[0].length, end + 64);
  return chans.map(c => c.subarray(0, end));
}
const gain = (chans, g) => chans.map(c => c.map(v => v * g));
const peak = chans => chans.reduce((m, c) => { for (const v of c) m = Math.max(m, Math.abs(v)); return m; }, 0);

const SONGS = { menu: { bpm: 72, bars: 32, loop: true }, battle: { bpm: 118, bars: 32, loop: true }, victory: { bpm: 96, bars: 3 }, defeat: { bpm: 60, bars: 2 } };
// every sound effect the game plays, with the arguments it plays them with; random ones get variants
const FX = [
  ['click'], ['hover'], ['open'], ['close'], ['deny'], ['card'], ['place'], ['heal'], ['turn'], ['yourturn'], ['phase'], ['warhorn'], ['init'], ['achieve'],
  ['tick', 0, 0], ['tick', 1, 1.5], ['tick', 2, 3],
  ['build', 0], ['build', 1], ['build', 2],
  ['step', 'l', false], ['step', 'h', true],
  ['icestep', 'l0', false], ['icestep', 'l1', false], ['icestep', 'h', true],
  ['squelch', 'l0', false], ['squelch', 'l1', false], ['squelch', 'h', true],
  ['splash', 's', false], ['splash', 'b', true],
  ['wing'], ['swing'], ['shot'], ['hit', 0], ['hit', 1], ['block'], ['death', 0], ['death', 1], ['rise'],
  ['dice', 1, 1], ['dice', 2, 2], ['dice', 3, 3], ['dice', 4, 4], ['dice', 5, 5], ['dice', 6, 6], ['dice', 8, 8], ['dice', 10, 10], ['dice', 'q', 3, .6],
  ['d20'],
];

(async () => {
  const outDir = process.argv[2] || '.';
  const pack = [];
  for (const [name, s] of Object.entries(SONGS)) {
    const L = s.bars * 4 * 60 / s.bpm, start = .6;   // the first bar starts .6 s in (startTrack)
    const t0 = Date.now();
    if (s.loop) {
      const buf = await AUD.renderOffline(name, start + 2 * L + .2);
      const a = Math.round((start + L) * RATE), b = a + Math.round(L * RATE);
      const ch = gain([0, 1].map(c => buf.getChannelData(c).slice(a, b)), MUSIC_GAIN);
      pack.push(['snd/m_' + name, adpcm(ch, true)]);
      console.error(name, L.toFixed(1) + 's loop', 'peak', peak(ch).toFixed(2), ((Date.now() - t0) / 1000).toFixed(1) + 's');
    } else {
      const buf = await AUD.renderOffline(name, start + L + 5);
      const ch = gain(trim([0, 1].map(c => buf.getChannelData(c).slice(Math.round(start * RATE))), .0015), MUSIC_GAIN);
      pack.push(['snd/m_' + name, adpcm(ch, false)]);
      console.error(name, (ch[0].length / RATE).toFixed(1) + 's', 'peak', peak(ch).toFixed(2));
    }
  }
  let total = 0;
  for (const [fx, ...rest] of FX) {
    let variant = '', args = rest;
    if (['tick', 'build', 'step', 'icestep', 'squelch', 'splash', 'hit', 'death', 'dice'].includes(fx)) { variant = String(rest[0]); args = rest.slice(1); }
    const sec = fx === 'warhorn' ? 5.5 : fx === 'dice' || fx === 'd20' ? 4.5 : fx === 'rise' || fx === 'achieve' ? 4.5 : 3.6;
    const buf = await AUD.renderFx(fx, sec, args[0], args[1]);
    const ch = trim([0, 1].map(c => buf.getChannelData(c).slice(Math.round(.01 * RATE))), .0012);
    { const pk = peak(ch); if (pk > .97) for (const c of ch) for (let i = 0; i < c.length; i++) c[i] *= .97 / pk; }
    const name = 'snd/' + fx + (variant !== '' ? '_' + variant : '');
    pack.push([name, adpcm(ch, false)]); total += ch[0].length;
  }
  console.error(FX.length, 'sound effects,', (total / RATE).toFixed(1) + 's');
  const parts = [Buffer.alloc(4)]; parts[0].writeUInt32BE(pack.length);
  for (const [n, d] of pack) { const h = Buffer.alloc(28); h.write(n, 0); h.writeUInt32BE(d.length, 24); parts.push(h, d); }
  const all = Buffer.concat(parts);
  fs.writeFileSync(path.join(outDir, 'snd.pack'), all);
  console.error('snd.pack', (all.length / 1048576).toFixed(2), 'MB');
})().catch(e => { console.error(e); process.exit(1); });
