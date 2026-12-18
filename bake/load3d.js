// Runs the PC game's own 3D code (three.js + its board and miniature builders) in node,
// so the GameCube assets come straight from it: the same sculpted miniatures, terrain
// textures and structures, exported to GameCube formats by bake.js.
const fs = require('fs');
const path = require('path');
const { createCanvas } = require('@napi-rs/canvas');
const JS = path.join(__dirname, '..', 'js');

function fakeEl() {
  const e = { style: {}, dataset: {}, children: [], setAttribute() {}, appendChild(c) { this.children.push(c); return c; }, insertBefore(c) { return c; },
    remove() {}, addEventListener() {}, removeEventListener() {}, querySelector() { return null; }, querySelectorAll() { return []; },
    getBoundingClientRect() { return { left: 0, top: 0, width: 800, height: 600 }; }, classList: { add() {}, remove() {}, toggle() {}, contains() { return false; } } };
  return e;
}
function canvasEl() {
  const c = createCanvas(1, 1);
  for (const k of ['style', 'dataset']) c[k] = {};
  c.setAttribute = () => {}; c.remove = () => {}; c.addEventListener = () => {};
  c.getBoundingClientRect = () => ({ left: 0, top: 0, width: c.width, height: c.height });
  const gc = c.getContext.bind(c);
  c.getContext = t => t === '2d' ? gc('2d') : null;
  return c;
}
global.window = global;
global.document = {
  createElement: t => t === 'canvas' ? canvasEl() : fakeEl(),
  getElementById: () => fakeEl(), head: fakeEl(), body: fakeEl(), documentElement: fakeEl(),
  addEventListener() {}, querySelector() { return null; }, querySelectorAll() { return []; },
};
global.localStorage = { getItem() { return null; }, setItem() {} };
global.requestAnimationFrame = () => 0; global.cancelAnimationFrame = () => {};
global.addEventListener = () => {};
global.devicePixelRatio = 1;
global.innerWidth = 1280; global.innerHeight = 800;
if (!global.performance) global.performance = { now: () => Date.now() };

const three = fs.readFileSync(path.join(JS, 'three.js'), 'utf8').split('\n');
const gamejs = fs.readFileSync(path.join(JS, 'game.js'), 'utf8').split('\n');
const rules = fs.readFileSync(path.join(__dirname, '..', 'verify', 'rules_src.js'), 'utf8');
const lib = three.slice(3, 3038).join('\n');                // "use strict"; const THREE=...; ADD...
let g3d = three.slice(3042, 4520).join('\n');               // the board and miniature code
const cut = g3d.indexOf('/* ---------- units on the board ---------- */');
g3d = g3d.slice(0, cut);
// no GPU here: a stand-in renderer, and skip the environment map
g3d = g3d.replace(/try\{renderer=new THREE\.WebGLRenderer[^\n]*\n[^\n]*\n/, 'renderer={capabilities:{isWebGL2:true,getMaxAnisotropy:()=>8},shadowMap:{},outputColorSpace:0,toneMapping:0};\n')
         .replace('scene.environment=pmrem.fromScene(new ADD.RoomEnvironment(renderer),0.04).texture;', '')
         .replace('const pmrem=new THREE.PMREMGenerator(renderer);', '');
const stub = `var ui={sel:null,off:{}},S=null,LOCAL=true,DB=null,gameRef=null,myId='gc',readOnly=false,diceBusy=false,cv=document.createElement('canvas');
function renderAll(){}function toast(){}function draw(){}function flashRoll(){}function renderSide(){}function renderChips(){}function addGfxButton(){}`;
const body = `(function(){${lib}\n${stub}\n${rules}\n
${gamejs.slice(1431,1434).join('\n')}
${gamejs.slice(1511,1515).join('\n')}
return (function(){
${g3d}
return {THREE,ADD,figure,TX,buildTerrain:typeof buildTerrain==='function'?buildTerrain:null,makeStructure:typeof makeStructure==='function'?makeStructure:null,makeDeco:typeof makeDeco==='function'?makeDeco:null,
  DECOR:typeof DECOR!=='undefined'?DECOR:null,hash:typeof hash==='function'?hash:null,TERR:typeof TERR!=='undefined'?TERR:null,V3:typeof V3!=='undefined'?V3:null,
  CARD,CARDS,BODY,FIGM,TOPM,SIDEM,SM,WATER:typeof WATER!=='undefined'?WATER:null,genMap,P,K,setR(r){R=r},get R(){return R},PREBUILT,prebuiltMap};
})();
})()`;
module.exports = (0, eval)(body);
