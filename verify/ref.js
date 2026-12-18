// Plays seeded games with the PC game's own rule code (index.html, unchanged) and records
// every committed state plus the actions taken. replay.c plays the same actions with the
// C rules; compare.js checks every state matches.
//   node ref.js <games> <firstSeed> > ref.out
const fs = require('fs');
const src = fs.readFileSync(__dirname + '/rules_src.js', 'utf8');

function mulberry(a) { return () => { a |= 0; a = a + 0x6D2B79F5 | 0; let t = Math.imul(a ^ a >>> 15, 1 | a); t = t + Math.imul(t ^ t >>> 7, 61 | t) ^ t; return ((t ^ t >>> 14) >>> 0) / 4294967296; }; }
// the same stable merge sort the C port uses (random comparators must shuffle the same way)
function msort(a, tmp, lo, hi, cmp) {
  if (hi - lo < 2) return; const mid = (lo + hi) >> 1; msort(a, tmp, lo, mid, cmp); msort(a, tmp, mid, hi, cmp);
  let i = lo, j = mid, k = 0;
  while (i < mid && j < hi) { if (cmp(a[i], a[j]) > 0) tmp[k++] = a[j++]; else tmp[k++] = a[i++]; }
  while (i < mid) tmp[k++] = a[i++]; while (j < hi) tmp[k++] = a[j++];
  for (let x = 0; x < k; x++) a[lo + x] = tmp[x];
}
Array.prototype.sort = function (cmp) {
  if (!cmp) cmp = (a, b) => { a = String(a); b = String(b); return a < b ? -1 : a > b ? 1 : 0; };
  const a = Array.from(this); msort(a, new Array(a.length), 0, a.length, (x, y) => { const r = cmp(x, y); return r; });
  for (let i = 0; i < a.length; i++) this[i] = a[i]; return this;
};
const NOW = 1700000000000;
Date.now = () => NOW;

const H = {}; // hooks into the game's scope
const stub = `var ui={sel:null,off:{},botSpeed:'fast',botPaused:false},S=null,LOCAL=true,DB=null,gameRef=null,myId='gc',readOnly=false,diceBusy=false;
function renderAll(){}function toast(){}function draw(){}function flashRoll(){}function renderSide(){}function renderChips(){}
var localStorage={getItem(){return null},setItem(){}};`;
const api = new Function('H', stub + src + `
function commit(fn){if(!S)return;const n=structuredClone(S);fn(n);n.rev=(S.rev||0)+1;n.w=myId+':'+Math.random().toString(36).slice(2,7);n.updated=Date.now();S=n;syncR();H.snap(S)}
async function botWait(){while(S&&S.pend)pendRoll()}
async function waitPend(){while(S&&S.pend)pendRoll()}
function createLocal(n,budget,cfg,size){const code='LOCAL';const s=newState({code,host:myId,n,budget,R:size||null});
  LOCAL=true;s.bots={};const names=[...BOT_NAMES].sort(()=>Math.random()-.5);let hn=0;
  s.seats=s.seats.map((_,i)=>{const t=(cfg&&cfg[i])||'human';if(t!=='human'){s.bots[i]=t;return {id:myId,name:names[i]+' ('+LV_NAME[t]+')'}}hn++;return {id:myId,name:'Player '+(i+1)}});
  if(Object.keys(s.bots).length)log(s,'Offline game against '+Object.values(s.bots).map(l=>LV_NAME[l]).join(', ')+' bot'+(Object.keys(s.bots).length>1?'s':'')+'.');
  S=s;syncR();H.snap(S)}
return {
  get S(){return S}, set S(v){S=v},
  createLocal, commit, botActor, botAct, pendRoll, rollInit, draftSeat, deploySeats, needOrders, cardsAlive, moveOpts, targetsFor, atkLeft, unitAt,
  doMove, doAttack, endTurn, submitOrders, setReady, startDraft, autoZones, genMap, genStruct, applyMapChoice, draftPick, draftPass, canAfford, budgetFor, pts,
  log, seatName, classic, isBot, CARD, CARDS, PREBUILT, P, K, dist, hasTree, taken, syncR, setR(r){R=r},
};`)(H);

