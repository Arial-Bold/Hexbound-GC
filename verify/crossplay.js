// Crossplay check: a PC player (the PC game's own rules, its WebSocket client protocol and the
// app's LAN finder), against the GameCube program running in the PC test build.
//   node crossplay.js pchost   the PC app's real server.js hosts; the GameCube finds the room
//                              by its code (UDP 47801), takes seat 2 and drafts against the PC
//   node crossplay.js gchost   the GameCube hosts; the PC finds it by the room code, takes
//                              seat 2 and drafts against it
// Prints PASS or FAIL lines; the GameCube side is driven by pc/scripts/xplay_*.txt.
const fs = require('fs');
const path = require('path');
const APP = process.env.HB_APP || '/home/claude/src_in/app';
const src = fs.readFileSync(__dirname + '/rules_src.js', 'utf8');
const stub = `var ui={sel:null,off:{}},S=null,LOCAL=false,DB=null,gameRef=null,myId='pc1',readOnly=false,diceBusy=false;
function renderAll(){}function toast(){}function draw(){}function flashRoll(){}function renderSide(){}function renderChips(){}
var localStorage={getItem(){return null},setItem(){}};`;
const G = new Function(stub + src + `
function commit(fn){if(!S)return;const n=structuredClone(S);fn(n);n.rev=(S.rev||0)+1;n.w=myId+':'+Math.random().toString(36).slice(2,7);n.updated=Date.now();S=n;syncR()}
return { newState, startDraft, draftSeat, draftPick, canAfford, budgetFor, pts, autoZones, CARDS, CARD,
  get S(){return S}, set S(v){S=v}, set R(r){R=r}, syncR };`)();

const mode = process.argv[2] || 'pchost';
const log = (...a) => console.log('[pc]', ...a);
let failed = false; const fail = m => { failed = true; console.log('FAIL', m); }, pass = m => console.log('PASS', m);
const sleep = ms => new Promise(r => setTimeout(r, ms));

/* the PC game's makeWsDB, cut down: sub / set / get / acquire, snapshots */
function client(addr) {
  const ws = new WebSocket('ws://' + addr); let seq = 0; const waits = new Map(), subs = new Map();
  const ready = new Promise((res, rej) => { ws.onopen = res; ws.onerror = rej; });
  ws.onmessage = e => { const m = JSON.parse(e.data); if (m.t === 'res') { const w = waits.get(m.id); if (w) { waits.delete(m.id); w(m); } } else if (m.t === 'snap') { const f = subs.get(m.key); if (f) f(m.data); } else if (m.t === 'list' && subs.has('list')) subs.get('list')(m.data); };
  const req = o => new Promise(res => { const id = ++seq; o.id = id; waits.set(id, res); ws.send(JSON.stringify(o)); });
  return { ready, ws, req, sub(key, f) { subs.set(key, f); ws.send(JSON.stringify({ t: 'sub', key })); }, list(f) { subs.set('list', f); ws.send('{"t":"list"}'); } };
}
function commit(c, code, fn) { const S = G.S; const n = structuredClone(S); fn(n); n.rev = (S.rev || 0) + 1; n.w = 'pc1:' + Math.random().toString(36).slice(2, 7); n.updated = Date.now(); G.S = n; G.syncR(); return c.req({ t: 'set', key: 'games/' + code, data: n }); }
function pickFor(seat) { const S = G.S; const left = G.budgetFor(S, seat) - G.pts(S, seat), owned = new Set(Object.values(S.army || {}).flat()); return G.CARDS.find(c => !owned.has(c.id) && c.p <= left); }

async function draftAgainst(c, code, me, other) {
  // play our draft picks until the GameCube has picked at least once
  const t0 = Date.now();
  while (Date.now() - t0 < 240000) {
    const S = G.S;
    if (S.phase === 'draft' && G.draftSeat(S) === me) { const card = pickFor(me); if (card) { log('picks', card.n); G.draftPick(card.id); await c.req({ t: 'set', key: 'games/' + code, data: G.S }); } }
    const armyOther = (S.army && S.army[other]) || [];
    if (armyOther.length) { pass('the GameCube drafted ' + armyOther.map(id => G.CARD[id].n).join(', ') + ' (seen on the PC)'); return true; }
    await sleep(300);
  }
  fail('the GameCube never drafted'); return false;
}

