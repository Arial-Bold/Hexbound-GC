
/* ================= DATA ================= */
const ABIL={
  fly:{n:'Flying',d:'Moves over anything and ignores climbing. Only its first step can draw a parting strike.'},
  phase:{n:'Shadowstep',d:'Moves through enemies and never takes parting strikes.'},
  swim:{n:'Tidewalker',d:'Water does not end its move.'},
  lava:{n:'Ashborn',d:'Lava never burns it or ends its move.'},
  twin:{n:'Twin Strike',d:'Each figure attacks twice per turn.'},
  mend:{n:'Mend',d:'Instead of attacking, heal 1 wound on an adjacent ally.'},
  rage:{n:'Bloodrage',d:'+1 attack die while wounded.'},
  bulwark:{n:'Shield Wall',d:'+1 defense die for each adjacent ally (max +2).'},
  eagle:{n:'High Sight',d:'+1 range when shooting at a lower target.'},
  sweep:{n:'Whirlwind',d:'A melee attack strikes every adjacent enemy.'},
  riposte:{n:'Riposte',d:'In melee, if its shields beat the skulls, the attacker takes 1 wound.'},
  blink:{n:'Blur',d:'Always counts 1 extra shield when defending.'},
  pierce:{n:'Piercing',d:'Its targets roll 1 fewer defense die.'},
  steady:{n:'Sure-footed',d:'Never takes parting strikes.'},
  leap:{n:'Leap',d:'Climbs or drops any height in one step at normal cost.'},
  regen:{n:'Regenerate',d:'Each of its figures heals 1 wound at the end of its turn.'},
  venom:{n:'Venom',d:'Any attack that wounds deals 1 extra wound.'},
  charge:{n:'Charge',d:'+1 attack die if the figure moved this turn.'},
  camo:{n:'Camouflage',d:'Attacks from more than 1 hex away roll 1 fewer attack die against it.'},
  rally:{n:'Rally',d:'Adjacent allies roll +1 attack die.'},
  ward:{n:'Ward',d:'Adjacent allies roll +1 defense die.'},
  drain:{n:'Drain',d:'Heals 1 wound whenever its attack wounds.'},
  dread:{n:'Dread',d:'Adjacent enemies attacking it roll 1 fewer attack die.'},
  pathfinder:{n:'Pathfinder',d:'Ignores the extra move cost of sand, snow and swamp.'},
  burrow:{n:'Burrow',d:'Can move through tree hexes (but not stop in them).'}
};
Object.assign(ABIL,{arc:{n:'Arcing Fire',d:'Lobs shells over walls, trees and hills: needs no line of sight. Can’t attack an adjacent enemy.'},naughty:{n:'Naughty List',d:'Rolls 1 extra attack die against an enemy that is already wounded.'},gunblade:{n:'Gun and Blade',d:'Shoots with a pistol at range, and rolls 1 extra attack die when it attacks an adjacent enemy with its blade.'},packhunt:{n:'Pack Hunt',d:'Rolls 1 extra attack die for each other Hellfang next to the target, up to 2 extra.'},brood:{n:'Brood Fury',d:'Rolls 1 extra attack die while another of your Chitterwing Drones is next to it.'},hatch:{n:'Hatchery',d:'Comes with a Hive Spire you deploy like a figure. At the end of each of your turns, if the spire stands, one destroyed drone hatches on a free hex next to it.'},nest:{n:'Hive Nest',d:'Never moves or attacks. Destroy it to stop new drones hatching.'},rise:{n:'Rise Again',d:'Comes with a Bone Crypt you deploy like a figure. At the end of each of your turns, if the crypt stands, one destroyed zombie rises on a free hex next to it.'},stronghold:{n:'Stronghold',d:'Never moves or attacks. Destroy it to stop the dead from rising.'}});
const CARDS=[
 {id:'halvane',n:'Ser Halvane',t:'Gilded Knight',k:'Hero',p:110,f:1,hp:5,mv:5,rg:1,at:3,df:4,ab:['riposte'],g:'🛡️',c:'#7a6a2a'},
 {id:'vexa',n:'Vexa Thornwhisper',t:'Briar Witch',k:'Hero',p:90,f:1,hp:4,mv:5,rg:5,at:2,df:2,ab:['pierce'],g:'🌿',c:'#2f6b3a'},
 {id:'drogmar',n:'Drogmar',t:'The Cinderhorn',k:'Hero',p:180,f:1,hp:7,mv:4,rg:1,at:5,df:3,ab:['lava','rage','sweep'],g:'🔥',c:'#8a2f17'},
 {id:'kestra',n:'Kestra',t:'Skyhunter',k:'Hero',p:100,f:1,hp:4,mv:7,rg:4,at:3,df:2,ab:['fly','eagle'],g:'🦅',c:'#5a4a33'},
 {id:'pikes',n:'Iron Pikemen',t:'Garrison Squad',k:'Squad',p:60,f:4,hp:1,mv:4,rg:1,at:2,df:3,ab:['bulwark'],g:'🔱',c:'#4a5560'},
 {id:'lurkers',n:'Marsh Lurkers',t:'Bog Squad',k:'Squad',p:55,f:3,hp:1,mv:5,rg:1,at:3,df:2,ab:['swim'],g:'🐸',c:'#3c5a2c'},
 {id:'archers',n:'Glass Archers',t:'Spire Squad',k:'Squad',p:70,f:3,hp:1,mv:4,rg:7,at:2,df:1,ab:['eagle'],g:'🏹',c:'#3e6b7a'},
 {id:'ansel',n:'Brother Ansel',t:'Wayfaring Monk',k:'Hero',p:70,f:1,hp:4,mv:5,rg:1,at:2,df:3,ab:['mend','steady'],g:'☯️',c:'#8a7448'},
 {id:'nyx',n:'Nyx',t:'The Hollow Shade',k:'Hero',p:120,f:1,hp:4,mv:6,rg:1,at:3,df:3,ab:['phase','blink'],g:'👤',c:'#3a2f4f'},
 {id:'ragnhild',n:'Ragnhild',t:'Twin-Axe Raider',k:'Hero',p:100,f:1,hp:5,mv:5,rg:1,at:3,df:2,ab:['twin','rage'],g:'🪓',c:'#6b3b2a'},
 {id:'sentinel',n:'Clockwork Sentinel',t:'Brass Guardian',k:'Hero',p:130,f:1,hp:6,mv:4,rg:3,at:3,df:5,ab:['steady'],g:'⚙️',c:'#6e5a2a'},
 {id:'imps',n:'Emberkin Imps',t:'Cinder Swarm',k:'Squad',p:50,f:4,hp:1,mv:6,rg:2,at:1,df:1,ab:['fly','lava'],g:'😈',c:'#7a2a2a'},
 {id:'oru',n:'Tidecaller Oru',t:'Reef Shaman',k:'Hero',p:110,f:1,hp:5,mv:5,rg:4,at:3,df:3,ab:['swim','pierce'],g:'🌊',c:'#1f5a7a'},
 {id:'drake',n:'Stormwing Drake',t:'Sky Terror',k:'Hero',p:210,f:1,hp:7,mv:7,rg:3,at:4,df:3,ab:['fly','sweep'],g:'🐉',c:'#2a5a4a'},
 {id:'scouts',n:'Dunerunner Scouts',t:'Desert Squad',k:'Squad',p:45,f:3,hp:1,mv:7,rg:3,at:1,df:2,ab:['steady'],g:'🏜️',c:'#8a6a3a'},
 {id:'mossback',n:'Mossback Ancient',t:'Walking Grove',k:'Hero',p:160,f:1,hp:8,mv:3,rg:1,at:4,df:4,ab:['riposte','rage'],g:'🌳',c:'#36502a'},
 {id:'liora',n:'Liora Vance',t:'Rifle Ranger',k:'Hero',p:120,f:1,hp:4,mv:5,rg:8,at:3,df:2,ab:['eagle','pierce'],g:'🎯',c:'#4a4a5a'},
 {id:'thralls',n:'Bonewright Thralls',t:'Crypt Squad',k:'Squad',p:40,f:4,hp:1,mv:4,rg:1,at:2,df:2,ab:[],g:'💀',c:'#4f4a44'},
 {id:'seraphine',n:'Seraphine',t:'Dawnblade',k:'Hero',p:150,f:1,hp:5,mv:6,rg:1,at:3,df:3,ab:['fly','twin'],g:'✨',c:'#7a6a3a'},
 {id:'duelist',n:'Corvin Gale',t:'Gutter Duelist',k:'Hero',p:80,f:1,hp:4,mv:6,rg:1,at:3,df:2,ab:['blink','riposte'],g:'🗡️',c:'#4a2a3a'},
 {id:'brakka',n:'Brakka Stonejaw',t:'Mountain Ogre',k:'Hero',p:140,f:1,hp:6,mv:4,rg:1,at:4,df:3,ab:['charge','steady'],g:'👹',c:'#5a4a3a'},
 {id:'maelis',n:'Sister Maelis',t:'Lantern Priestess',k:'Hero',p:90,f:1,hp:4,mv:5,rg:3,at:2,df:3,ab:['mend'],g:'🏮',c:'#7a5a2a'},
 {id:'stalkers',n:'Venomfang Stalkers',t:'Jungle Squad',k:'Squad',p:75,f:3,hp:1,mv:6,rg:1,at:2,df:2,ab:['venom','leap'],g:'🐍',c:'#3a5a2a'},
 {id:'orrin',n:'Orrin Dax',t:'Sky Corsair',k:'Hero',p:130,f:1,hp:5,mv:6,rg:4,at:3,df:3,ab:['leap','eagle'],g:'🧭',c:'#3a3a4a'},
 {id:'yselde',n:'Yselde',t:'Frostwarden',k:'Hero',p:140,f:1,hp:5,mv:5,rg:5,at:3,df:3,ab:['pierce','steady'],g:'❄️',c:'#2a5a7a'},
 {id:'hounds',n:'Cindermaw Hounds',t:'Ash Pack',k:'Squad',p:65,f:3,hp:1,mv:7,rg:1,at:3,df:1,ab:['charge','lava'],g:'🐺',c:'#6a2a1a'},
 {id:'abbot',n:'The Pale Abbot',t:'Keeper of Bones',k:'Hero',p:120,f:1,hp:5,mv:4,rg:4,at:3,df:3,ab:['regen','mend'],g:'🕯️',c:'#4a4a4a'},
 {id:'tinkers',n:'Gearwright Tinkerers',t:'Workshop Squad',k:'Squad',p:60,f:3,hp:1,mv:4,rg:4,at:2,df:2,ab:['eagle'],g:'🔧',c:'#5a4a2a'},
 {id:'thessaly',n:'Thessaly Reedwind',t:'Marsh Druid',k:'Hero',p:100,f:1,hp:4,mv:5,rg:4,at:2,df:3,ab:['swim','regen'],g:'🍃',c:'#2a5a3a'},
 {id:'troll',n:'Grimhollow Troll',t:'Bridge Brute',k:'Hero',p:170,f:1,hp:7,mv:5,rg:1,at:4,df:2,ab:['regen','rage'],g:'🧌',c:'#3a4a2a'},
 {id:'kael',n:'Kael Sunspear',t:'Desert Lancer',k:'Hero',p:110,f:1,hp:5,mv:7,rg:1,at:3,df:3,ab:['charge'],g:'🐎',c:'#8a5a2a'},
 {id:'hexers',n:'Mirebound Hexers',t:'Swamp Coven',k:'Squad',p:70,f:3,hp:1,mv:5,rg:3,at:2,df:1,ab:['venom','swim'],g:'🧪',c:'#3a2a4a'},
 {id:'valka',n:'Valka Ironveil',t:'Shieldmaiden',k:'Hero',p:120,f:1,hp:5,mv:5,rg:1,at:3,df:5,ab:['riposte','bulwark'],g:'⚜️',c:'#4a5a6a'},
 {id:'bats',n:'Wraithwing Bats',t:'Night Swarm',k:'Squad',p:55,f:4,hp:1,mv:8,rg:1,at:2,df:1,ab:['fly'],g:'🦇',c:'#2a2a3a'},
 {id:'thistle',n:'Old Thistle',t:'Goblin Bombardier',k:'Hero',p:85,f:1,hp:3,mv:4,rg:6,at:3,df:1,ab:['leap','pierce'],g:'💣',c:'#4a5a2a'},
 {id:'aurelion',n:'Aurelion',t:'The Gold Colossus',k:'Hero',p:230,f:1,hp:9,mv:3,rg:2,at:5,df:5,ab:['steady','sweep'],g:'🗿',c:'#7a6a2a'}
];
// id|name|title|H(ero)/S(quad)|points|figures|life|move|range|attack|defense|abilities|glyph|color
`frostjarl|Hrolf Frostjarl|Winter King|H|180|1|7|5|1|4|4|pathfinder,rage|👑|#5a7a9a
snowstalkers|Rime Stalkers|Snow Pack|S|60|3|1|6|1|2|2|pathfinder,camo|🐾|#7a90a0
icecaller|Sigrun Icecaller|Glacier Witch|H|120|1|4|5|5|3|2|pierce,ward|🧊|#4a8ab0
yeti|Old Whitepelt|Mountain Yeti|H|150|1|7|5|1|4|3|leap,pathfinder|🦍|#8a98a8
longbows|Glacier Longbows|Ranger Squad|S|75|3|1|5|6|2|1|pathfinder,eagle|🌨️|#5a7a90
bogcrone|Mother Mirelle|Bog Crone|H|110|1|5|4|4|3|2|venom,regen|🧙|#4a5a2a
croaklings|Croakling Spears|Swamp Squad|S|50|4|1|5|1|2|2|swim,pathfinder|🐊|#3a6a3a
gorgut|Gorgut|Leech Lord|H|130|1|6|4|1|3|3|drain,swim|🩸|#5a2a2a
weeping|Weeping Warden|Swamp Treant|H|140|1|8|3|2|3|4|regen,dread|🌲|#3a4a3a
sandmaw|Sandmaw|Dune Wyrm|H|190|1|7|6|1|5|3|burrow,pathfinder|🐛|#9a7040
ankhet|Ankhet|Sun Priestess|H|100|1|4|5|4|2|3|mend,ward|☀️|#a08030
scarabs|Scarab Swarm|Desert Swarm|S|45|4|1|5|1|2|2|burrow|🪲|#6a5a2a
mirage|Mirage Riders|Nomad Squad|S|80|3|1|7|3|2|2|charge,camo|🐪|#9a7040
zephra|Zephra|Storm Djinn|H|170|1|5|7|4|3|3|fly,blink|🌪️|#4a6a9a
morvane|Morvane|The Ashen Lich|H|190|1|5|4|6|4|3|drain,dread|☠️|#3a3a4a
ghouls|Gravepit Ghouls|Ghoul Pack|S|55|4|1|5|1|2|1|venom,rage|🧟|#4a5a4a
isolde|Wailing Isolde|Banshee|H|120|1|4|6|3|3|2|fly,dread|👻|#5a5a7a
sergrave|Ser Grave|Revenant Knight|H|140|1|6|4|1|4|4|regen,steady|⚰️|#3a3a3a
ossuary|Ossuary Archers|Bone Squad|S|55|3|1|4|5|2|1|steady|🦴|#6a6050
golem|Iron Golem Mk II|Siege Engine|H|200|1|9|3|4|4|5|steady|🤖|#5a5a6a
wasps|Brass Wasps|Clockwork Swarm|S|65|4|1|7|2|1|2|fly|🐝|#8a7a3a
coggs|Mira Coggs|Field Artificer|H|90|1|4|5|3|2|3|mend,rally|🛠️|#6a5a3a
powder|Powder Guard|Musket Squad|S|85|3|1|4|6|3|1|pierce|💥|#5a4a4a
caelestine|Caelestine|Archon of Light|H|220|1|6|7|1|4|4|fly,ward,rally|😇|#a08840
orionne|Orionne|Star Seer|H|120|1|4|5|6|3|2|eagle,pierce|🌟|#3a3a7a
moonguard|Moonlit Guard|Temple Squad|S|80|3|1|5|1|2|4|bulwark,ward|🌙|#4a4a6a
pyrrhia|Pyrrhia|Ember Phoenix|H|180|1|5|8|2|3|3|fly,lava,regen|🪶|#a04a2a
talon|Talonfeather|Royal Griffon|H|150|1|6|7|1|4|3|fly,charge|🦁|#8a6a3a
greymane|Greymane Wolves|Hunting Pack|S|60|4|1|7|1|2|1|charge,pathfinder|🐕|#5a5a5a
ursa|Ursa Brightclaw|Cave Bear|H|120|1|7|5|1|4|2|rage,charge|🐻|#6a4a2a
silkweave|Silkweaver Brood|Spider Squad|S|65|4|1|5|1|2|1|venom,leap|🕷️|#3a3a3a
ironhide|Ironhide|War Rhino|H|160|1|8|5|1|4|4|charge,steady|🦏|#5a5a4a
cliffhawk|Cliffhawk Riders|Aerie Squad|S|90|3|1|7|2|2|2|fly,eagle|🦉|#6a5a4a
molly|Mad Molly Brine|Pirate Queen|H|130|1|5|6|3|3|3|rally,swim|🦜|#7a3a3a
bilgewater|Bilgewater Crew|Pirate Squad|S|55|4|1|5|1|2|2|swim,charge|⚓|#3a3a5a
deepmaw|Deepmaw|Kraken Spawn|H|170|1|7|4|2|4|3|swim,sweep|🐙|#5a3a6a
fitch|Gunner Fitch|Deck Cannoneer|H|95|1|4|4|7|3|1|pierce|🧨|#5a3a2a
kaito|Ren Kaito|Wandering Blademaster|H|140|1|5|6|1|4|3|twin,blink|⚔️|#6a2a2a
stonepath|Stonepath Monks|Mountain Order|S|70|3|1|6|1|2|3|leap,steady|🥋|#7a5a3a
ashi|Ashi Seven-Tails|Fox Spirit|H|130|1|4|7|3|3|2|camo,blink|🦊|#a05a2a
ryuun|Ryuun|Storm Serpent|H|240|1|8|7|3|5|3|fly,sweep|🐲|#2a6a5a
thistledown|Thistledown Sprites|Fae Swarm|S|55|4|1|6|2|1|1|fly,camo|🧚|#5a3a6a
titanelle|Queen Titanelle|Fae Monarch|H|160|1|5|6|4|3|3|fly,ward,mend|🦋|#6a3a7a
redcaps|Redcap Raiders|Goblin Squad|S|50|4|1|5|1|2|1|rage,leap|🍄|#7a2a2a
barkwarden|Barkwarden Sentries|Treefolk Squad|S|80|3|1|4|1|3|3|regen,bulwark|🪵|#4a3a2a
magmaborn|Magmaborn Brute|Fire Elemental|H|150|1|6|4|1|4|3|lava,sweep|🌋|#8a3a1a
vesna|Vesna Stormcaller|Sky Sorceress|H|130|1|4|5|6|3|2|eagle,camo|⚡|#3a4a7a
stoneguard|Earthen Stoneguard|Golem Squad|S|90|3|1|3|1|3|5|bulwark,steady|🪨|#5a5a4a
nereids|Wavecrest Nereids|Tide Squad|S|60|3|1|6|3|2|2|swim,mend|🐚|#3a6a8a
ironbolt|Ironbolt Crossbows|Arbalest Squad|S|80|3|1|4|6|2|2|pierce|🪃|#5a5a4a
aldric|Dame Aldric|Oathsworn Paladin|H|150|1|6|5|1|4|4|ward,mend|🕊️|#8a7a40
lionsguard|Lionsguard Cavalry|Knight Squad|S|100|3|1|7|1|3|3|charge|🐴|#7a6a4a
iris|Velvet Iris|Spymaster|H|90|1|4|6|3|3|2|camo,blink|🎭|#5a2a4a
brennan|Marshal Brennan|Field General|H|120|1|5|5|1|3|4|rally,ward|🎖️|#5a5a3a
ashfang|Ashfang Berserkers|Raider Squad|S|70|3|1|5|1|3|1|rage,charge|🐗|#6a3a2a
mimic|The Grinning Chest|Dungeon Mimic|H|90|1|6|3|1|4|3|camo,venom|🧰|#7a5a2a
brontes|Brontes One-Eye|Hill Cyclops|H|170|1|8|4|5|4|2|steady,eagle|👁️|#7a6a4a
null|Null|The Voidwalker|H|180|1|5|6|1|4|3|phase,drain|🌀|#2a2a4a
quillon|Doctor Quillon|Plague Alchemist|H|100|1|4|5|4|2|2|venom,pierce|⚗️|#4a6a3a
gravlok|Gravlok|Molten Juggernaut|H|210|1|9|4|1|5|4|lava,dread|🦖|#8a4a1a
brassmarshal|Marshal Tock|Brass Commander|H|140|1|5|5|3|3|4|rally,steady|🎩|#7a6a3a|gunner
cogsoldiers|Cogwork Infantry|Clockwork Squad|S|85|4|1|4|1|2|3|steady|⚙️|#6a6a5a|construct
lune|Skiff Captain Lune|Aether Pilot|H|95|1|4|7|5|3|2|fly,eagle|🎈|#5a6a8a|flyer
boilerheart|Boilerheart|Steam Titan|H|225|1|8|3|1|5|4|sweep,steady|🚂|#6a4a3a|construct
arcadepts|Arc Adepts|Tesla Squad|S|85|3|1|5|4|2|1|pierce|🔌|#3a5a8a|caster
gyroscouts|Gyro Scouts|Rotor Squad|S|70|3|1|8|3|2|1|fly|🚁|#7a7a4a|flyer
sentinelprime|Sentinel Prime|Tower Automaton|H|160|1|7|3|6|3|5|eagle,steady|🕰️|#5a5040|construct
sprocket|Penny Sprocket|Gadgeteer|H|70|1|4|6|4|2|3|mend,camo|🔩|#7a5a3a|gunner
rivetgang|Rivet Gang|Foundry Squad|S|75|4|1|5|1|2|2|charge|🔨|#5a4a3a|warrior
ticktock|Ticktock Spider|Siege Walker|H|200|1|6|5|3|4|4|leap,pierce|🕸️|#4a4a4a|beast
mareth|King Mareth|Tide Monarch|H|185|1|6|5|3|4|4|swim,rally|🐋|#2a5a7a|knight
eelriders|Eel Riders|Reef Cavalry|S|105|3|1|7|1|3|2|swim,charge|🐟|#2a6a6a|rider
sirens|Siren Choir|Song Squad|S|70|3|1|5|3|2|2|swim,dread|🎶|#4a5a8a|caster
oldbrine|Old Brine|Leviathan|H|175|1|9|4|1|5|3|swim,sweep|🐳|#2a4a6a|serpent
shellguard|Shellguard|Crab Squad|S|95|3|1|4|1|2|5|bulwark|🦀|#8a3a2a|beast
pearloracle|Pearl Oracle|Abyssal Seer|H|90|1|4|5|5|3|2|ward,swim|🦪|#5a6a7a|caster
harpooners|Harpoon Corps|Whaler Squad|S|95|3|1|5|4|2|2|pierce|🎣|#4a5a5a|archer
jellies|Drifting Jellies|Sting Swarm|S|95|4|1|4|1|2|1|venom,swim|🎐|#7a5a9a|swarm
morgana|Morgana Deep|Sea Witch|H|110|1|5|5|4|3|3|drain,swim|🧜|#3a4a6a|caster
reefjaw|Reefjaw Raiders|Shark Squad|S|100|3|1|6|1|3|2|swim,rage|🦈|#4a5a6a|warrior
ashgrave|Lord Ashgrave|Cinder Tyrant|H|205|1|7|5|1|5|4|lava,rage|♨️|#8a2a1a|brute
salamanders|Salamander Brood|Fire Lizards|S|80|4|1|5|1|2|2|lava,charge|🦎|#a04a1a|beast
ignatia|Ignatia|Pyromancer|H|110|1|4|5|5|4|2|pierce,lava|🎇|#a03a1a|caster
emberguard|Emberguard|Ash Knights|S|155|3|1|4|1|3|4|lava,bulwark|🛡️|#7a3a2a|knight
obsidian|Obsidian Colossus|Volcanic Golem|H|205|1|8|3|1|5|5|lava,steady|⛰️|#3a2a2a|construct
smoulder|Smoulder|Ash Wyvern|H|140|1|6|7|2|4|3|fly,lava|🐉|#8a3a1a|dragon
ashwraiths|Ash Wraiths|Smoke Squad|S|70|3|1|6|1|2|2|camo,phase|🌫️|#5a5a5a|ghost
magmahounds|Magma Hounds|Lava Pack|S|115|3|1|6|1|3|2|lava,venom|🔥|#9a3a1a|beast
sootgoblins|Soot Goblins|Bomb Squad|S|75|4|1|5|3|2|1|rage|🧨|#4a3a2a|warrior
solarion|Solarion|Sun Phoenix|H|160|1|6|8|2|4|3|fly,regen,lava|🌞|#c07a2a|flyer
briarra|Queen Briarra|Thorn Monarch|H|155|1|5|5|4|3|4|ward,regen|🌹|#6a2a3a|caster
glimmer|Glimmer Pixies|Sprite Swarm|S|80|4|1|7|2|1|1|fly,blink|✨|#9a7aca|swarm
antlerheart|Sir Antlerheart|Stag Rider|H|130|1|6|7|1|4|3|charge,pathfinder|🦌|#6a4a2a|rider
oakheart|Oakheart Dryads|Grove Squad|S|75|3|1|5|3|2|2|regen,camo|🍂|#4a6a2a|caster
mossbeard|Mossbeard|Wild Man|H|130|1|7|5|1|4|3|rage,pathfinder|🌿|#4a5a2a|brute
hootclaw|Hootclaw|Owlbear|H|130|1|7|5|1|4|3|charge,rage|🦉|#6a5a3a|beast
thornrangers|Thornwood Rangers|Ranger Squad|S|75|3|1|6|5|2|2|camo,pathfinder|🍃|#3a5a2a|archer
elm|Grandfather Elm|Ancient Tree|H|225|1|10|2|2|4|5|regen,steady|🌳|#3a4a2a|treant
sporelings|Sporelings|Fungus Squad|S|110|4|1|4|2|2|2|venom|🍄|#7a4a5a|warrior
lumenhoof|Lumenhoof|Moon Unicorn|H|105|1|5|8|1|3|3|mend,charge|🦄|#bab0d0|beast
ossric|King Ossric|Bone Monarch|H|190|1|7|4|3|4|4|rally,dread|💀|#5a5a4a|knight
rattlebone|Rattlebone Legion|Skeleton Squad|S|75|4|1|4|1|2|2|steady|☠️|#7a7060|warrior
sanguine|Countess Sanguine|Vampire Lady|H|130|1|5|6|1|4|3|drain,fly|🦇|#6a1a2a|flyer
barrow|Barrow Wights|Grave Squad|S|105|3|1|5|1|3|2|drain,dread|👤|#4a4a5a|ghost
vorn|Dracolich Vorn|Bone Dragon|H|185|1|8|6|3|5|3|fly,dread|🐉|#6a6a5a|dragon
malachar|Malachar|Grave Caller|H|90|1|4|5|5|3|2|drain,rally|📿|#3a2a4a|caster
horde|Shambling Horde|Zombie Squad|S|75|4|1|3|1|2|1|regen|🧟|#4a5a3a|warrior
morrow|Ser Morrow|Death Knight|H|170|1|6|5|1|4|5|dread,riposte|⚔️|#2a2a3a|knight
boneriders|Bone Riders|Skeletal Cavalry|S|105|3|1|7|1|3|2|charge,steady|🐎|#6a6050|rider
grayreaper|The Gray Reaper|Soul Harvester|H|115|1|5|6|1|5|2|phase,drain|⚰️|#3a3a3a|ghost
thunderwing|Thunderwing|Storm Roc|H|145|1|7|8|1|4|3|fly,charge|🦅|#4a5a7a|wbeast
shrikes|Shrike Harpies|Harpy Flock|S|90|3|1|7|1|2|1|fly,venom|🪶|#6a4a5a|flyer
cloudlancers|Cloud Lancers|Sky Knights|S|125|3|1|7|1|3|3|fly,charge|☁️|#7a8aa0|flyer
aeris|Aeris Galewright|Wind Mage|H|90|1|4|6|5|3|2|fly,camo|🌬️|#6a8aa0|caster
peakwardens|Peak Wardens|Eagle Squad|S|70|3|1|8|1|2|2|fly|🦅|#6a5a3a|wbeast
tarvos|Tarvos|Thunder Giant|H|180|1|8|4|4|5|3|steady,pierce|⛈️|#4a4a6a|brute
skybombers|Sky Bombers|Balloon Squad|S|70|3|1|6|4|2|1|fly,eagle|🎈|#8a5a3a|gunner
brynja|Brynja|Storm Valkyrie|H|170|1|5|7|1|4|4|fly,ward|🛡️|#a0a0b0|flyer
nimbara|Nimbara|Cloud Giantess|H|215|1|8|5|2|4|4|leap,sweep|🌥️|#9aa0b0|brute
sparrowkin|Sparrowkin Archers|Bird Squad|S|75|4|1|6|5|1|1|fly,eagle|🐦|#7a6a4a|flyer
durrik|Thane Durrik|Forge Lord|H|165|1|6|4|1|4|5|rally,steady|⚒️|#7a4a2a|knight
hammerguard|Hammerguard|Shield Squad|S|155|3|1|4|1|3|4|bulwark,steady|🔨|#6a5a4a|knight
runa|Runa Stonesong|Rune Priest|H|90|1|5|4|4|2|4|ward,mend|💎|#5a6a8a|caster
delvers|Tunnel Delvers|Miner Squad|S|75|3|1|4|1|2|3|burrow,pathfinder|⛏️|#6a5a3a|warrior
thunderbarrel|Thunderbarrel Crew|Cannon Squad|S|125|3|1|3|7|3|2|pierce|💣|#4a4a4a|gunner
brask|Brask Ironhand|Golemsmith|H|140|1|5|4|3|3|4|mend,rally|🛠️|#6a4a3a|warrior
ulfgar|Ulfgar Deepbeard|Mountain King|H|200|1|7|4|1|5|4|leap,rage|👑|#8a6a3a|warrior
gyrowardens|Gyro Wardens|Flying Squad|S|75|3|1|7|3|2|2|fly|🛩️|#7a6a4a|flyer
grudge|Grudge Slayers|Berserk Squad|S|105|3|1|5|1|3|1|rage,twin|🪓|#8a3a2a|warrior
granitejaw|Granitejaw|Stone Wyrm|H|185|1|8|4|1|4|5|burrow,steady|🐲|#6a6a5a|serpent
seraya|Queen Seraya|Glass Empress|H|135|1|5|5|5|4|3|eagle,ward|💠|#4a8aa0|caster
dunewitches|Dune Witches|Sand Coven|S|100|3|1|5|3|2|2|camo,venom|🏺|#a07a4a|caster
shimmer|Sir Shimmer|Mirage Knight|H|165|1|5|6|1|4|3|blink,camo|🪞|#8a8aa0|knight
riddlemaw|Riddlemaw|Desert Sphinx|H|205|1|7|6|2|4|4|fly,dread|🐈|#b08a4a|wbeast
glassback|Glassback Scorpions|Scorpion Squad|S|135|3|1|5|1|3|3|venom,pathfinder|🦂|#6a4a2a|beast
varo|Captain Varo|Dune Raider|H|110|1|5|7|3|3|3|charge,pathfinder|🏜️|#9a6a3a|rider
neferkhat|Neferkhat|Mummy Lord|H|185|1|7|3|1|4|4|regen,dread|🩹|#a09a7a|warrior
sunspears|Sunspear Archers|Desert Bow Squad|S|75|3|1|5|6|2|2|pathfinder|🏹|#b07a3a|archer
kazr|Ifrit Kazr|Fire Djinn|H|145|1|6|6|3|4|3|fly,lava|🧞|#a03a2a|ghost
larvae|Burrower Larvae|Worm Squad|S|75|3|1|5|1|2|3|burrow|🪱|#8a6a4a|serpent
veylin|Archmage Veylin|Starfall Archmage|H|125|1|5|5|7|4|2|pierce,eagle|🔮|#4a3a8a|caster
starknights|Starfall Knights|Order Squad|S|155|3|1|5|1|3|4|ward|⭐|#3a3a6a|knight
cassia|Cassia Comet|Comet Rider|H|135|1|5|8|2|4|3|fly,charge|☄️|#5a4a8a|flyer
ptolema|Ptolema|Astrologer|H|70|1|4|5|5|2|3|mend,ward|🔭|#4a4a7a|caster
voidwatch|Voidwatch|Rift Squad|S|115|3|1|5|1|3|3|phase|🌑|#2a2a4a|ghost
solenne|Solenne|Lightbringer|H|190|1|6|5|3|4|4|rally,mend|🕯️|#b0a060|knight
orrery|Orrery Guardian|Star Engine|H|190|1|7|4|3|4|5|steady,eagle|🪐|#4a4a6a|construct
novices|Starlight Novices|Acolyte Squad|S|80|4|1|5|3|1|2|mend|📖|#5a5a8a|caster
chronia|Chronia|Time Weaver|H|135|1|4|6|4|3|3|blink,camo|⌛|#6a5a8a|caster
eclipse|Eclipse Warden|Shadow Paladin|H|175|1|6|5|1|4|4|dread,drain|🌘|#3a2a4a|knight
hydra|Seven-Head Vex|Swamp Hydra|H|190|1|9|4|1|5|3|regen,sweep|🐍|#3a5a3a|serpent
trimaw|Trimaw|Chimera|H|180|1|7|6|2|5|3|fly,venom|🦁|#8a5a3a|wbeast
gorehorn|Gorehorn|Labyrinth Minotaur|H|150|1|7|5|1|5|3|charge,rage|🐂|#6a3a2a|brute
stonegaze|Stonegaze|Basilisk|H|195|1|6|4|3|4|4|dread,venom|🦎|#4a5a3a|beast
gargoyles|Rooftop Gargoyles|Stone Squad|S|100|3|1|6|1|2|4|fly,steady|🗿|#6a6a6a|flyer
spinetail|Spinetail|Manticore|H|170|1|7|6|4|4|3|fly,pierce|🦂|#9a5a3a|wbeast
ettin|Grum & Grub|Two-Headed Ettin|H|170|1|9|4|1|4|3|twin,rage|👥|#7a6a4a|brute
wargs|Shadow Wargs|Warg Pack|S|75|4|1|7|1|2|1|charge,camo|🐺|#3a3a3a|beast
cockatrice|Cockatrice Brood|Petrifier Squad|S|90|3|1|5|1|2|2|venom,leap|🐓|#8a7a3a|swarm
primordial|Primordial Titan|World Breaker|H|300|1|12|3|2|6|5|sweep,steady|🌍|#5a4a3a|brute`.split('\n').forEach(line=>{
  const [id,n,t,k,p,f,hp,mv,rg,at,df,ab,g,c,b]=line.split('|');
  CARDS.push({id,n,t,k:k==='H'?'Hero':'Squad',p:+p,f:+f,hp:+hp,mv:+mv,rg:+rg,at:+at,df:+df,ab:ab?ab.split(','):[],g,c,b});
});
CARDS.push({id:'snowthug',n:'The Snow Thug',t:'Bruiser of the Long Winter',k:'Hero',p:150,f:1,hp:6,mv:5,rg:1,at:4,df:3,ab:['dread','pathfinder'],g:'❄️',c:'#4a4c52',b:'snowthug'});
CARDS.push({id:'arialking',n:'Arial King',t:'Lord of Two Cats',k:'Hero',p:145,f:1,hp:6,mv:5,rg:1,at:3,df:3,ab:['sweep','leap'],g:'🐈',c:'#22304d',b:'arialking'});
CARDS.push({id:'unknown',n:'The Unknown',t:'Wanderer in the Mist',k:'Hero',p:140,f:1,hp:6,mv:5,rg:1,at:3,df:4,ab:['camo','phase'],g:'❓',c:'#1b2338',b:'unknown'});
CARDS.push({id:'kidfury',n:'Kid Fury',t:'The Gridiron Charger',k:'Hero',p:135,f:1,hp:6,mv:6,rg:1,at:3,df:3,ab:['charge','rage'],g:'⛳',c:'#1f2c4c',b:'kidfury'});
CARDS.push({id:'gingerking',n:'The Ginger King',t:'Monarch & Hound',k:'Hero',p:150,f:1,hp:6,mv:5,rg:1,at:3,df:4,ab:['twin','ward'],g:'👑',c:'#7a1c2a',b:'gingerking'});
CARDS.push({id:'squiggly',n:'Squiggly',t:'The Card Slinger',k:'Hero',p:125,f:1,hp:6,mv:5,rg:4,at:3,df:3,ab:['rally','blink'],g:'🃏',c:'#6a2fa6',b:'squiggly'});
CARDS.push({id:'bastion',n:'Bastion Engine Mk III',t:'Shardforge Siege Engine',k:'Hero',p:210,f:1,hp:8,mv:3,rg:7,at:3,df:5,ab:['arc','steady'],g:'💣',c:'#3f7f6e',b:'eng_bastion'});
CARDS.push({id:'vanguard',n:'Vanguard Engine Mk II',t:'Shardforge Assault Frame',k:'Hero',p:195,f:1,hp:7,mv:5,rg:1,at:5,df:4,ab:['charge','sweep'],g:'🔨',c:'#3f7f6e',b:'eng_vanguard'});
CARDS.push({id:'skitter',n:'Skitter Engine Mk I',t:'Shardforge Scout',k:'Hero',p:120,f:1,hp:4,mv:8,rg:4,at:3,df:2,ab:['leap','camo'],g:'🕷️',c:'#3f7f6e',b:'eng_skitter'});
CARDS.push({id:'zombies',n:'Rotwalker Horde',t:'Zombie Squad',k:'Squad',p:80,f:4,hp:1,mv:4,rg:1,at:2,df:1,ab:['rise','venom'],g:'🧟',c:'#5d7a4a',b:'zombie',base:'zcrypt'});
CARDS.push({id:'andysparta',n:'Andy of Sparta',t:'The Flag Bearer',k:'Hero',p:140,f:1,hp:5,mv:5,rg:1,at:3,df:4,ab:['rally','bulwark'],g:'🚩',c:'#1f3a7a',b:'andysparta'});
CARDS.push({id:'theboss',n:'The Boss',t:'Leader of the Crew',k:'Hero',p:155,f:1,hp:6,mv:5,rg:1,at:4,df:4,ab:['rally','ward'],g:'☕',c:'#4f5a34',b:'theboss'});
CARDS.push({id:'krampus',n:'Krampus',t:'The Winter Hunter',k:'Hero',p:215,f:1,hp:7,mv:5,rg:1,at:5,df:4,ab:['dread','naughty'],g:'🔔',c:'#3a2418',b:'krampus'});
CARDS.push({id:'tinselthief',n:'The Tinsel Thief',t:'Present Snatcher',k:'Hero',p:125,f:1,hp:4,mv:7,rg:1,at:3,df:3,ab:['phase','drain'],g:'🎁',c:'#b8202a',b:'tinselthief'});
CARDS.push({id:'nightcoat',n:'Nightcoat Agents',t:'Blade-and-Pistol Squad',k:'Squad',p:105,f:3,hp:1,mv:5,rg:5,at:3,df:3,ab:['gunblade','phase'],g:'🗡️',c:'#1f2a4a',b:'agent'});
CARDS.push({id:'hellfang',n:'Hellfang Pack',t:'Hell Hound Squad',k:'Squad',p:110,f:4,hp:1,mv:7,rg:1,at:3,df:2,ab:['lava','packhunt'],g:'😈',c:'#2a1a1a',b:'hellhound'});
CARDS.push({id:'drones',n:'Chitterwing Drones',t:'Hive Squad',k:'Squad',p:95,f:4,hp:1,mv:6,rg:1,at:2,df:2,ab:['fly','brood','hatch'],g:'🐝',c:'#8a6424',b:'drone',base:'hivespire'});
const CARD=Object.fromEntries(CARDS.map(c=>[c.id,c]));
// the horde's crypt: deployed with the squad, never drafted on its own
CARD.zcrypt={id:'zcrypt',n:'Bone Crypt',t:'Zombie Base',k:'Base',p:0,f:1,hp:5,mv:0,rg:0,at:0,df:3,ab:['stronghold'],g:'⚰️',c:'#4a5a48',b:'crypt',raises:'zombies'};
// the drones' hive: deployed with the squad, never drafted on its own
CARD.hivespire={id:'hivespire',n:'Hive Spire',t:'Drone Base',k:'Base',p:0,f:1,hp:6,mv:0,rg:0,at:0,df:3,ab:['nest'],g:'🍯',c:'#8a6424',b:'hive',raises:'drones',raiseMsg:'A new drone hatches from the Hive Spire.'};
const isBase=u=>CARD[u.card].k==='Base';
function raiseDead(s,seat){
  for(const cr of s.units.filter(u=>u.o===seat&&u.hp>0&&u.k&&CARD[u.card].raises)){
    const kind=CARD[cr.card].raises;const dead=s.units.find(u=>u.o===seat&&u.card===kind&&u.hp<=0);if(!dead)continue;
    const [q,r]=P(cr.k);const spots=NB.map(([dq,dr])=>K(q+dq,r+dr)).filter(k=>s.map[k]&&inBoard(...P(k))&&!unitAt(s,k)&&!hasTree(s,k)&&!'wl'.includes(topT(s,k)));
    if(!spots.length){log(s,'The '+CARD[cr.card].n+' rumbles, but no ground beside it is free.');continue}
    dead.k=spots[Math.floor(Math.random()*spots.length)];dead.hp=CARD[kind].hp;log(s,CARD[cr.card].raiseMsg||'A zombie claws its way out of the '+CARD[cr.card].n+'.')}
}
const TERR={
  g:{n:'Grass',top:'#6e9a45',side:'#4a6a2e'},
  d:{n:'Earth',top:'#8a6a45',side:'#5e4630'},
  r:{n:'Rock',top:'#8f9196',side:'#5f6166'},
  s:{n:'Sand',top:'#d8c084',side:'#a08a55'},
  w:{n:'Water',top:'#3f86b8',side:'#2a5f86'},
  l:{n:'Lava',top:'#e0601f',side:'#9a3510'},
  n:{n:'Snow',top:'#e8eef2',side:'#a9b6c2'},
  i:{n:'Ice',top:'#a9dcef',side:'#6aa6c4'},
  m:{n:'Swamp',top:'#4f5b33',side:'#39402a'},
  p:{n:'Road',top:'#b39a76',side:'#7d6a50'},
  c:{n:'Castle',top:'#9c968a',side:'#6f6a60'},
  x:{n:'Power Shard',top:'#5d4a8a',side:'#3f3263'},
  t:{n:'Tree',top:'#2f5a2a',side:'#2f5a2a'}
};
const TERR_NOTE={g:'Plain ground.',d:'Plain ground.',r:'Plain ground.',s:'Costs 1 extra move to enter.',w:'Ends movement on entry.',l:'Ends movement and burns for 1 wound.',
  n:'Costs 1 extra move to enter.',i:'Slippery: a figure standing on ice rolls 1 fewer defense die.',m:'Bog: costs 2 extra moves to enter.',p:'Road: entering costs only half a move.',
  c:'Fortified: a figure standing on castle stone rolls +1 defense die.',x:'Power shard: a figure standing on it rolls +1 attack die.',t:'Blocks movement and sight.'};
