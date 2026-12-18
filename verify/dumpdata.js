// Evaluates the game's own data and map code and writes it out as JSON for the C tables.
const fs=require('fs');
const src=fs.readFileSync(__dirname+'/rules_src.js','utf8');
const stub=`var ui={sel:null,off:{}},S=null,LOCAL=true,DB=null,gameRef=null,myId='me',readOnly=false,diceBusy=false;
function renderAll(){}function toast(){}function draw(){}function flashRoll(){}function renderSide(){}function renderChips(){}
var localStorage={getItem(){return null},setItem(){}};`;
const fn=new Function(stub+src+`
return {ABIL,CARDS,CARD,BODY,HBODY,TERR,TERR_NOTE,UNDER,STRUCT,PREBUILT,BOARDS,SEATC,FACES,DIRS,NB,BOT_NAMES,LEVELS,LV_NAME,LV_NOTE,LV_BONUS,
  DECO_KINDS, prebuilt:(()=>{const o={};for(const [r] of BOARDS){R=r;o[r]={};for(const [id] of PREBUILT){o[r][id]=prebuiltMap(id)}}R=9;return o})()}`);
const d=fn();
d.CARD_EXTRA={zcrypt:d.CARD.zcrypt,hivespire:d.CARD.hivespire};
delete d.CARD;
fs.writeFileSync(__dirname+'/data.json',JSON.stringify(d));
console.log('cards',d.CARDS.length,'abil',Object.keys(d.ABIL).length,'prebuilt sizes',Object.keys(d.prebuilt));
for(const r in d.prebuilt){let n=0;for(const id in d.prebuilt[r])n+=Object.keys(d.prebuilt[r][id].map).length;console.log(r,n)}