(async () => {
  if (mode === 'pchost') {
    const { startServer } = require(path.join(APP, 'server.js')); const { startResponder } = require(path.join(APP, 'lanfind.js'));
    await startServer(47800, '/tmp/xplay_games.json');
    const code = 'XPLY';
    startResponder(k => k === code, 47800);
    const c = client('127.0.0.1:47800'); await c.ready;
    G.R = 9; const s = G.newState({ code, host: 'pc1', n: 2, budget: 300, R: 9 }); s.seats[0] = { id: 'pc1', name: 'PC Player' }; G.S = s;
    let gotSeat = false;
    c.sub('games/' + code, d => { if (d && (d.rev >= G.S.rev) && d.w !== G.S.w) { G.S = d; G.syncR(); } if (d && d.seats[1] && !gotSeat) { gotSeat = true; pass('the GameCube took seat 2 as "' + d.seats[1].name + '" (id ' + d.seats[1].id + ')'); } });
    await c.req({ t: 'set', key: 'games/' + code, data: s });
    log('hosting room', code, '- waiting for the GameCube');
    const t0 = Date.now(); while (!gotSeat && Date.now() - t0 < 120000) await sleep(200);
    if (!gotSeat) { fail('the GameCube never took a seat'); process.exit(1); }
    await sleep(500);
    await commit(c, code, s => { if (s.seats.some((_, i) => !Object.values(s.zones).includes(i))) G.autoZones(s); G.startDraft(s); });
    log('started the draft');
    await draftAgainst(c, code, 0, 1);
  } else {
    const { findGame } = require(path.join(APP, 'lanfind.js'));
    // the GameCube creates the room; read its code from the list, then find it the way the app does
    let code = null; const probe = client('127.0.0.1:47800');
    for (let i = 0; i < 60 && !code; i++) { try { await probe.ready; break; } catch (e) { await sleep(500); } }
    await new Promise(res => { probe.list(l => { const g = l.find(x => x.code && x.phase); if (g) { code = g.code; res(); } }); setTimeout(res, 20000); });
    if (!code) { fail('no game listed on the GameCube'); process.exit(1); }
    probe.ws.close();
    const found = await findGame(code);
    if (found) pass('found room ' + code + ' on the network at ' + found.host + ':' + found.port + ' (the GameCube answered the LAN search)'); else { fail('the LAN search found no room ' + code); process.exit(1); }
    const c = client((found.host === 'localhost' ? '127.0.0.1' : found.host) + ':' + found.port); await c.ready;
    c.sub('games/' + code, d => { if (d && (!G.S || d.rev >= G.S.rev) && (!G.S || d.w !== G.S.w)) { G.S = d; G.syncR(); } });
    for (let i = 0; i < 50 && !G.S; i++) await sleep(100);
    // takeSeat, as the PC game does it: a lease, read, then commit
    let lease = { acquired: false }; for (let i = 0; i < 30 && !lease.acquired; i++) lease = await c.req({ t: 'acquire', key: 'games/' + code, holder: 'pc1', ttl: 1000 });
    const r = await c.req({ t: 'get', key: 'games/' + code }); G.S = r.data; G.syncR();
    await commit(c, code, s => { s.seats[1] = { id: 'pc1', name: 'PC Player' }; });
    pass('took seat 2 in the GameCube\'s game ' + code);
    log('waiting for the GameCube host to start the draft');
    const t0 = Date.now(); while (G.S.phase !== 'draft' && Date.now() - t0 < 120000) await sleep(200);
    if (G.S.phase !== 'draft') { fail('the GameCube never started the draft'); process.exit(1); }
    pass('the GameCube host started the draft');
    await draftAgainst(c, code, 1, 0);
  }
  console.log(failed ? 'RESULT FAIL' : 'RESULT PASS');
  process.exit(failed ? 1 : 0);
})().catch(e => { console.log('FAIL', e && e.stack || e); process.exit(1); });