const UNDER={w:'d',l:'r',g:'d',n:'r',i:'d',m:'d',p:'d',x:'r',c:'c',s:'s',d:'d',r:'r'};
function terrExtra(t,u){
  if(t==='p')return -0.5;
  if(u&&has(u,'pathfinder')&&(t==='s'||t==='n'||t==='m'))return 0;
  return t==='s'||t==='n'?1:t==='m'?2:0;
}
const SEATC=['#e0533d','#3d8fe0','#e0b13d','#4cb86a','#9a6ae0','#2ec4b6'];
const MAXP=6;
let R=9;const classic=s=>!!(s&&s.rules==='classic');
const maxRounds=s=>classic(s)?40:(s.n>=5?14:10)+Math.max(0,(s.R||9)-11);const MAXROUNDS=10, FACES=['sk','sk','sk','sh','sh','bl'];
const DIRS=[[1,0],[1,-1],[0,-1],[-1,0],[-1,1],[0,1]];

/* ================= HELPERS ================= */
const K=(q,r)=>q+','+r;
const P=k=>k.split(',').map(Number);
const dist=(a,b)=>(Math.abs(a[0]-b[0])+Math.abs(a[1]-b[1])+Math.abs(a[0]+a[1]-b[0]-b[1]))/2;
const nbrs=(q,r)=>DIRS.map(([dq,dr])=>[q+dq,r+dr]);
const inBoard=(q,r)=>Math.abs(q)<=R&&Math.abs(r)<=R&&Math.abs(q+r)<=R;
const rnd=n=>Math.floor(Math.random()*n);
const esc=s=>String(s??'').replace(/[&<>"']/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]));
function ground(s,k){const c=s.map[k];return c?c.replace(/t/g,'').length:0}
function topT(s,k){const c=s.map[k];if(!c)return null;const g=c.replace(/t/g,'');return g?g[g.length-1]:null}
function hasTree(s,k){const c=s.map[k];return (!!c&&c.includes('t'))||structAt(s,k)==='wall'} // walls block like trees
/* ---- structures placed on the battlefield ---- */
const STRUCT={
  wall:{n:'Stone wall',g:'🧱',note:'Blocks movement and line of sight, like a tree.'},
  ruins:{n:'Ruins',g:'🏛️',note:'Cover: a figure here gets +1 defense die.'},
  tower:{n:'Watchtower',g:'🗼',note:'A ranged figure here gets +1 range.'},
  bridge:{n:'Bridge',g:'🌉',note:'Only on water. Figures cross it freely instead of stopping in the water.'},
  shrine:{n:'Healing shrine',g:'⛲',note:'A figure here heals 1 wound at the end of its turn.'}};
function structAt(s,k){return s&&s.struct?s.struct[k]||null:null}
function structOk(s,k,t){const c=s.map[k];if(!c)return false;const tt=topT(s,k);return t==='bridge'?tt==='w':tt!=='w'&&tt!=='l'}
function normStruct(s){if(!s.struct)return;for(const k in s.struct){const t=s.struct[k];if(!STRUCT[t]||!structOk(s,k,t)){delete s.struct[k];continue}if(s.map[k].includes('t'))s.map[k]=s.map[k].replace(/t/g,'');if(t==='wall')delete s.zones[k]}}
function genStruct(kind,map){ // a few structures to start each layout
  const st={},keys=Object.keys(map).filter(k=>{const [q,r]=P(k);return inBoard(q,r)&&!map[k].includes('t')});const top=k=>map[k].replace(/t/g,'').slice(-1);
  const pick=(t,n,f)=>{const c=keys.filter(k=>!st[k]&&f(k)).sort(()=>Math.random()-.5);for(const k of c.slice(0,n))st[k]=t};
  const mid=k=>{const [q,r]=P(k);return dist([q,r],[0,0])<=Math.max(3,R-4)};
  if(kind==='castle'){pick('tower',2,k=>top(k)==='c');pick('wall',4,k=>top(k)==='c'&&!mid(k));pick('shrine',1,k=>top(k)==='c'&&mid(k))}
  else if(kind==='flat'){pick('ruins',3,mid);pick('wall',3,mid)}
  else{pick('ruins',2,k=>mid(k)&&top(k)!=='w'&&top(k)!=='l');pick('bridge',2,k=>top(k)==='w');pick('shrine',1,k=>mid(k)&&top(k)!=='w'&&top(k)!=='l');pick('tower',1,k=>mid(k)&&top(k)!=='w'&&top(k)!=='l')}
  return st;
}
function unitAt(s,k){return s.units.find(u=>u.hp>0&&u.k===k)}
function has(u,a){return CARD[u.card].ab.includes(a)}
function roll(n){const a=[];for(let i=0;i<Math.max(0,n);i++)a.push(FACES[rnd(6)]);return a}
function log(s,m){s.log.unshift(m);if(s.log.length>60)s.log.length=60}
function seatName(s,i){return (s.seats[i]&&s.seats[i].name)||('Player '+(i+1))}
function pts(s,seat){return (s.army[seat]||[]).reduce((a,c)=>a+CARD[c].p,0)}

/* ================= MAP GENERATION ================= */
function genMap(kind){
  const m={};const sd=Math.random()*100;const R2=Math.random;
  const col=(h,top,under)=>{let c='';for(let i=0;i<h-1;i++)c+=under||UNDER[top]||'d';return c+top};
  for(let q=-R;q<=R;q++)for(let r=-R;r<=R;r++){ if(!inBoard(q,r))continue;
    const x=q+r/2,y=r*0.866;
    const n=Math.sin(x*.36+sd)+Math.cos(y*.41+sd*1.3)+.6*Math.sin((x+y)*.27+sd*.7)+.4*Math.cos((x-y)*.5+sd*2.1);
    const road=Math.abs(y-Math.sin(x*.35+sd)*2.2)<.55||Math.abs(x+Math.cos(y*.3+sd)*2)<.5;
    let h,top,under=null,tree=false;
    const n2=Math.sin(x*.62+sd*3.1)+Math.cos(y*.58+sd*1.7)+.5*Math.sin((x-y)*.9+sd*.3);
    if(kind==='flat'){h=1;top=R2()<.07?'s':'g';if(R2()<.05)h=2;if(n2>1.55){top='i';h=1}else if(n2<-1.55){top='m';h=1}if(road)top='p';tree=top==='g'&&R2()<.04}
    else if(kind==='lava'){
      const rift=Math.abs(x+Math.sin(y*.45+sd)*1.6);
      if(rift<1.3){h=1;top='l';if(Math.abs(y)<1.2||Math.abs(y-5)<.7||Math.abs(y+5)<.7){h=2;top='r'}}
      else{h=Math.max(1,Math.min(6,Math.round(2+n*1.1)));top=h>=4?'r':(R2()<.35?'s':'d');if(h>=5&&R2()<.12)top='x'}
    }else if(kind==='islands'){
      const d1=Math.hypot(x-4.2,y-1),d2=Math.hypot(x+4.2,y+1),d=Math.min(d1,d2);
      if(d>5.2+Math.sin(sd+x)*.6&&!(Math.abs(y)<.9&&Math.abs(x)<3)){h=1;top='w'}
      else{h=Math.max(1,Math.min(6,Math.round(4.2-d*.55+n*.6)));top=h>=5?'r':(d>4.3?'s':'g');tree=top==='g'&&R2()<.08;if(Math.abs(y)<.9&&Math.abs(x)<3){h=1;top='p';tree=false}}
    }else if(kind==='frozen'){
      h=Math.max(1,Math.min(8,Math.round(2.6+n*1.6)));
      top=h<=1?'i':h>=5?(R2()<.3?'r':'n'):(R2()<.12?'i':'n');under=h>=4?'r':'d';
      if(road&&h<=4){top='p';h=Math.max(h,2)}
      tree=top==='n'&&h<=4&&R2()<.07;if(h>=6&&R2()<.1)top='x';
    }else if(kind==='swamp'){
      h=Math.max(1,Math.min(4,Math.round(1.6+n*.8)));
      top=h<=1?(R2()<.55?'w':'m'):(R2()<.45?'m':'g');tree=top!=='w'&&R2()<.12;
      if(road&&h>=1){top='p';tree=false}
    }else if(kind==='castle'){
      const d=Math.hypot(x,y);
      h=Math.max(1,Math.min(4,Math.round(1.6+n*.7)));top=R2()<.06?'s':'g';tree=R2()<.05;
      if(d>3.2&&d<4.3){h=4;top='c';tree=false;if(Math.abs(Math.atan2(y,x)-Math.PI/2)<.32||Math.abs(Math.atan2(y,x)+Math.PI/2)<.32){h=2;top='p'}}
      else if(d<=3.2){h=2;top=d<1.1?'x':'c';tree=false;if(d<1.1)h=3}
      else if(d>=4.3&&d<5.2){h=1;top='w';tree=false}
      if(road&&d>=5.2){top='p';tree=false}
      if((Math.abs(x)<0.6&&d>=4.3&&d<5.2)){h=2;top='p'}
    }else{
      h=Math.max(1,Math.min(7,Math.round(2.3+n*1.25)));top=h<=1?'w':h>=5?'r':(R2()<.07?'s':'g');
      if(top==='g'&&h<=2&&n2<-1.25)top='m';
      if(road&&(top==='g'||top==='m')&&h<=3)top='p';
      tree=top==='g'&&R2()<.055;if(h>=5&&R2()<.06)top='x';
    }
    m[K(q,r)]=col(h,top,under)+(tree?'t':'');
  }
  return m;
}
function autoZones(s,need){
  const n=s.n;s.zones={};
  for(let i=0;i<n;i++){
    const ang=Math.PI/2+i*2*Math.PI/n;const dx=Math.cos(ang),dy=Math.sin(ang);
    let best=null,bv=-1e9;
    for(const k in s.map){const [q,r]=P(k);const x=q+r/2,y=r*.866;const v=x*dx+y*dy;if(v>bv){bv=v;best=[q,r]}}
    growZone(s,i,best,need||14);
  }
}
function okZone(s,k){return ground(s,k)>0&&!hasTree(s,k)&&topT(s,k)!=='l'&&s.zones[k]===undefined}
function zoneAnchor(s,seat){const ks=Object.keys(s.zones).filter(k=>s.zones[k]===seat);if(!ks.length)return null;let x=0,y=0;ks.forEach(k=>{const [q,r]=P(k);x+=q;y+=r});return [Math.round(x/ks.length),Math.round(y/ks.length)]}
function growZone(s,seat,anchor,need){
  if(!anchor)return;
  const have=Object.keys(s.zones).filter(k=>s.zones[k]===seat).length;
  let want=need-have;if(want<=0)return;
  const c=Object.keys(s.map).filter(k=>okZone(s,k)).map(k=>{const p=P(k);return [k,dist(p,anchor)+(topT(s,k)==='w'?2.5:0)]}).sort((a,b)=>a[1]-b[1]);
  for(const [k] of c){if(want<=0)break;s.zones[k]=seat;want--}
}

/* ================= PRE-BUILT MAPS ================= */
// Hand-designed battlefields: always the same layout, scaled to the chosen board size.
const PREBUILT=[
  ['crossing','The Crossing','A river splits the field. Fight for the two bridges or wade the marshy banks.'],
  ['kingshill','King’s Hill','A terraced hill crowned by a watchtower. Whoever holds the summit sees everything.'],
  ['caldera','Ember Caldera','A rock island ringed by lava, reached by three narrow causeways.'],
  ['frostfang','Frostfang Pass','Snowbound peaks on either side of a frozen lake in a narrow pass.'],
  ['bog','Bog of Bones','Murky swamp, sunken ruins and a few dry islands to stand on.'],
  ['keep','The Old Keep','A walled castle behind a moat, with drawbridges at two gates.'],
  ['village','Ruined Village','Crossroads, broken houses and walls to fight between.'],
  ['isles','Shattered Isles','Seven islands joined by sandbars across open water.'],
  ['frostmas','Frostmas Village','Christmas: a snowy village around a frozen rink, with a lit tree on the hill, presents, snowmen and candy canes.','holiday'],
  ['pumpkin','Pumpkin Hollow','Halloween: a haunted tower over a graveyard, a pumpkin patch and misty bogs.','holiday'],
  ['heartisle','Heartfall Isle','Valentine’s Day: a heart-shaped island of roses in a calm sea.','holiday'],
  ['harvest','Harvest Fields','Thanksgiving: ploughed fields, corn and hay bales around a farm pond and barn.','holiday'],
  ['egghunt','Egg Hunt Meadow','Easter: rolling spring meadows full of flowers, with painted eggs hidden everywhere.','holiday']];
const PB_TAU=Math.PI*2;
const PRENAME=Object.fromEntries(PREBUILT.map(([k,n])=>[k,n]));const FIRST_HOLI=(PREBUILT.find(x=>x[3]==='holiday')||[])[0];
function prebuiltMap(id){
  let seed=0;for(const ch of id)seed=(seed*131+ch.charCodeAt(0))>>>0;const seed0=seed;
  const rng=()=>{seed=(seed+0x6D2B79F5)>>>0;let t=seed;t=Math.imul(t^t>>>15,t|1);t^=t+Math.imul(t^t>>>7,t|61);return((t^t>>>14)>>>0)/4294967296};
  const hn=(q,r)=>{const v=Math.sin(q*12.9898+r*78.233+(seed0%997)*.37)*43758.5453;return v-Math.floor(v)}; // fixed per-hex noise
  const S9=R/9,m={},st={};
  const col=(h,top,tree)=>{h=Math.max(1,Math.round(h));let c='';for(let i=0;i<h-1;i++)c+=UNDER[top]||'d';return c+top+(tree?'t':'')};
  const keys=[];for(let q=-R;q<=R;q++)for(let r=-R;r<=R;r++)if(inBoard(q,r))keys.push([q,r]);
  const nearest=(x,y,f)=>{let best=null,bd=1e9;for(const [q,r] of keys){const k=K(q,r);if(f&&!f(k))continue;const d=Math.hypot(q+r/2-x,r*.866-y);if(d<bd){bd=d;best=k}}return best};
  const put=(t,x,y,f)=>{const k=nearest(x*S9,y*S9,f||(k=>!st[k]));if(k){st[k]=t;if(t!=='bridge')m[k]=m[k].replace(/t/g,'')}};
  const dry=k=>!st[k]&&!/[wl]t?$/.test(m[k]);
  for(const [q,r] of keys){const x=(q+r/2)/S9,y=r*.866/S9,d=Math.hypot(x,y),a=Math.atan2(y,x),nz=hn(q,r);
    const wave=Math.sin(x*.55)+Math.cos(y*.6)*.8+Math.sin((x+y)*.4)*.6;let h=1,top='g',tree=false;
    if(id==='crossing'){const rv=Math.abs(y-Math.sin(x*.42)*.9);
      if(rv<1.15){h=1;top='w'}else if(rv<1.9){h=1;top=nz<.5?'m':'s'}
      else{h=2+(wave>1.2?1:0)+(rv>6.5?1:0);top='g';tree=wave<-.9&&nz<.55;if(nz>.93)top='s'}
      if((Math.abs(x)<.55||Math.abs(Math.abs(x)-6)<.55)&&top!=='w'){top='p';tree=false;h=Math.min(h,2)}}
    else if(id==='kingshill'){h=d<1.3?6:d<2.6?5:d<3.9?4:d<5.2?3:d<6.6?2:1;top=d<1.3?'r':(h>=4&&nz<.25?'r':'g');tree=h<=2&&nz>.8;
      for(let i=0;i<6;i++){const aa=i/6*PB_TAU+Math.PI/6;if(d>1.3&&Math.abs(Math.sin(a-aa))*d<.5&&Math.cos(a-aa)>0){top='p';tree=false}}
      if(h===1&&wave<-1.4){top='w';tree=false}}
    else if(id==='caldera'){const cw=[Math.PI/2,Math.PI/2+PB_TAU/3,Math.PI/2-PB_TAU/3].some(aa=>Math.abs(Math.sin(a-aa))*d<.75&&Math.cos(a-aa)>0);
      if(d<1.1){h=4;top='x'}else if(d<3.2){h=3;top='r'}
      else if(d<5.2){if(cw){h=2;top='r'}else{h=1;top='l'}}
      else{h=2+(wave>.8?1:0);top=nz<.55?'d':'s';if(nz>.94&&d>6){h=4;top='x'}if(d>7.6&&wave<-.6){h=3;top='r'}}}
    else if(id==='frostfang'){const ax=Math.abs(x);
      if(ax>3.2){h=Math.min(8,3+(ax-3.2)*1.15+wave*.5);top=h>=6?(nz<.4?'r':'n'):'n';tree=h<=4&&nz>.72}
      else{h=Math.hypot(x,y*.8)<2.6?1:2;top=h===1?'i':'n';tree=h===2&&ax>2.2&&nz>.6}
      if(ax<.5&&h>=2){top='p';tree=false}}
    else if(id==='bog'){h=wave>1.1?2:1;top=h===2?'g':(wave<-.9?'w':(nz<.82?'m':'s'));tree=top!=='w'&&nz>.86;
      if(Math.abs(x-Math.sin(y*.5)*1.4)<.5&&top!=='w'){top='p';tree=false}}
    else if(id==='keep'){
      if(d<1.2){h=5;top='c'}else if(d<2.8){h=2;top='c'}else if(d<3.8){h=4;top='c'}else if(d<4.7){h=1;top='w'}
      else{h=1+(wave>.6?1:0)+(wave>1.5?1:0);top=nz>.92?'s':'g';tree=nz<.09}
      const gate=Math.abs(x)<.6&&d>=2.8;if(gate&&d<3.8){h=2;top='p'}if(gate&&d>=4.7){top='p';tree=false;h=1}}
    else if(id==='village'){h=1+(wave>1.3?1:0);top=nz>.9?'s':'g';tree=nz<.08;
      const rx=((x%4)+8)%4,ry=((y%3.46)+6.92)%3.46;if(rx<.55||ry<.5){top='p';tree=false;h=1}
      if(Math.hypot(Math.abs(x)-5.6,y)<1.3){h=1;top='w';tree=false}}
    else if(id==='frostmas'){h=1+(wave>1.1?1:0)+(d>7.6?1:0)+(d>8.4&&wave>0?1:0);top='n';tree=d>3.4&&nz>.86;
      if(d<1.25){h=3;top='n';tree=d<.45}else if(d<2.1){h=2;top='n'}else if(d<3.3){h=1;top='i';tree=false}
      if(d>=3.3&&[Math.PI/2,Math.PI/2+PB_TAU/3,Math.PI/2-PB_TAU/3].some(aa=>Math.abs(Math.sin(a-aa))*d<.5&&Math.cos(a-aa)>0)){top='p';tree=false;h=1}}
    else if(id==='pumpkin'){h=1+(wave>.9?1:0);top=nz>.8?'g':'d';tree=nz<.07;
      if(wave<-1.1){h=1;top='m';tree=false}
      if(d<1.6){h=4-(d>.9?1:0);top='r';tree=false}
      if(x<-2.2&&y<-1){top='g';tree=nz>.93}
      if(x>2.4&&y>.6&&Math.abs(Math.sin(y*1.6))<.55){top='d';h=1;tree=false}
      if(Math.abs(y+Math.sin(x*.5)*1.2)<.45&&d>1.6){top='p';tree=false;h=Math.min(h,2)}}
    else if(id==='heartisle'){const X=x/5.1,Y=-y/5.1+.3;const f=Math.pow(X*X+Y*Y-1,3)-X*X*Y*Y*Y;
      if(f<-.06){h=2+(f<-.42?1:0);top=nz>.88?'s':'g';tree=nz<.06}else if(f<.04){h=1;top='s'}else{h=1;top='w'}
      if(Math.hypot(Math.abs(x)-7.4,y-6.6)<1.5){h=1;top=Math.hypot(Math.abs(x)-7.4,y-6.6)<1?'g':'s'}
      if(Math.hypot(x,y+7.2)<1.4){h=1;top=Math.hypot(x,y+7.2)<.9?'g':'s'}}
    else if(id==='harvest'){h=1+(wave>1.3?1:0);top='g';tree=nz<.05;
      const field=Math.abs(y)>1.9&&Math.abs(x)>1.7&&d<7.8;if(field){top=(Math.round((y+20)/(.866/S9))%2)?'d':'g';tree=false;h=1}
      if(d<1.4){h=1;top='w'}else if(d<2){h=1;top='s'}
      if((Math.abs(x)<.5||Math.abs(y)<.45)&&d>=2){top='p';tree=false;h=1}}
    else if(id==='egghunt'){h=1+(wave>.5?1:0)+(wave>1.4?1:0);top='g';tree=nz<.05;
      const e=(x/3.1)**2+(y/4.3)**2;if(e<1){h=Math.max(h,2+Math.round((1-e)*2.4));top=e<.18&&nz<.35?'r':'g';tree=false}
      if(Math.hypot(x-5.3,y+4.2)<1.3||Math.hypot(x+5.6,y-3.8)<1.2){h=1;top='w';tree=false}
      if(nz>.93&&top==='g')top='s'}
    else if(id==='isles'){const ctr=[[0,0],...Array.from({length:6},(_,i)=>[Math.cos(i/6*PB_TAU)*5.4,Math.sin(i/6*PB_TAU)*5.4])];
      let dm=1e9;for(const [cx,cy] of ctr)dm=Math.min(dm,Math.hypot(x-cx,y-cy));
      let bar=false;for(let i=0;i<6;i++){const [cx,cy]=ctr[i+1];const t=Math.max(0,Math.min(1,(x*cx+y*cy)/(cx*cx+cy*cy)));if(Math.hypot(x-cx*t,y-cy*t)<.5)bar=true;
        const [nx,ny]=ctr[(i+1)%6+1];const u2=Math.max(0,Math.min(1,((x-cx)*(nx-cx)+(y-cy)*(ny-cy))/((nx-cx)**2+(ny-cy)**2)));if(i%2===0&&Math.hypot(x-cx-(nx-cx)*u2,y-cy-(ny-cy)*u2)<.45)bar=true}
      if(dm<1.9){h=dm<.9?3:2;top=dm<1.2&&nz<.3?'r':'g';tree=top==='g'&&nz>.7}else if(dm<2.5){h=1;top='s'}else if(bar){h=1;top='s'}else{h=1;top='w'}}
    m[K(q,r)]=col(h,top,tree);
  }
  if(id==='crossing'){for(const k in m)if(/w$/.test(m[k])){const [q,r]=P(k);const x=(q+r/2)/S9;if(Math.abs(x)<.55||Math.abs(Math.abs(x)-6)<.55)st[k]='bridge'}
    for(const sx of[-1,1])for(const sy of[-1,1])put('ruins',sx*3.6,sy*3.2,dry);put('tower',-6.8,0,dry);put('tower',6.8,0,dry)}
  else if(id==='kingshill'){put('tower',0,0,dry);for(let i=0;i<3;i++){const aa=i/3*PB_TAU;put('ruins',Math.cos(aa)*3.3,Math.sin(aa)*3.3,dry)}for(let i=0;i<6;i++){const aa=i/6*PB_TAU;put('wall',Math.cos(aa)*4.6,Math.sin(aa)*4.6,dry)}}
  else if(id==='caldera'){put('shrine',0,0,dry);put('ruins',1.6,1,dry);put('ruins',-1.6,-1,dry);for(let i=0;i<3;i++){const aa=Math.PI/2+i*PB_TAU/3+Math.PI/3;put('tower',Math.cos(aa)*6.4,Math.sin(aa)*6.4,dry)}}
  else if(id==='frostfang'){put('shrine',0,0,k=>!st[k]&&/i$/.test(m[k]));put('tower',-4.4,0,dry);put('tower',4.4,0,dry);put('ruins',-1.9,-2.8,dry);put('ruins',1.9,2.8,dry)}
  else if(id==='bog'){put('shrine',0,0,dry);for(const [x,y] of[[3,2.5],[-3,-2.5],[-3.4,2.8],[3.4,-2.8]])put('ruins',x,y,dry);for(const [x,y] of[[5,0],[-5,0],[0,5.2],[0,-5.2]])put('wall',x,y,dry)}
  else if(id==='keep'){put('shrine',0,1.9,dry);for(const sy of[-1,1])put('bridge',0,sy*4.25,k=>!st[k]&&/w$/.test(m[k]));for(let i=0;i<4;i++){const aa=Math.PI/4+i*Math.PI/2;put('tower',Math.cos(aa)*3.3,Math.sin(aa)*3.3,dry)}}
  else if(id==='village'){put('shrine',0,0,dry);for(const [x,y] of[[2,1.7],[-2,-1.7],[2,-1.7],[-2,1.7],[6,3.5],[-6,-3.5],[6,-3.5],[-6,3.5]])put(rng()<.6?'ruins':'wall',x,y,dry);put('tower',0,5.5,dry);put('tower',0,-5.5,dry)}
  else if(id==='isles'){put('tower',0,0,dry);for(let i=0;i<6;i++){const aa=i/6*PB_TAU;put(i%2?'ruins':'shrine',Math.cos(aa)*5.4,Math.sin(aa)*5.4,dry)}}
  else if(id==='frostmas'){for(let i=0;i<5;i++){const aa=i/5*PB_TAU+.3;put(i%2?'ruins':'wall',Math.cos(aa)*5.4,Math.sin(aa)*5.4,dry)}put('shrine',0,-5.9,dry)}
  else if(id==='pumpkin'){put('tower',0,0,k=>!st[k]&&/r$/.test(m[k]));put('ruins',-4.6,-3.4,dry);put('ruins',-3.2,-5.2,dry);put('wall',-5.8,-1.6,dry);put('shrine',4.8,4.4,dry)}
  else if(id==='heartisle'){put('shrine',0,-.6,dry);put('bridge',0,-6.05,k=>!st[k]&&/w$/.test(m[k]));put('ruins',-3,1.7,dry);put('ruins',3,1.7,dry)}
  else if(id==='harvest'){put('tower',5.4,-4.6,dry);put('ruins',6.3,-3.2,dry);put('ruins',-5.6,4.4,dry);put('wall',-6.6,-4.4,dry);put('wall',6.2,4.6,dry)}
  else if(id==='egghunt'){put('shrine',0,0,dry);put('ruins',-5,-4.2,dry);put('ruins',5.2,4.4,dry)}
  // holiday decorations: purely cosmetic props saved with the map
  const deco={},free=k=>!st[k]&&!deco[k]&&dry(k)&&!/t$/.test(m[k]);
  const scatter=(kind,n,f)=>{const ks=keys.map(([q,r])=>K(q,r)).filter(k=>free(k)&&(!f||f(k)));for(let i=0;i<n&&ks.length;i++){const j=Math.floor(rng()*ks.length);deco[ks[j]]=kind;ks.splice(j,1)}};
  const N=Math.max(1,Math.round(keys.length/271*(id==='harvest'?1.1:1)));const xy=k=>{const [q,r]=P(k);return [(q+r/2)/S9,r*.866/S9]};
  if(id==='frostmas'){for(const k in m)if(/t$/.test(m[k]))deco[k]='lights';
    const ringK=keys.map(([q,r])=>K(q,r)).filter(k=>{const [a,b]=xy(k);const dd=Math.hypot(a,b);return dd>.45&&dd<1.3&&free(k)});ringK.forEach((k,i)=>{if(i%2===0)deco[k]='gift'});
    scatter('snowman',5*N,k=>Math.hypot(...xy(k))>3.4);scatter('gift',4*N,k=>Math.hypot(...xy(k))>3.4);scatter('cane',6*N,k=>/p$/.test(m[k]))}
  else if(id==='pumpkin'){scatter('pumpkin',12*N,k=>{const [a,b]=xy(k);return a>2.2&&b>.4});scatter('grave',11*N,k=>{const [a,b]=xy(k);return a<-2&&b<-.8});scatter('pumpkin',5*N,k=>/p$/.test(m[k]));scatter('grave',3*N)}
  else if(id==='heartisle'){scatter('rose',14*N,k=>/g$/.test(m[k]));scatter('heart',8*N,k=>/[gs]$/.test(m[k]))}
  else if(id==='harvest'){scatter('corn',14*N,k=>/d$/.test(m[k]));scatter('hay',9*N,k=>/g$/.test(m[k]));scatter('pumpkin',5*N,k=>/g$/.test(m[k]))}
  else if(id==='egghunt'){scatter('egg',16*N,k=>/[gs]$/.test(m[k]));scatter('flower',16*N,k=>/g$/.test(m[k]))}
  return {map:m,struct:st,deco};
}
function setPreviewMap(id){const sm=id&&id.startsWith('saved:')?savedById(id.slice(6)):null;ui.previewDeco={};if(sm&&(sm.R||9)===R){ui.preview=sm.map;ui.previewStruct=sm.struct;ui.previewDeco=sm.deco||{}}else if(id&&id!=='random'&&PRENAME[id]){const r=prebuiltMap(id);ui.preview=r.map;ui.previewStruct=r.struct;ui.previewDeco=r.deco||{}}else{ui.preview=genMap('hills');ui.previewStruct=null}ui.previewArmy=null}
function applyPrebuilt(s,id){R=s.R||R;const r=prebuiltMap(id);s.map=r.map;s.struct=r.struct;s.deco=r.deco||{};s.mapName=PRENAME[id]||null;s.zones={};autoZones(s);dryZones(s);normStruct(s)}
// starting zones must be on land: drop water/lava hexes, then refill each zone with the nearest free land
function dryZones(s){const wet=k=>{const t=topT(s,k);return t==='w'||t==='l'||hasTree(s,k)};const seats={};for(const k in s.zones)(seats[s.zones[k]]=seats[s.zones[k]]||[]).push(k);
  for(const sd in seats){const ks=seats[sd],want=ks.length;let cx=0,cy=0;ks.forEach(k=>{const [q,r]=P(k);cx+=q+r/2;cy+=r*.866});cx/=want;cy/=want;
    ks.filter(wet).forEach(k=>delete s.zones[k]);let have=ks.filter(k=>!wet(k)).length;
    const cand=Object.keys(s.map).filter(k=>!(k in s.zones)&&!wet(k)&&!s.struct?.[k]).map(k=>{const [q,r]=P(k);return [Math.hypot(q+r/2-cx,r*.866-cy),k]}).sort((a,b)=>a[0]-b[0]);
    for(const [,k] of cand){if(have>=want)break;s.zones[k]=+sd;have++}}}
/* ---------- saved maps: battlefields players built, kept on this computer ---------- */
const DECO_KINDS=['lights','gift','cane','snowman','pumpkin','grave','heart','rose','hay','corn','egg','flower'];
const SAVED_KEY='hb-saved-maps';
function savedMaps(){try{const a=JSON.parse(localStorage.getItem(SAVED_KEY)||'[]');return Array.isArray(a)?a.filter(m=>m&&m.id&&m.map):[]}catch(e){return[]}}
function storeSaved(a){try{localStorage.setItem(SAVED_KEY,JSON.stringify(a));return true}catch(e){toast('Couldn’t save: storage is full.');return false}}
function savedById(id){return savedMaps().find(m=>m.id===id)}
function boardSizeName(r){const b=BOARDS.find(x=>x[0]===r);return b?b[1]:'Custom'}
function saveCurrentMap(name){name=(name||'').trim().slice(0,40)||'My map';const a=savedMaps();const ex=a.find(m=>m.name.toLowerCase()===name.toLowerCase());
  const rec={id:ex?ex.id:'m'+Date.now().toString(36),name,R:S.R||9,map:JSON.parse(JSON.stringify(S.map)),struct:JSON.parse(JSON.stringify(S.struct||{})),deco:JSON.parse(JSON.stringify(S.deco||{})),zones:JSON.parse(JSON.stringify(S.zones||{})),n:S.seats.length,t:Date.now()};
  if(ex)a.splice(a.indexOf(ex),1,rec);else a.unshift(rec);if(storeSaved(a)){delete PREVIEW['saved:'+rec.id];toast((ex?'Updated “':'Saved “')+name+'”.')}return rec}
function applySaved(s,m){s.R=m.R||9;R=s.R;s.map=JSON.parse(JSON.stringify(m.map));s.struct=JSON.parse(JSON.stringify(m.struct||{}));s.deco=JSON.parse(JSON.stringify(m.deco||{}));s.mapName=m.name;
  const zs=Object.values(m.zones||{});const seatsInZones=new Set(zs);if(zs.length&&seatsInZones.size===s.seats.length&&[...seatsInZones].every(i=>i<s.seats.length))s.zones=JSON.parse(JSON.stringify(m.zones));else{s.zones={};autoZones(s)}normStruct(s)}
function applyMapChoice(s,key){if(key&&key.startsWith('saved:')){const m=savedById(key.slice(6));if(m){applySaved(s,m);return m.name}}else if(key&&PRENAME[key]){applyPrebuilt(s,key);return PRENAME[key]}return null}
function exportMap(m){const blob=new Blob([JSON.stringify({hexbound:'map',v:1,name:m.name,R:m.R,map:m.map,struct:m.struct,deco:m.deco||{},zones:m.zones,n:m.n},null,0)],{type:'application/json'});
  const a=document.createElement('a');a.href=URL.createObjectURL(blob);a.download=(m.name.replace(/[^\w\- ]+/g,'').trim()||'map')+'.hexmap';document.body.appendChild(a);a.click();setTimeout(()=>{URL.revokeObjectURL(a.href);a.remove()},1500)}
function importMapFile(file,done){const rd=new FileReader();rd.onload=()=>{try{const d=JSON.parse(rd.result);if(!d||d.hexbound!=='map'||!d.map||typeof d.map!=='object')throw 0;
    const R0=+d.R||9;if(!BOARDS.some(b=>b[0]===R0))throw 0;for(const k in d.map){if(typeof d.map[k]!=='string'||!/^[a-z]{1,12}$/.test(d.map[k]))throw 0}
    const a=savedMaps();let name=String(d.name||'Imported map').slice(0,40);while(a.some(m=>m.name.toLowerCase()===name.toLowerCase()))name=name.replace(/( \(\d+\))?$/,m=>' ('+((+(m.match(/\d+/)||[1])[0])+1)+')');
    const rec={id:'m'+Date.now().toString(36),name,R:R0,map:d.map,struct:d.struct&&typeof d.struct==='object'?d.struct:{},zones:d.zones&&typeof d.zones==='object'?d.zones:{},deco:d.deco&&typeof d.deco==='object'?Object.fromEntries(Object.entries(d.deco).filter(([k,v])=>typeof v==='string'&&DECO_KINDS.includes(v))):{},n:+d.n||2,t:Date.now()};
    a.unshift(rec);if(storeSaved(a)){toast('Imported “'+name+'”.');done&&done(rec)}}catch(e){toast('That file isn’t a Hexbound Legends map.')}};rd.readAsText(file)}
const PREVIEW={};
function mapPreview(id){if(PREVIEW[id])return PREVIEW[id];let r,Rp=9;
  if(id.startsWith('saved:')){const m=savedById(id.slice(6));if(!m)return '';r={map:m.map,struct:m.struct||{},deco:m.deco||{}};Rp=m.R||9}
  else{const R0=R;R=9;try{r=prebuiltMap(id)}finally{R=R0}}
  const W=150,H=130,c=document.createElement('canvas');c.width=W*2;c.height=H*2;const g=c.getContext('2d');g.scale(2,2);const sz=Math.min(W/((2*Rp+1)*1.732),H/((2*Rp+1)*1.5+.5))*1.02;
  for(const k in r.map){const [q,rr]=P(k);const col=r.map[k].replace(/t/g,''),tt=col.slice(-1),h=col.length;const x=W/2+(q+rr/2)*sz*1.732,y=H/2+rr*sz*1.5;
    g.fillStyle=TERR[tt]?TERR[tt].top:'#888';g.beginPath();for(let i=0;i<6;i++){const a=Math.PI/6+i*Math.PI/3;g.lineTo(x+Math.cos(a)*sz,y+Math.sin(a)*sz)}g.closePath();g.fill();
    if(h>1){g.fillStyle=`rgba(255,255,255,${Math.min(.3,(h-1)*.055)})`;g.fill()}
    if(r.map[k].includes('t')){g.fillStyle='#24451f';g.beginPath();g.arc(x,y,sz*.45,0,PB_TAU);g.fill()}
    {const dk=r.deco&&r.deco[k];if(dk){g.fillStyle={lights:'#ffd84a',gift:'#e0383a',cane:'#ff5a6a',snowman:'#ffffff',pumpkin:'#ff8a1c',grave:'#9aa0a6',heart:'#ff3d7a',rose:'#d81b45',hay:'#e6c35a',corn:'#f2d040',egg:'#c79bff',flower:'#ff9de2'}[dk]||'#fff';g.beginPath();g.arc(x,y,sz*.36,0,PB_TAU);g.fill()}}
    if(r.struct[k]){g.fillStyle=r.struct[k]==='bridge'?'#8a5a2c':'#efe8d4';g.strokeStyle='#2a2622';g.lineWidth=.6;g.beginPath();g.arc(x,y,sz*.5,0,PB_TAU);g.fill();g.stroke()}}
  return PREVIEW[id]=c.toDataURL()}
function mapPickHTML(cur,attr,noSaved){const sv=noSaved?[]:savedMaps().map(m=>['saved:'+m.id,m.name,'Your saved map · '+boardSizeName(m.R)+' board']);return `<div class="mappick" role="radiogroup" aria-label="Map">`+[['random','Random','A new randomly generated Rolling Hills map each game. You can reshape it before the draft.'],...sv,...PREBUILT].map(([k,n,dsc])=>
  `${k===FIRST_HOLI?'<div class="mphead">Holiday maps</div>':''}<button type="button" role="radio" aria-checked="${cur===k}" class="${cur===k?'on':''}" ${attr}="${k}" title="${esc(dsc)}">${k==='random'?'<span class="mprand" aria-hidden="true">?</span>':`<img src="${mapPreview(k)}" alt="">`}<b>${k.startsWith('saved:')?'<i class="mpsv" aria-label="Saved map">★</i> ':''}${esc(n)}</b></button>`).join('')+`</div>`}

/* ================= STATE ================= */
function boardR(n){return n>=5?11:9}
function syncR(){R=(S&&S.R)||9}
function turnsPer(n){return n>=5?2:3}
const HBODY={swarm:3,chest:3,beast:4,warrior:5,knight:5,caster:5,archer:5,gunner:5,flyer:5,ghost:5,rider:6,wbeast:6,serpent:6,kraken:7,treant:8,brute:8,construct:8,dragon:9};
function figH(c){let h=HBODY[BODY[c.id]||c.b||'warrior']||5;if(c.k==='Squad')h=Math.max(3,h-1);if(c.hp>=9)h+=2;return h}
const BOARDS=[[9,'Standard',271],[11,'Large',397],[14,'Huge',631],[18,'Epic',1027]];
const boardName=r=>{const b=BOARDS.find(x=>x[0]===r);return b?b[1]+' · '+b[2].toLocaleString()+' hexes':''};
function newState(opts){
  R=opts.R||boardR(opts.n);
  const s={v:1,rev:0,code:opts.code,phase:'lobby',host:opts.host,n:opts.n,budget:opts.budget,
    rules:'classic',manual:true,turnOrder:'fixed',struct:{},born:Date.now()+Math.random(),R:R,seats:Array(opts.n).fill(null),map:genMap('hills'),zones:{},army:{},units:[],draft:null,deploy:null,turn:null,log:[],roll:null,winner:null,updated:Date.now()};
  autoZones(s);
  return s;
}

const NB=[[1,-1],[1,0],[0,1],[-1,1],[-1,0],[0,-1]]; // neighbour across side k (between vertex k and k+1)
const BODY={};
(`knight:halvane,pikes,valka,aldric,sergrave,moonguard,brennan
caster:vexa,ansel,oru,maelis,yselde,abbot,thessaly,hexers,icecaller,bogcrone,ankhet,morvane,orionne,vesna,nereids,quillon
warrior:ragnhild,thralls,duelist,frostjarl,croaklings,ghouls,molly,bilgewater,kaito,stonepath,redcaps,iris,ashfang
archer:archers,scouts,longbows,ossuary,ironbolt
gunner:liora,orrin,tinkers,thistle,coggs,powder,fitch
brute:drogmar,brakka,troll,yeti,magmaborn,brontes
beast:lurkers,stalkers,hounds,snowstalkers,greymane,ursa,silkweave,ironhide,ashi
wbeast:talon
rider:kael,mirage,lionsguard
flyer:kestra,seraphine,caelestine,titanelle,cliffhawk
dragon:drake,ryuun,pyrrhia
construct:sentinel,aurelion,golem,stoneguard,gravlok
swarm:imps,bats,scarabs,wasps,thistledown
treant:mossback,weeping,barkwarden
ghost:nyx,isolde,zephra,null
serpent:gorgut,sandmaw
kraken:deepmaw
chest:mimic`).split('\n').forEach(l=>{const [b,ids]=l.split(':');ids.split(',').forEach(id=>BODY[id]=b)});
const BIG={brute:1.25,construct:1.2,treant:1.25,dragon:1.3,kraken:1.2,serpent:1.15,wbeast:1.1,rider:1.1};
const UNDEAD=new Set(['thralls','ghouls','ossuary','sergrave','morvane','abbot','ossric','rattlebone','horde','boneriders','neferkhat','malachar']);
/* ================= PHASE ACTIONS ================= */
function startDraft(s){delete s.initRank;delete s.pend;
  s.phase='draft';s.army={};for(let i=0;i<s.n;i++)s.army[i]=[];
  s.draft={step:0,passed:{}};s.units=[];s.turn=null;s.winner=null;s.roll=null;
  log(s,'Draft begins. Snake order, '+s.budget+' points each.');
  normDraft(s);
}
function draftSeat(s){const n=s.n,st=s.draft.step,rd=Math.floor(st/n),ix=st%n;return rd%2===0?ix:n-1-ix}
function taken(s,seat){if(seat==null)seat=draftSeat(s);return new Set(s.army[seat]||[])}
const LV_BONUS={beginner:-.15,brutal:.25};
function budgetFor(s,seat){const lv=s.bots&&s.bots[seat];return Math.round(s.budget*(1+(LV_BONUS[lv]||0))/5)*5}
function normDraftNow(){if(S&&S.phase==='draft')commit(s=>normDraft(s))}
function canAfford(s,seat){const t=taken(s,seat),left=budgetFor(s,seat)-pts(s,seat);return CARDS.some(c=>!t.has(c.id)&&c.p<=left)}
function normDraft(s){
  for(let guard=0;guard<200;guard++){
    if(Object.keys(s.draft.passed).length>=s.n){finishDraft(s);return}
    const seat=draftSeat(s);
    if(s.draft.passed[seat]){s.draft.step++;continue}
    if(!canAfford(s,seat)){s.draft.passed[seat]=true;log(s,seatName(s,seat)+' is out of picks.');s.draft.step++;continue}
    return;
  }
}
function draftPick(cid){commit(s=>{const seat=draftSeat(s);if(s.army[seat].includes(cid))return;s.army[seat].push(cid);log(s,seatName(s,seat)+' drafts '+CARD[cid].n+'.');s.draft.step++;normDraft(s)})}
function draftPass(){commit(s=>{const seat=draftSeat(s);s.draft.passed[seat]=true;log(s,seatName(s,seat)+' stops drafting.');s.draft.step++;normDraft(s)})}
function finishDraft(s){
  s.units=[];
  for(let i=0;i<s.n;i++)(s.army[i]||[]).forEach(cid=>{const c=CARD[cid];for(let f=0;f<c.f;f++)s.units.push({id:i+'-'+cid+'-'+f,card:cid,o:i,hp:c.hp,k:null});if(c.base)s.units.push({id:i+'-'+cid+'-base',card:c.base,o:i,hp:CARD[c.base].hp,k:null})});
  for(let i=0;i<s.n;i++){const need=s.units.filter(u=>u.o===i).length;const a=zoneAnchor(s,i);if(a)growZone(s,i,a,need+2);}
  s.phase='deploy';s.deploy={seat:-1,ready:{}};nextDeploy(s);
  log(s,'Draft complete. Everyone deploys at the same time: place your figures in your start zone, then press Ready.');
}
function deploySeats(s){const o=[];for(let i=0;i<s.n;i++)if(s.units.some(u=>u.o===i))o.push(i);return o}
function nextDeploy(s){ // seat stays set to the first army still placing (older clients read it)
  const r=s.deploy.ready||(s.deploy.ready={});const left=deploySeats(s).filter(i=>!r[i]);
  if(left.length){s.deploy.seat=left[0];return}
  startBattle(s);
}
function setReady(s,seat,on){if(s.phase!=='deploy')return;const r=s.deploy.ready||(s.deploy.ready={});
  if(on){if(r[seat])return;autoDeploy(s,seat);r[seat]=true;log(s,seatName(s,seat)+' is ready.')}else{delete r[seat];log(s,seatName(s,seat)+' is changing their deployment.')}
  nextDeploy(s)}
// Online, each army keeps its placements in its own small record (games/CODEDseat), so players placing
// at the same moment never overwrite each other. The host folds them into the game once everyone is ready.
let depSubs=[],DEP={},depKey=null,depDone=null;
function depOnline(){return !!(S&&S.phase==='deploy'&&!LOCAL&&gameRef&&DB)}
function depRef(i){return DB.doc('games/'+S.code+'D'+i)} // a plain game key, so hosts on any app version accept it
function depSync(){
  if(!depOnline()){if(depSubs.length){depSubs.forEach(u=>{try{u()}catch(e){}});depSubs=[]}if(!S||S.phase!=='deploy'){DEP={};depKey=null}return}
  const key=S.code+'|'+S.born;if(depKey===key)return;
  depSubs.forEach(u=>{try{u()}catch(e){}});depSubs=[];DEP={};depKey=key;
  for(const i of deploySeats(S))depSubs.push(depRef(i).onSnapshot(snap=>{if(snap.metadata&&snap.metadata.hasPendingWrites)return;const d=snap.exists?snap.data():null;
    if(d&&S&&d.born===S.born&&!(DEP[i]&&DEP[i].t>d.t)){DEP[i]=d;renderAll()}},()=>{}));
}
function depGet(i){const d=DEP[i];return d&&S&&d.born===S.born?d:null}
function depReady(i){return depOnline()?!!(depGet(i)&&depGet(i).ready):!!((S.deploy&&S.deploy.ready)||{})[i]}
function applyDep(){ // show everyone's latest placements (local view only; the host commits them at the end)
  if(!depOnline())return;for(const u of S.units){const d=depGet(u.o);if(d)u.k=d.pl[u.id]||null}
}
function depEdit(seat,fn){
  if(!depOnline()){commit(fn);return}
  const s=structuredClone(S);s.deploy.ready={};deploySeats(S).forEach(i=>{if(depReady(i))s.deploy.ready[i]=true});fn(s);
  const pl={};s.units.filter(u=>u.o===seat&&u.k).forEach(u=>pl[u.id]=u.k);
  const d={born:S.born,pl,ready:!!(s.deploy.ready||{})[seat],t:Date.now(),updated:0};DEP[seat]=d;renderAll();
  depRef(seat).set(d).catch(()=>toast('Could not save your placement. Check your connection.'));
}
function depFinish(force){
  if(!depOnline()||!isHost()||readOnly)return;const all=deploySeats(S);
  if(!force&&!all.every(depReady))return;if(depDone===S.born)return;depDone=S.born;
  commit(s=>{for(const u of s.units){const d=depGet(u.o);if(d&&d.pl[u.id]&&!unitAt(s,d.pl[u.id]))u.k=d.pl[u.id]}
    s.deploy.ready={};for(const i of all){autoDeploy(s,i);s.deploy.ready[i]=true}log(s,'Every army is in position.');nextDeploy(s)});
}
function depSeat(){ // the army this screen is placing now
  if(!S||S.phase!=='deploy')return null;
  const mine=deploySeats(S).filter(i=>ctl(i)&&!isBot(i)&&!depReady(i));
  return mine.includes(ui.depSeat)?ui.depSeat:mine.length?mine[0]:null;
}
function autoDeploy(s,seat){
  const free=Object.keys(s.zones).filter(k=>s.zones[k]===seat&&!unitAt(s,k)&&!hasTree(s,k));
  free.sort(()=>Math.random()-.5);
  s.units.filter(u=>u.o===seat&&!u.k).forEach(u=>{const k=free.pop();if(k)u.k=k});
}
function startBattle(s){s.phase='battle';s.turn={round:0};newRound(s);checkWin(s)}
function aliveSeats(s){return [...new Set(s.units.filter(u=>u.hp>0&&u.k&&!isBase(u)).map(u=>u.o))]}
function newRound(s){
  s.turn.round++;
  if(s.turn.round>maxRounds(s)){endByPoints(s);return}
  if(classic(s)){
    Object.assign(s.turn,{stage:'orders',orders:{},order:[],idx:-1,seat:-1,marker:null,card:null,attacking:false,moved:{},atk:{}});
    log(s,'Round '+s.turn.round+': everyone secretly places order markers 1, 2, 3 and X.');
    return;
  }
  const alive=aliveSeats(s);
  const fixed=s.turnOrder==='fixed',kept=!fixed&&keptOrder(s);const rolls=kept?kept.map(i=>({i,r:0})):alive.map(i=>({i,r:fixed?0:1+rnd(20)})).sort((a,b)=>fixed?a.i-b.i:b.r-a.r||Math.random()-.5);
  if(!fixed&&!kept)s.initRank=rolls.map(x=>x.i);
  log(s,'Round '+s.turn.round+(fixed?' turn order: '+rolls.map(x=>seatName(s,x.i)).join(', '):kept?' turn order (from the opening initiative roll): '+rolls.map(x=>seatName(s,x.i)).join(', '):' initiative: '+rolls.map(x=>seatName(s,x.i)+' '+x.r).join(', '))+'.');
  const order=[];for(let t=0;t<turnsPer(s.n);t++)rolls.forEach(x=>order.push(x.i));
  Object.assign(s.turn,{order,idx:0,seat:order[0],card:null,attacking:false,moved:{},atk:{}});
}
function cardsAlive(s,seat){return [...new Set(s.units.filter(u=>u.o===seat&&u.hp>0&&u.k&&!isBase(u)).map(u=>u.card))]}
function needOrders(s){return s.phase==='battle'&&classic(s)&&s.turn.stage==='orders'?aliveSeats(s).filter(i=>!s.turn.orders[i]):[]}
function submitOrders(s,seat,ord){
  if(!(s.phase==='battle'&&classic(s)&&s.turn.stage==='orders')||s.turn.orders[seat])return;
  s.turn.orders[seat]=ord;log(s,seatName(s,seat)+' has placed order markers.');
  if(needOrders(s).length)return;
  if(s.turnOrder!=='fixed'&&keptOrder(s)){const ranked=keptOrder(s);log(s,'Round '+s.turn.round+' turn order (from the opening initiative roll): '+ranked.map(i=>seatName(s,i)).join(', ')+'.');startOrderPlay(s,ranked);return}
  if(s.turnOrder!=='fixed'&&manualOn(s)&&aliveSeats(s).some(i=>!isBot(i))){ // players roll their own d20
    const alive=aliveSeats(s);s.turn.stage='init';s.turn.init={buckets:[alive],bi:0,group:alive,cur:{},hist:{},tie:0};alive.forEach(i=>s.turn.init.hist[i]=[]);
    log(s,'Round '+s.turn.round+': everyone rolls a d20 for initiative.');return}
  // initiative: everyone rolls a d20; tied players roll again among themselves
  const alive=aliveSeats(s);const roll20={};alive.forEach(i=>roll20[i]=[]);
  const resolve=(g,depth)=>{if(g.length<=1&&depth>0)return g;if(depth>25)return g.sort(()=>Math.random()-.5);
    g.forEach(i=>roll20[i].push(1+rnd(20)));const byR={};g.forEach(i=>{const r=roll20[i][roll20[i].length-1];(byR[r]=byR[r]||[]).push(i)});
    return Object.keys(byR).map(Number).sort((x,y)=>y-x).flatMap(r=>byR[r].length>1?resolve(byR[r],depth+1):byR[r])};
  let ranked;
  if(s.turnOrder==='fixed'){ranked=alive.slice().sort((a,b)=>a-b);log(s,'Round '+s.turn.round+' turn order: '+ranked.map(i=>seatName(s,i)).join(', ')+'.')}
  else{ranked=resolve(alive,0);s.initRank=ranked.slice();log(s,'Round '+s.turn.round+' initiative: '+ranked.map(i=>seatName(s,i)+' '+roll20[i].join('→')).join(', ')+'.')}
  startOrderPlay(s,ranked);
}
// initiative is rolled once, at the start of each game; later rounds keep that order
function keptOrder(s){if(!s.initRank)return null;const alive=aliveSeats(s);const r=s.initRank.filter(i=>alive.includes(i));alive.forEach(i=>{if(!r.includes(i))r.push(i)});return r}
function startOrderPlay(s,ranked){
  const order=[];for(let m=1;m<=3;m++)ranked.forEach(i=>order.push({i,m}));
  Object.assign(s.turn,{stage:'play',order,idx:-1});delete s.turn.init;
  nextTurn(s);
}
/* initiative rolled by the players: one d20 each; tied players roll again among themselves */
function rollInit(s,seat){
  const it=s.turn&&s.turn.init;if(!it||s.turn.stage!=='init'||!it.group.includes(seat)||it.cur[seat]!=null)return false;
  const r=1+rnd(20);it.cur[seat]=r;it.hist[seat].push(r);s.lastThrow={id:Math.random(),faces:[{n:r,c:SEATC[seat]}]};
  log(s,seatName(s,seat)+' rolls '+r+' for initiative.');
  if(!it.group.every(i=>it.cur[i]!=null))return true;
  const by={};it.group.forEach(i=>(by[it.cur[i]]=by[it.cur[i]]||[]).push(i));
  const split=Object.keys(by).map(Number).sort((a,b)=>b-a).map(r=>by[r]);
  it.buckets.splice(it.bi,1,...split);
  const nb=it.buckets.findIndex(b=>b.length>1);
  if(nb>=0){it.bi=nb;it.group=it.buckets[nb];it.cur={};it.tie++;log(s,'Tie! '+it.group.map(i=>seatName(s,i)).join(' and ')+' roll again.')}
  else{const ranked=it.buckets.flat();s.initRank=ranked.slice();log(s,'Round '+s.turn.round+' initiative: '+ranked.map(i=>seatName(s,i)+' '+it.hist[i].join('→')).join(', ')+'.');startOrderPlay(s,ranked)}
  return true;
}
async function rollInitFor(seat){
  if(LOCAL||!gameRef){commit(s=>rollInit(s,seat));return}
  try{let lease={acquired:false};for(let i=0;i<30&&!lease.acquired;i++){lease=await gameRef.acquire({holder:myId,ttlMs:1000});if(!lease.acquired)await new Promise(r=>setTimeout(r,120+Math.random()*200))}
    const snap=await gameRef.get();if(snap.exists)S=structuredClone(snap.data());commit(s=>rollInit(s,seat));
  }catch(e){toast('Could not send your roll. Try again.')}
}
function initMine(){const it=S&&S.phase==='battle'&&S.turn&&S.turn.stage==='init'&&S.turn.init;if(!it)return [];return it.group.filter(i=>it.cur[i]==null&&ctl(i)&&!isBot(i))}
let initTimer=null;
function initTick(){
  const it=S&&S.phase==='battle'&&S.turn&&S.turn.stage==='init'&&S.turn.init;if(!it||initTimer||diceBusy||!LOCAL)return;
  const b=it.group.find(i=>it.cur[i]==null&&isBot(i));if(b===undefined)return;
  initTimer=setTimeout(()=>{initTimer=null;if(S&&S.turn&&S.turn.stage==='init')commit(s=>rollInit(s,b))},800);
}
function endTurn(s){
  if(s.phase!=='battle')return;
  const t=s.turn;
  if(t.card){let healed=0;s.units.forEach(u=>{if(u.card===t.card&&u.o===t.seat&&u.hp>0&&u.k&&structAt(s,u.k)==='shrine'&&u.hp<CARD[u.card].hp){u.hp++;healed++}});
    if(healed)log(s,CARD[t.card].n+' is healed by the shrine.')}
  if(t.card&&CARD[t.card].ab.includes('regen')){
    let healed=0;s.units.forEach(u=>{if(u.card===t.card&&u.o===t.seat&&u.hp>0&&u.hp<CARD[u.card].hp){u.hp++;healed++}});
    if(healed)log(s,CARD[t.card].n+' regenerates 1 wound.');
  }
  if(t.seat>=0)raiseDead(s,t.seat);
  nextTurn(s);
}
function nextTurn(s){
  const t=s.turn;
  for(;;){
    t.idx++;
    if(t.idx>=t.order.length){newRound(s);return}
    const e=t.order[t.idx];
    if(typeof e==='object'){
      const seat=e.i,cid=(t.orders[seat]||{})[e.m];
      if(!s.units.some(u=>u.o===seat&&u.hp>0&&u.k))continue;
      if(!cid||!s.units.some(u=>u.o===seat&&u.card===cid&&u.hp>0&&u.k)){log(s,seatName(s,seat)+' reveals order '+e.m+(cid?' on '+CARD[cid].n+', which is destroyed':'')+': turn lost.');raiseDead(s,seat);continue}
      Object.assign(t,{seat,marker:e.m,card:cid,attacking:false,moved:{},atk:{}});
      log(s,seatName(s,seat)+' reveals order '+e.m+': '+CARD[cid].n+'.');return;
    }
    if(!s.units.some(u=>u.o===e&&u.hp>0&&u.k&&!isBase(u))&&s.units.some(u=>u.o===e&&u.hp>0&&u.k))raiseDead(s,e);
    if(s.units.some(u=>u.o===e&&u.hp>0&&u.k&&!isBase(u))){Object.assign(t,{seat:e,card:null,attacking:false,moved:{},atk:{}});return}
  }
}
function checkWin(s){
  if(s.phase!=='battle')return;
  const alive=aliveSeats(s);
  if(alive.length<=1){s.phase='over';s.winner=alive.length?alive[0]:-1;log(s,alive.length?seatName(s,alive[0])+' wins the battle!':'Mutual destruction. No winner.')}
}
function endByPoints(s){
  let best=-1,bv=-1,tie=false;
  for(let i=0;i<s.n;i++){const cs=new Set(s.units.filter(u=>u.o===i&&u.hp>0).map(u=>u.card));const v=[...cs].reduce((a,c)=>a+CARD[c].p,0);
    log(s,seatName(s,i)+' holds '+v+' points of survivors.');if(v>bv){bv=v;best=i;tie=false}else if(v===bv)tie=true}
  s.phase='over';s.winner=tie?-1:best;log(s,tie?'Time is up: a draw.':'Time is up: '+seatName(s,best)+' wins on points.');
}

/* ================= MOVEMENT & COMBAT ================= */
function moveOpts(s,u){
  const c=CARD[u.card],fly=has(u,'fly'),phase=has(u,'phase');
  const start=u.k,best={[start]:{c:0,p:null}},q=[start];const out={};
  while(q.length){
    q.sort((a,b)=>best[a].c-best[b].c);const cur=q.shift();const [cq,cr]=P(cur);const cc=best[cur].c;
    if(cur!==start){const tt=topT(s,cur);if(!fly&&((tt==='w'&&!has(u,'swim')&&structAt(s,cur)!=='bridge')||(tt==='l'&&!has(u,'lava'))))continue}
    for(const [nq,nr] of nbrs(cq,cr)){
      const nk=K(nq,nr);const gh=ground(s,nk);if(!gh)continue;
      const occ=unitAt(s,nk);
      if(!fly&&!has(u,'burrow')&&hasTree(s,nk))continue;
      if(occ&&occ.o!==u.o&&!fly&&!phase)continue;
      let cost=1;
      if(!fly){const dh=gh-ground(s,cur);if(!has(u,'leap')){if(classic(s)){if(dh>figH(c))continue}else{if(dh>2)continue;if(dh<-4)continue}cost+=Math.max(0,dh)}cost+=structAt(s,nk)==='bridge'?0:terrExtra(topT(s,nk),u)}
      const nc=cc+cost;if(nc>c.mv)continue;
      if(!best[nk]||best[nk].c>nc){best[nk]={c:nc,p:cur};q.push(nk)}
    }
  }
  for(const k in best){if(k===start)continue;if(unitAt(s,k)||hasTree(s,k))continue;out[k]=best[k]}
  return {dest:out,tree:best};
}
function pathTo(tree,k){const p=[];while(k){p.unshift(k);k=tree[k].p}return p}
function hexLine(a,b){
  const N=dist(a,b),out=[];
  for(let i=1;i<N;i++){const t=i/N;let x=a[0]+(b[0]-a[0])*t+1e-6,z=a[1]+(b[1]-a[1])*t+1e-6,y=-x-z;
    let rx=Math.round(x),rz=Math.round(z),ry=Math.round(y);const dx=Math.abs(rx-x),dz=Math.abs(rz-z),dy=Math.abs(ry-y);
    if(dx>dy&&dx>dz)rx=-ry-rz;else if(dz>dy)rz=-rx-ry;out.push(K(rx,rz))}
  return out;
}
function canHit(s,a,t){
  const c=CARD[a.card];const pa=P(a.k),pt=P(t.k);const d=dist(pa,pt);const ha=ground(s,a.k),ht=ground(s,t.k);
  if(d===1)return !has(a,'arc')&&Math.abs(ha-ht)<=4; // a mortar can't hit what's next to it
  if(c.rg<=1)return false;
  const rng=c.rg+(has(a,'eagle')&&ha>ht?1:0)+(structAt(s,a.k)==='tower'?1:0);if(d>rng)return false;
  if(has(a,'arc'))return true; // lobbed shells fly over walls, trees and hills
  const top=Math.max(ha,ht);
  for(const k of hexLine(pa,pt)){if(hasTree(s,k)&&ground(s,k)+2>Math.min(ha,ht))return false;if(ground(s,k)>top)return false}
  return true;
}
function atkLeft(s,u){const t=s.turn;return (has(u,'twin')?2:1)-(t.atk[u.id]||0)}
function targetsFor(s,u){
  const res={};if(atkLeft(s,u)<=0)return res;
  s.units.forEach(o=>{if(o.hp<=0||!o.k)return;
    if(o.o!==u.o&&canHit(s,u,o))res[o.k]='atk';
    else if(o.o===u.o&&o!==u&&has(u,'mend')&&o.hp<CARD[o.card].hp&&dist(P(u.k),P(o.k))===1)res[o.k]='mend';});
  return res;
}
function wound(s,u,n,why){
  u.hp-=n;
  if(u.hp<=0){u.hp=0;log(s,CARD[u.card].n+' ('+seatName(s,u.o)+') is destroyed'+(why?' by '+why:'')+'.');if(ui.sel===u.id)ui.sel=null}
}
function doMove(uid,dest){
  if(S&&S.pend)return;
  commit(s=>{
    const u=s.units.find(x=>x.id===uid);const {tree}=moveOpts(s,u);if(!tree[dest])return;
    const path=pathTo(tree,dest);const fly=has(u,'fly');
    const steps=[];for(let i=0;i<path.length-1;i++)steps.push([path[i],path[i+1]]);
    const strikers=[];
    if(!has(u,'phase')&&!has(u,'steady')){
      (fly?steps.slice(0,1):steps).forEach(([a,b])=>{
        s.units.forEach(e=>{if(e.hp>0&&e.k&&e.o!==u.o&&dist(P(e.k),P(a))===1&&dist(P(e.k),P(b))>1&&!strikers.includes(e.id))strikers.push(e.id)})
      });
    }
    if(strikers.length&&manualOn(s)&&!isBot(u.o)){s.pend={kind:'leave',uid,dest,steps,strikers,t0:Date.now()};return}
    const rows=[];
    for(const eid of strikers){if(u.hp<=0)break;const e=s.units.find(x=>x.id===eid);const r=roll(1);const hit=r[0]==='sk';
      rows.push({l:CARD[e.card].n+' parting strike',a:r,d:[],res:hit?'1 wound':'miss'});
      if(hit)wound(s,u,1,'a parting strike')}
    finishMove(s,u,dest,steps,rows,strikers.length);
  });
  if(S.units.find(x=>x.id===uid&&x.hp<=0))ui.sel=null;
  renderAll();
}
function finishMove(s,u,dest,steps,rows,nStrike){
  const fly=has(u,'fly');let fallDice=0;
  if(classic(s)&&!fly&&!has(u,'leap')){const H=figH(CARD[u.card]);steps.forEach(([a,b])=>{const drop=ground(s,a)-ground(s,b);if(drop>=H)fallDice+=1+Math.floor((drop-H)/5)})}
  if(u.hp>0&&fallDice){const r=roll(fallDice);const w=r.filter(x=>x==='sk').length;rows.push({l:CARD[u.card].n+' falls',a:r,d:[],res:w?w+' wound'+(w>1?'s':''):'lands safely'});
    log(s,CARD[u.card].n+' takes a big fall: '+(w?w+' wound'+(w>1?'s':''):'no damage')+'.');if(w){u.k=dest;wound(s,u,w,'a fall')}}
  if(u.hp>0){u.k=dest;log(s,CARD[u.card].n+' moves'+(nStrike?' through '+nStrike+' parting strike'+(nStrike>1?'s':''):'')+'.');
    if(topT(s,dest)==='l'&&!has(u,'lava')){rows.push({l:'Lava burn',a:[],d:[],res:'1 wound'});wound(s,u,1,'lava');log(s,CARD[u.card].n+' is burned by lava.')}}
  s.turn.moved[u.id]=true;
  if(rows.length)s.roll={id:Math.random(),t:CARD[u.card].n+' moves',rows};
  checkWin(s);
}
function doAttack(uid,tk){
  if(S&&S.pend)return;
  commit(s=>{
    const u=s.units.find(x=>x.id===uid);const tg=unitAt(s,tk);if(!u||!tg)return;
    s.turn.attacking=true;s.turn.atk[u.id]=(s.turn.atk[u.id]||0)+1;
    if(tg.o===u.o){tg.hp=Math.min(CARD[tg.card].hp,tg.hp+1);log(s,CARD[u.card].n+' mends '+CARD[tg.card].n+' (+1 life).');s.roll={id:Math.random(),by:u.id,tg:[tg.id],t:'Mend',rows:[{l:CARD[tg.card].n+' healed',a:[],d:[],res:'+1 life'}]};return}
    const melee=dist(P(u.k),P(tk))===1;
    const list=(melee&&has(u,'sweep'))?s.units.filter(o=>o.hp>0&&o.k&&o.o!==u.o&&dist(P(o.k),P(u.k))===1):[tg];
    if(manualOn(s)&&(!isBot(u.o)||list.some(t=>!isBot(t.o)))){const p={kind:'atk',by:u.id,list:list.map(t=>t.id),i:0,melee,rows:[]};s.pend=p;pendSetup(s,p);return}
    const rows=[];const c=CARD[u.card];
    for(const t of list){
      if(u.hp<=0)break;
      const {A,D}=diceAB(s,u,u.k,t,t.k);
      rows.push(resolveHit(s,u,t,roll(A),roll(D),melee));
    }
    s.roll={id:Math.random(),by:u.id,tg:list.map(t=>t.id),t:c.n+' attacks',rows};
    checkWin(s);
  });
  afterAttack(uid);
}
function afterAttack(uid){
  const u=S.units.find(x=>x.id===uid);if(!S.pend&&(!u||u.hp<=0||atkLeft(S,u)<=0))ui.sel=null;
  renderAll();if(!S.pend)flashRoll();
}
function resolveHit(s,u,t,ar,dr,melee){
  const c=CARD[u.card];const sk=ar.filter(x=>x==='sk').length;let sh=dr.filter(x=>x==='sh').length+(has(t,'blink')?1:0);
  let w=Math.max(0,sk-sh);
  if(w&&has(u,'venom'))w++;
  let res=w?w+' wound'+(w>1?'s':'')+(has(u,'venom')?' (venom)':''):'blocked';
  log(s,c.n+' attacks '+CARD[t.card].n+': '+sk+' skull'+(sk!==1?'s':'')+' vs '+sh+' shield'+(sh!==1?'s':'')+(w?', '+w+' wound'+(w>1?'s':''):', no damage')+'.');
  if(w)wound(s,t,w,c.n);
  if(w&&has(u,'drain')&&u.hp<c.hp){u.hp++;res+=' · drain +1';log(s,c.n+' drains 1 life.')}
  if(melee&&has(t,'riposte')&&sh>sk&&t.hp>0){res+=' · riposte!';log(s,CARD[t.card].n+' ripostes for 1 wound.');wound(s,u,1,'a riposte')}
  return {l:c.n+' → '+CARD[t.card].n,a:ar,d:dr,blink:has(t,'blink'),res,tid:t.id,w,rip:/riposte/.test(res)?1:0};
}

/* ================= DICE ROLLED BY THE PLAYERS ================= */
// s.pend holds a roll that waits for a player: an attack (attacker rolls, then defender)
// or breaking away from adjacent enemies (the moving player rolls one die per enemy).
function manualOn(s){return s.manual!==false}
function pendSetup(s,p){const u=s.units.find(x=>x.id===p.by),t=s.units.find(x=>x.id===p.list[p.i]);const {A,D}=diceAB(s,u,u.k,t,t.k);
  p.A=A;p.D=D;p.ar=null;p.dr=null;p.step='atk';p.t0=Date.now()}
function pendRoller(s){const p=s&&s.pend;if(!p)return null;const f=id=>s.units.find(x=>x.id===id);
  if(p.kind==='leave')return f(p.uid).o;return p.step==='atk'?f(p.by).o:f(p.list[p.i]).o}
function pendRoll(){
  if(!S||!S.pend)return;const before=S.roll&&S.roll.id;let uid=null;
  commit(s=>{const p=s.pend;if(!p)return;const f=id=>s.units.find(x=>x.id===id);
    if(p.kind==='leave'){const u=f(p.uid);uid=u.id;const rows=[];const r=roll(p.strikers.length);p.ar=r;s.lastThrow={id:Math.random(),faces:r};
      p.strikers.forEach((eid,i)=>{const e=f(eid);const hit=r[i]==='sk';rows.push({l:CARD[e.card].n+' parting strike',a:[r[i]],d:[],res:hit?'1 wound':'miss'});if(hit&&u.hp>0)wound(s,u,1,'a parting strike')});
      s.pend=null;finishMove(s,u,p.dest,p.steps,rows,p.strikers.length);
      return}
    const u=f(p.by),t=f(p.list[p.i]);uid=u.id;
    if(p.step==='atk'){p.ar=roll(p.A);s.lastThrow={id:Math.random(),faces:p.ar};p.step='def';p.t0=Date.now();if(p.D>0||has(t,'blink'))return;p.dr=[]}
    else{p.dr=roll(p.D);s.lastThrow={id:Math.random(),faces:p.dr}}
    const row=resolveHit(s,u,t,p.ar,p.dr,p.melee);p.rows.push(row);
    s.roll={id:Math.random(),by:u.id,tg:[t.id],t:CARD[u.card].n+' attacks',rows:p.rows.slice()};
    p.i++;while(p.i<p.list.length&&!(f(p.list[p.i]).hp>0&&f(p.list[p.i]).k))p.i++;
    if(u.hp>0&&p.i<p.list.length)pendSetup(s,p);else s.pend=null;
    checkWin(s);
  });
  if(S.roll&&S.roll.id!==before&&!S.pend){if(uid){const u=S.units.find(x=>x.id===uid);if(!u||u.hp<=0||(S.turn&&S.turn.atk[uid]&&atkLeft(S,u)<=0))ui.sel=null}flashRoll()}
  renderAll();
}
let pendTimer=null;
function pendTick(){
  if(!S||!S.pend||pendTimer||diceBusy)return;const r=pendRoller(S);if(r==null)return;
  if(isBot(r)&&LOCAL)pendTimer=setTimeout(()=>{pendTimer=null;if(S&&S.pend&&pendRoller(S)===r)pendRoll()},950);
  else if(S.pend.step==='def'&&!ctl(r))setTimeout(()=>{if(S&&S.pend)renderChips()},15500);
}
function waitPend(){return new Promise(res=>{const f=()=>{if(!S||!S.pend)res();else setTimeout(f,150)};f()})}

/* ================= BOTS ================= */
function diceAB(s,u,uk,t,tk,moved){
  const c=CARD[u.card],tc=CARD[t.card];const ha=ground(s,uk),ht=ground(s,tk);const dd=dist(P(uk),P(tk));
  const near=(x,xk,pred)=>s.units.some(o=>o.id!==x.id&&o.hp>0&&o.k&&o.o===x.o&&dist(P(o.k),P(xk))===1&&pred(o));
  const mv=moved!=null?moved:!!(s.turn&&s.turn.moved&&s.turn.moved[u.id]);
  const A=Math.max(0,c.at+(ha>ht?1:0)+(has(u,'rage')&&u.hp<c.hp?1:0)+(has(u,'charge')&&mv?1:0)
    +(near(u,uk,o=>has(o,'rally'))?1:0)+(has(u,'brood')&&near(u,uk,o=>o.card===u.card)?1:0)+(has(u,'gunblade')&&dist(P(uk),P(tk))===1?1:0)+(has(u,'naughty')&&t.hp<CARD[t.card].hp?1:0)+(has(u,'packhunt')?Math.min(2,s.units.filter(o=>o.id!==u.id&&o.hp>0&&o.k&&o.o===u.o&&o.card===u.card&&dist(P(o.k),P(tk))===1).length):0)+(topT(s,uk)==='x'?1:0)-(has(t,'camo')&&dd>1?1:0)-(has(t,'dread')&&dd===1?1:0));
  let adj=0;if(has(t,'bulwark'))adj=Math.min(2,s.units.filter(o=>o.id!==t.id&&o.hp>0&&o.k&&o.o===t.o&&dist(P(o.k),P(tk))===1).length);
  const t0=topT(s,tk);
  const D=Math.max(0,tc.df+(ht>ha?1:0)+adj+(structAt(s,tk)==='ruins'?1:0)+(near(t,tk,o=>has(o,'ward'))?1:0)+(t0==='c'?1:0)-(t0==='i'?1:0)-(has(u,'pierce')?1:0));
  return {A,D};
}
const BOT_NAMES=['Iron Warlord','The Clockwork Marshal','Grim Tactician','Lady Gambit','Old Strategos','Captain Cogsworth','The Hex Oracle','Brass Baron'];
const LEVELS=['beginner','easy','normal','hard','brutal'];
const LV_NAME={beginner:'Beginner',easy:'Easy',normal:'Normal',hard:'Hard',brutal:'Brutal'};
const LV_NOTE={beginner:'−15% points',brutal:'+25% points'};
const lvLabel=l=>LV_NAME[l]+(LV_NOTE[l]?' · '+LV_NOTE[l]:'');
function isBot(i){return !!(S&&S.bots&&S.bots[i])}
function woundValue(t){const c=CARD[t.card];return c.p/(c.f*c.hp)/30}
function expW(s,u,uk,t,tk,moved){
  const {A,D}=diceAB(s,u,uk,t,tk,moved);
  let ev=Math.max(0,A*.5-D/3);if(ev<.15&&A>0)ev+=.12*A/(D+1);
  if(has(u,'venom')&&ev>.1)ev+=.6;
  return Math.min(ev,t.hp+.5);
}
function attackScore(s,u,uk,t,moved,lvl){
  const c=CARD[t.card];
  if(lvl==='brutal'){const {A,D}=diceAB(s,u,uk,t,t.k,moved);const o=woundOdds(A,D,has(t,'blink')?1:0,has(u,'venom'),t.hp);
    let sc=o.ev*woundValue(t)+o.kill*c.p/c.f/30*.9+(t.hp<c.hp?.06:0);
    if(has(t,'riposte')&&dist(P(uk),P(t.k))===1)sc-=o.blocked*woundValue(u)*.9;
    return sc}
  const ev=expW(s,u,uk,t,t.k,moved);
  let sc=Math.min(ev,t.hp)*woundValue(t);
  if(ev>=t.hp*.85)sc+=c.p/c.f/30*.6;
  return sc;
}
const _bin={};
function binom(n,p){const key=n+'|'+p;if(_bin[key])return _bin[key];let d=[1];for(let i=0;i<n;i++){const nd=new Array(d.length+1).fill(0);for(let k=0;k<d.length;k++){nd[k]+=d[k]*(1-p);nd[k+1]+=d[k]*p}d=nd}return _bin[key]=d}
function woundOdds(A,D,blink,venom,hp){ // exact expected wounds (capped at hp) and kill chance
  const sk=binom(A,.5),sh=binom(D,1/3);let ev=0,kill=0,blocked=0;
  for(let i=0;i<sk.length;i++)for(let j=0;j<sh.length;j++){const pr=sk[i]*sh[j];let w=Math.max(0,i-j-blink);if(w&&venom)w++;ev+=pr*Math.min(w,hp);if(w>=hp)kill+=pr;if(j+blink>i)blocked+=pr}
  return {ev,kill,blocked};
}
function cardPower(c){return c.f*(c.hp*1.1+c.at*2.2+c.df*1.6+c.mv*.5+(c.rg>1?Math.min(c.rg,7)*.45:0))+c.ab.length*2.2*Math.sqrt(c.f)}
function cardDU(c){
  let dmg=Math.max(.12,c.at*.5-.85);if(c.ab.includes('twin'))dmg*=1.7;if(c.ab.includes('venom'))dmg+=.35;if(c.ab.includes('sweep'))dmg*=1.25;if(c.ab.includes('pierce'))dmg+=.3;
  dmg*=(1+(c.rg>1?Math.min(c.rg,7)*.09:0))*(1+(c.mv-5)*.06)*(c.ab.includes('fly')?1.15:1);
  let take=Math.max(.22,1.5-c.df/3);if(c.ab.includes('blink'))take=Math.max(.15,take-.3);
  let dur=c.hp/take;if(c.ab.includes('regen'))dur*=1.3;if(c.ab.includes('mend'))dur*=1.15;if(c.ab.includes('drain'))dur*=1.15;
  const extra=1+.04*c.ab.filter(a=>!['twin','venom','sweep','pierce','fly','blink','regen','mend','drain'].includes(a)).length;
  return {d:c.f*dmg*extra,u:c.f*dur};
}
function botDraftPick(s,seat,lvl){
  const t=taken(s,seat),left=budgetFor(s,seat)-pts(s,seat);const pool=CARDS.filter(c=>!t.has(c.id)&&c.p<=left);if(!pool.length)return null;
  if(lvl==='beginner')return pool[rnd(pool.length)].id;
  if(lvl==='easy'&&Math.random()<.6)return pool[rnd(pool.length)].id;
  let D=0,U=0;for(const id of s.army[seat]||[]){const x=cardDU(CARD[id]);D+=x.d;U+=x.u}
  const jit=lvl==='normal'?.2:.1,M={},riv=new Set();for(const k in s.army)if(+k!==seat)(s.army[k]||[]).forEach(c=>riv.add(c));
  for(const c of pool){const x=cardDU(c);M[c.id]=((D+x.d)*(U+x.u)-D*U)/c.p*(1-jit/2+Math.random()*jit)*(riv.has(c.id)?.8:1)}
  pool.sort((a,b)=>M[b.id]-M[a.id]);
  return (lvl==='hard'||lvl==='brutal'?pool[0]:pool[rnd(Math.min(3,pool.length))]).id;
}
function botDeploy(s,seat){
  const zone=Object.keys(s.zones).filter(k=>s.zones[k]===seat&&!unitAt(s,k)&&!hasTree(s,k)&&topT(s,k)!=='l');
  const foes=Object.keys(s.zones).filter(k=>s.zones[k]!==seat).map(P);
  const fa=foes.length?[foes.reduce((a,p)=>a+p[0],0)/foes.length,foes.reduce((a,p)=>a+p[1],0)/foes.length]:[0,0];
  const dOf=k=>dist(P(k),fa);
  const units=s.units.filter(u=>u.o===seat&&!u.k).sort((a,b)=>CARD[a.card].rg-CARD[b.card].rg);
  for(const u of units){
    if(!zone.length)break;const c=CARD[u.card];
    const score=k=>(c.rg>2?dOf(k)*.4+ground(s,k)*.6:-dOf(k)+ground(s,k)*.3)+(topT(s,k)==='c'?.8:0)+(topT(s,k)==='x'?.6:0)-(topT(s,k)==='w'?2:0);
    zone.sort((a,b)=>score(b)-score(a));u.k=zone.shift();
  }
}
function evalSpot(s,u,dk,lvl){
  const c=CARD[u.card],hu={...u,k:dk};const moved=dk!==u.k;
  const foes=s.units.filter(e=>e.hp>0&&e.k&&e.o!==u.o);
  let best=0,second=0;
  for(const e of foes){if(!canHit(s,hu,e))continue;const a=attackScore(s,hu,dk,e,moved,lvl);if(a>best){second=best;best=a}else if(a>second)second=a}
  let sc=best+(has(u,'twin')?second*.8:0);
  {const st=structAt(s,dk);if(st==='ruins')sc+=.12;else if(st==='shrine'&&u.hp<c.hp)sc+=.25;else if(st==='tower'&&c.rg>1)sc+=.08}
  if(has(u,'sweep'))sc+=foes.filter(e=>dist(P(e.k),P(dk))===1).length*.15;
  if(has(u,'mend')){const hurt=s.units.some(o=>o.o===u.o&&o.id!==u.id&&o.hp>0&&o.k&&o.hp<CARD[o.card].hp&&dist(P(o.k),P(dk))===1);if(hurt)sc=Math.max(sc,.25)}
  if(!foes.length)return sc;
  let nd=1e9;for(const e of foes)nd=Math.min(nd,dist(P(e.k),P(dk)));
  if(best===0)sc-=c.rg>2?.14*Math.max(0,nd-c.rg)+.03*Math.abs(nd-c.rg):.16*nd;
  else if(c.rg>2&&nd===1)sc-=.15;
  const tt=topT(s,dk);
  sc+=.035*ground(s,dk)+(tt==='x'?.2:0)+(tt==='c'?.18:0)-(tt==='i'?.12:0)-(tt==='w'&&!has(u,'swim')?.12:0)-(tt==='l'&&!has(u,'lava')?1.5:0);
  const wThreat=lvl==='brutal'?.28:lvl==='hard'?.2:lvl==='normal'?.14:lvl==='easy'?.05:0;
  let threat=0;for(const e of foes){const ec=CARD[e.card];if(dist(P(e.k),P(dk))<=ec.mv+Math.max(1,ec.rg)){threat+=Math.min(expW(s,e,e.k,hu,dk,false),u.hp)*woundValue(u)}}
  sc-=wThreat*Math.min(threat,1.5);
  if(moved&&!has(u,'phase')&&!has(u,'steady')){const leave=foes.filter(e=>dist(P(e.k),P(u.k))===1&&dist(P(e.k),P(dk))>1).length;sc-=leave*.5*woundValue(u)*(1/Math.max(1,u.hp))*3}
  return sc;
}
function bestSpot(s,u,lvl){
  const opts=[u.k];if(!s.turn.attacking&&!s.turn.moved[u.id])opts.push(...Object.keys(moveOpts(s,u).dest));
  const scored=opts.map(k=>({k,sc:evalSpot(s,u,k,lvl)+(k===u.k?.01:0)})).sort((a,b)=>b.sc-a.sc);
  if(lvl==='beginner')return Math.random()<.5?scored[rnd(scored.length)]:scored[rnd(Math.min(8,scored.length))];
  if(lvl==='easy')return scored[rnd(Math.min(4,scored.length))];
  if(lvl==='normal'&&scored.length>1&&Math.random()<.35)return scored[1+rnd(Math.min(2,scored.length-1))];
  return scored[0];
}
function material(s,seat){let v=0;for(const u of s.units){if(u.hp<=0||!u.k)continue;const c=CARD[u.card];const val=c.p/c.f*(.35+.65*u.hp/c.hp);v+=u.o===seat?val:-val}return v}
function danger(s,seat){ // expected damage the enemy could do to us next, by value
  let d=0;const foes=s.units.filter(e=>e.hp>0&&e.k&&e.o!==seat);
  for(const u of s.units){if(u.hp<=0||!u.k||u.o!==seat)continue;let worst=0,sum=0;
    for(const e of foes){const ec=CARD[e.card];if(dist(P(e.k),P(u.k))>ec.mv+Math.max(1,ec.rg))continue;const {A,D}=diceAB(s,e,e.k,u,u.k,false);const ev=woundOdds(A,D,has(u,'blink')?1:0,has(e,'venom'),u.hp).ev;worst=Math.max(worst,ev);sum+=ev}
    d+=Math.min(u.hp,worst+.35*(sum-worst))*CARD[u.card].p/CARD[u.card].f/CARD[u.card].hp}
  return d;
}
function simulateCard(s0,seat,cid){ // play a card on a copy with expected dice, return how much better the position is
  const s=structuredClone(s0);s.turn={...s.turn,card:cid,moved:{},atk:{},attacking:false};
  const near=u=>Math.min(...s.units.filter(e=>e.hp>0&&e.k&&e.o!==seat).map(e=>dist(P(e.k),P(u.k))),99);
  const figs=()=>s.units.filter(u=>u.card===cid&&u.o===seat&&u.hp>0&&u.k);
  for(const u of figs().sort((a,b)=>near(a)-near(b))){const b=bestSpot(s,u,'brutal');if(b&&b.k!==u.k){u.k=b.k;s.turn.moved[u.id]=true}}
  for(let guard=0;guard<12;guard++){let best=null;
    for(const u of figs()){if(atkLeft(s,u)<=0)continue;const tg=targetsFor(s,u);for(const k in tg){if(tg[k]!=='atk')continue;const t=unitAt(s,k);const sc=attackScore(s,u,u.k,t,s.turn.moved[u.id],'brutal');if(!best||sc>best.sc)best={u,t,sc}}}
    if(!best)break;const {u,t}=best;const {A,D}=diceAB(s,u,u.k,t,t.k);const o=woundOdds(A,D,has(t,'blink')?1:0,has(u,'venom'),t.hp);
    s.turn.attacking=true;s.turn.atk[u.id]=(s.turn.atk[u.id]||0)+1;t.hp-=o.ev;if(o.kill>.5||t.hp<.4)t.hp=0}
  return material(s,seat)-material(s0,seat)-(danger(s,seat)-danger(s0,seat))*.55;
}
function botOrders(s,seat,lvl){
  const cards=cardsAlive(s,seat);if(!cards.length)return null;
  const pick=()=>cards[rnd(cards.length)];
  if(lvl==='beginner'||lvl==='easy')return {1:pick(),2:pick(),3:pick(),X:pick()};
  const val=cards.map(cid=>{let v=0;
    if(lvl==='brutal')v=simulateCard(s,seat,cid);else for(const u of s.units.filter(x=>x.card===cid&&x.o===seat&&x.hp>0&&x.k))v+=bestSpot(s,u,'hard').sc;
    return {cid,v:v*(lvl==='normal'?.7+Math.random()*.6:1)}}).sort((a,b)=>b.v-a.v);
  const a=val[0].cid,b=(val[1]||val[0]).cid,c=(val[2]||val[1]||val[0]).cid;
  const strong=val.length<2||val[0].v>1.6*Math.max(.01,val[1].v);
  return {1:a,2:strong?a:b,3:strong?b:(lvl==='normal'?a:c),X:pick()};
}
function botPickCard(s,seat,lvl){
  if(lvl==='brutal'){const cards=[...new Set(s.units.filter(u=>u.o===seat&&u.hp>0&&u.k).map(u=>u.card))];if(!cards.length)return null;
    let best=null,bv=-1e9;for(const cid of cards){const v=simulateCard(s,seat,cid);if(v>bv){bv=v;best=cid}}return best}
  const cards=[...new Set(s.units.filter(u=>u.o===seat&&u.hp>0&&u.k).map(u=>u.card))];if(!cards.length)return null;
  if(lvl==='beginner'||(lvl==='easy'&&Math.random()<.5))return cards[rnd(cards.length)];
  const val=cards.map(cid=>{let v=0;for(const u of s.units.filter(x=>x.card===cid&&x.o===seat&&x.hp>0&&x.k))v+=bestSpot(s,u,lvl==='brutal'?'brutal':'hard').sc;return {cid,v:v*(lvl==='normal'?.7+Math.random()*.6:1)}});
  val.sort((a,b)=>b.v-a.v);return val[0].cid;
}
const botDelay=()=>({slow:1100,normal:520,fast:140})[ui.botSpeed||'normal'];
async function botWait(m){let t=botDelay()*(m||1);while(t>0||ui.botPaused){await new Promise(r=>setTimeout(r,ui.botPaused?200:Math.min(t,200)));if(!ui.botPaused)t-=200;if(!S)return}}
async function botTurn(seat){
  const lvl=S.bots[seat];const code=S.code;const alive=()=>S&&S.code===code&&S.phase==='battle'&&S.turn.seat===seat;
  const cid=classic(S)?S.turn.card:botPickCard(S,seat,lvl);
  if(!cid){commit(s=>{log(s,seatName(s,seat)+' passes.');endTurn(s)});return}
  if(!classic(S))commit(s=>{s.turn.card=cid});await botWait(.8);
  const figs=()=>S.units.filter(u=>u.card===cid&&u.o===seat&&u.hp>0&&u.k);
  const nearFoe=u=>Math.min(...S.units.filter(e=>e.hp>0&&e.k&&e.o!==seat).map(e=>dist(P(e.k),P(u.k))),99);
  for(const u0 of figs().sort((a,b)=>nearFoe(a)-nearFoe(b))){
    if(!alive())return;const u=S.units.find(x=>x.id===u0.id);if(!u||u.hp<=0)continue;
    const b=bestSpot(S,u,lvl);
    if(b&&b.k!==u.k){ui.sel=u.id;draw();await botWait(.5);if(!alive())return;doMove(u.id,b.k);await waitPend();await botWait()}
  }
  if(lvl==='brutal'){
    for(let guard=0;guard<12;guard++){
      if(!alive())return;let best=null;
      for(const u of figs()){if(atkLeft(S,u)<=0)continue;const tg=targetsFor(S,u);
        for(const k in tg){const t=unitAt(S,k);if(!t)continue;const sc=tg[k]==='mend'?(t.hp<CARD[t.card].hp?.3+woundValue(t):0):attackScore(S,u,u.k,t,undefined,'brutal');if(sc>0&&(!best||sc>best.sc))best={u,k,sc}}}
      if(!best)break;ui.sel=best.u.id;draw();await botWait(.5);if(!alive())return;doAttack(best.u.id,best.k);await waitPend();await botWait(1.4);
    }
  }else
  for(const u0 of figs()){
    for(let n=0;n<2;n++){
      if(!alive())return;const u=S.units.find(x=>x.id===u0.id);if(!u||u.hp<=0||atkLeft(S,u)<=0)break;
      const tg=targetsFor(S,u);let bestK=null,bv=0;
      for(const k in tg){const t=unitAt(S,k);if(!t)continue;
        const v=tg[k]==='mend'?(t.hp<CARD[t.card].hp?.3+woundValue(t):0):lvl==='beginner'?Math.random():attackScore(S,u,u.k,t,undefined,lvl)+(lvl==='easy'?Math.random()*.3:0);
        if(v>bv){bv=v;bestK=k}}
      if(!bestK)break;ui.sel=u.id;draw();await botWait(.5);if(!alive())return;
      doAttack(u.id,bestK);await botWait(1.4);
    }
  }
  if(!alive())return;ui.sel=null;
  commit(s=>{log(s,seatName(s,seat)+' ends the turn of '+CARD[cid].n+'.');endTurn(s)});
}
let botBusy=false,botTimer=null;
function botActor(){
  if(!S||!LOCAL||!S.bots)return null;
  const all=S.seats.every((_,i)=>isBot(i));
  if(S.phase==='lobby'||S.phase==='map')return all?'auto':null;
  if(S.phase==='draft'){const x=draftSeat(S);return isBot(x)?x:null}
  if(S.phase==='deploy'){const r=S.deploy.ready||{};const x=deploySeats(S).find(i=>isBot(i)&&!r[i]);return x===undefined?null:x}
  if(S.phase==='battle'){if(classic(S)&&S.turn.stage==='orders'){const b=needOrders(S).find(i=>isBot(i));return b===undefined?null:b}const x=S.turn.seat;return isBot(x)?x:null}
  return null;
}
function botTick(){
  if(botBusy||botTimer||ui.botPaused)return;const a=botActor();if(a===null)return;
  botTimer=setTimeout(async()=>{botTimer=null;if(botActor()!==a)return botTick();botBusy=true;
    try{await botAct(a)}catch(e){if(S)console.error(e)}botBusy=false;if(S)botTick()},S.phase==='draft'?botDelay()*.6:botDelay());
}
async function botAct(a){
  syncR();
  if(a==='auto'){const L=['hills','lava','islands','frozen','swamp','castle','flat'];commit(s=>{const lk=L[rnd(L.length)];s.map=genMap(lk);s.struct=genStruct(lk,s.map);autoZones(s);log(s,'The bots roll out a random battlefield.');startDraft(s)});return}
  if(S.phase==='draft'){const id=botDraftPick(S,a,S.bots[a]);if(id)draftPick(id);else draftPass();return}
  if(S.phase==='deploy'){commit(s=>{botDeploy(s,a);setReady(s,a,true)});return}
  if(S.phase==='battle'&&classic(S)&&S.turn.stage==='orders'){const o=botOrders(S,a,S.bots[a]);commit(s=>submitOrders(s,a,o));return}
  if(S.phase==='battle')await botTurn(a);
}