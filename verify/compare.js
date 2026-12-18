// Compares the C port's states (replay.c output) with the JavaScript reference (ref.js).
// Objects compare by members; the hex tables (map, zones, struct, deco) also by key order,
// since the JavaScript iterates them in that order.
//   node compare.js ref.json c.out
const fs = require('fs');
const readline = require('readline');
function lines(f) { return readline.createInterface({ input: fs.createReadStream(f), crlfDelay: Infinity })[Symbol.asyncIterator](); }
const ORDERED = new Set(['map', 'zones', 'struct', 'deco']);
function diff(a, b, path) {
  if (typeof a !== typeof b || (a === null) !== (b === null) || Array.isArray(a) !== Array.isArray(b)) return path + ': ' + JSON.stringify(a)?.slice(0, 200) + ' vs ' + JSON.stringify(b)?.slice(0, 200);
  if (a === null || typeof a !== 'object') return a === b || (Number.isNaN(a) && Number.isNaN(b)) ? null : path + ': ' + JSON.stringify(a) + ' vs ' + JSON.stringify(b);
  if (Array.isArray(a)) { if (a.length !== b.length) return path + ': length ' + a.length + ' vs ' + b.length + ' ' + JSON.stringify(a).slice(0, 300) + ' | ' + JSON.stringify(b).slice(0, 300); for (let i = 0; i < a.length; i++) { const d = diff(a[i], b[i], path + '[' + i + ']'); if (d) return d; } return null; }
  const ka = Object.keys(a), kb = Object.keys(b);
  const last = path.split('.').pop();
  if (ORDERED.has(last) && ka.join('|') !== kb.join('|')) return path + ': key order ' + ka.slice(0, 12).join(' ') + ' ... vs ' + kb.slice(0, 12).join(' ');
  for (const k of new Set([...ka, ...kb])) { if (!(k in a) || !(k in b)) return path + '.' + k + ': ' + (k in a ? 'only in JS ' + JSON.stringify(a[k])?.slice(0, 200) : 'only in C ' + JSON.stringify(b[k])?.slice(0, 200)); const d = diff(a[k], b[k], path + '.' + k); if (d) return d; }
  return null;
}
(async () => {
  const A = lines(process.argv[2]), B = lines(process.argv[3]);
  let ok = 0, bad = 0, states = 0, seed = null, fail = null, i = 0;
  const finish = () => { if (seed === null) return; if (fail) { bad++; if (bad <= 12) console.log('game ' + seed + ' differs at ' + fail); } else ok++; };
  for (;;) {
    const a = await A.next(), b = await B.next();
    if (a.done && b.done) break;
    const la = a.done ? null : a.value, lb = b.done ? null : b.value;
    if (la && la.startsWith('game ')) {
      finish(); seed = +la.slice(5); fail = null; i = 0;
      if (lb !== la) { fail = 'C out of step: ' + (lb || '').slice(0, 60); // resync B to this game
        let x = lb; while (x !== la) { const n = await B.next(); if (n.done) break; x = n.value; } }
      continue;
    }
    if (fail) { if (lb && lb.startsWith('game ')) { /* C ended early */ } continue; }
    if (lb === null || lb.startsWith('game ')) { fail = 'C stopped at state ' + i; continue; }
    const d = diff(JSON.parse(la), JSON.parse(lb), 'S'); states++;
    if (d) fail = 'state ' + i + ' (' + JSON.parse(la).phase + '): ' + d;
    i++;
  }
  finish();
  console.log(ok + ' games match, ' + bad + ' differ (' + states + ' states compared)');
  process.exit(bad ? 1 : 0);
})();