async function play(seed, out) {
  const rng = mulberry(seed);
  Math.random = rng;
  const drv = mulberry(seed ^ 0x5bd1e995); const pick = a => a[Math.floor(drv() * a.length)];
  const snaps = [], ev = [];
  H.snap = s => snaps.push(JSON.stringify(s));
  const levels = ['beginner', 'easy', 'normal', 'hard', 'brutal'];
  const n = pick([2, 2, 2, 3, 3, 4, 5, 6]);
  const humans = drv() < .35 ? 0 : 1 + Math.floor(drv() * Math.min(n, 2));
  const cfg = []; for (let i = 0; i < n; i++) cfg.push(i < humans ? 'human' : pick(levels));
  for (let i = cfg.length - 1; i > 0; i--) { const j = Math.floor(drv() * (i + 1)); [cfg[i], cfg[j]] = [cfg[j], cfg[i]]; }
  const budget = pick([300, 400, 500, 500, 700]);
  const size = pick([0, 0, 9, 11, 11, 14]);
  const manual = drv() < .6, order = drv() < .5 ? 'fixed' : 'random';
  const maps = ['random', 'random', ...api.PREBUILT.map(p => p[0])];
  const map = pick(maps);
  ev.push(['create', n, budget, size, manual ? 1 : 0, order === 'fixed' ? 1 : 0, map, ...cfg]);
  api.createLocal(n, budget, cfg, size);
  api.commit(s => { s.manual = manual; s.turnOrder = order; if (map !== 'random') { const nm = api.applyMapChoice(s, map); if (nm) { api.log(s, 'Battlefield: ' + nm + '.'); api.startDraft(s); } } });
  let steps = 0, turnSteps = 0, lastTurnKey = '';
  while (api.S.phase !== 'over' && steps++ < 4000) {
    const S = api.S; api.syncR();
    if (S.pend) { ev.push(['pend']); api.pendRoll(); continue; }
    if (S.phase === 'battle' && S.turn.stage === 'init') { const it = S.turn.init; const b = it.group.find(i => it.cur[i] == null); ev.push(['init', b]); api.commit(s => api.rollInit(s, b)); continue; }
    const a = api.botActor();
    if (a !== null) { ev.push(['bot', a === 'auto' ? 99 : a]); await api.botAct(a); continue; }
    // a person's move, chosen at random from what the rules allow
    if (S.phase === 'lobby' || S.phase === 'map') {
      if (drv() < .4) { const k = pick(['hills', 'lava', 'islands', 'frozen', 'swamp', 'castle', 'flat']); ev.push(['genmap', k]); api.commit(s => { s.map = api.genMap(k); s.struct = api.genStruct(k, s.map); s.deco = {}; s.mapName = null; api.autoZones(s); }); continue; }
      ev.push(['todraft']);
      const bad = S.seats.findIndex((_, i) => !Object.values(S.zones).includes(i)); api.commit(s => { if (bad >= 0) api.autoZones(s); api.startDraft(s); }); continue;
    }
    if (S.phase === 'draft') {
      const seat = api.draftSeat(S); const t = api.taken(S, seat), left = api.budgetFor(S, seat) - api.pts(S, seat);
      const pool = api.CARDS.filter(c => !t.has(c.id) && c.p <= left);
      if (!pool.length || drv() < .08) { ev.push(['pass']); api.draftPass(); continue; }
      const c = pick(pool).id; ev.push(['pick', c]); api.draftPick(c); continue;
    }
    if (S.phase === 'deploy') {
      const seat = api.deploySeats(S).find(i => !api.isBot(i) && !(S.deploy.ready || {})[i]);
      const un = S.units.filter(u => u.o === seat && !u.k);
      const free = Object.keys(S.zones).filter(k => S.zones[k] === seat && !api.unitAt(S, k) && !api.hasTree(S, k));
      if (un.length && free.length && drv() < .7) { const u = pick(un), k = pick(free); ev.push(['place', u.id, k]); api.commit(s => { const x = s.units.find(v => v.id === u.id); if (x && !x.k && !api.unitAt(s, k) && s.phase === 'deploy') x.k = k; }); continue; }
      ev.push(['ready', seat]); api.commit(s => api.setReady(s, seat, true)); continue;
    }
    if (S.phase === 'battle' && api.classic(S) && S.turn.stage === 'orders') {
      const seat = api.needOrders(S).find(i => !api.isBot(i)); const cs = api.cardsAlive(S, seat);
      const o = { 1: pick(cs), 2: pick(cs), 3: pick(cs), X: pick(cs) };
      ev.push(['orders', seat, o[1], o[2], o[3], o.X]); api.commit(s => api.submitOrders(s, seat, o)); continue;
    }
    if (S.phase === 'battle') {
      const t = S.turn, seat = t.seat;
      const key = t.round + ':' + t.idx; if (key !== lastTurnKey) { lastTurnKey = key; turnSteps = 0; }
      if (!t.card) {
        const cs = [...new Set(S.units.filter(u => u.o === seat && u.hp > 0 && u.k && api.CARD[u.card].k !== 'Base').map(u => u.card))];
        if (!cs.length || drv() < .05) { ev.push(['end']); api.commit(s => { api.log(s, api.seatName(s, s.turn.seat) + (s.turn.card ? ' ends the turn of ' + api.CARD[s.turn.card].n : ' passes') + '.'); api.endTurn(s); }); continue; }
        const c = pick(cs); ev.push(['card', c]); api.commit(s => { s.turn.card = c; }); continue;
      }
      const figs = S.units.filter(u => u.card === t.card && u.o === seat && u.hp > 0 && u.k);
      const moves = [], atks = [];
      for (const u of figs) {
        if (!t.attacking && !t.moved[u.id]) for (const k of Object.keys(api.moveOpts(S, u).dest)) moves.push([u.id, k]);
        const tg = api.targetsFor(S, u); for (const k in tg) atks.push([u.id, k]);
      }
      const r = drv();
      if (turnSteps++ < 12 && atks.length && r < .55) { const [uid, k] = pick(atks); ev.push(['attack', uid, k]); api.doAttack(uid, k); continue; }
      if (turnSteps < 12 && moves.length && r < .85) { const [uid, k] = pick(moves); ev.push(['move', uid, k]); api.doMove(uid, k); continue; }
      ev.push(['end']); api.commit(s => { api.log(s, api.seatName(s, s.turn.seat) + (s.turn.card ? ' ends the turn of ' + api.CARD[s.turn.card].n : ' passes') + '.'); api.endTurn(s); }); continue;
    }
    break;
  }
  out.push({ seed, ev, snaps });
}

(async () => {
  const games = +(process.argv[2] || 20), first = +(process.argv[3] || 1);
  const outFile = process.argv[4] || 'ref.json';
  const out = [];
  for (let g = 0; g < games; g++) { await play(first + g, out); }
  // events as plain lines for the C replayer, snapshots as JSON for the comparer
  const lines = [];
  for (const o of out) { lines.push('game ' + o.seed); for (const e of o.ev) lines.push(e.join(' ')); lines.push('endgame'); }
  fs.writeFileSync(outFile.replace(/\.json$/, '.ev'), lines.join('\n') + '\n');
  const fd = fs.openSync(outFile, 'w');
  for (const o of out) { fs.writeSync(fd, 'game ' + o.seed + '\n'); for (const x of o.snaps) fs.writeSync(fd, x + '\n'); }
  fs.closeSync(fd);
  let ns = 0; out.forEach(o => ns += o.snaps.length);
  console.error(games + ' games, ' + ns + ' states');
})();
