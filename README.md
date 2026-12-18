# Hexbound Legends for GameCube

The hex-terrain skirmish game, as a native GameCube program. Draft heroes and squads
from the shared roster, deploy them, place your secret order markers and battle across a
3D battlefield of hills, lava, ice, water and castle stone — against bots or friends on
the same GameCube.

Rebuild by Arial-Bold on GitHub. Hexbound Legends is by its original author; this port
uses the game's own rules, characters, battlefields and miniatures.

## On the SD card

Copy the `hexbound` folder from the build into your SD card's `apps` folder:

    apps/hexbound/default.dol
    apps/hexbound/opening.bnr
    apps/hexbound/hexbound.dat     (the battlefield textures and the 215 miniatures)

Start it from your Launcher. "Exit to Launcher" in the menu goes back.

## Controls

| Control | |
|---|---|
| Control Stick | Move the pointer (A clicks; hold A and move to drag the board or scroll the panel) |
| + Control Pad | Step the cursor hex by hex, or move through the panel |
| A | Select, move, attack, place; choose in the panel |
| B | Cancel / back |
| X | End your turn (in the editor: lower terrain) |
| Y | Switch between the board and the panel (opens and closes the panel on 4:3) |
| L / R | Turn the battlefield |
| C-Stick | Tilt and turn the battlefield; scroll the panel |
| Z | Zoom |
| START | Menu |

A USB or GameCube keyboard works for names and searching.

## What's in this version

- **Offline games** for 2 to 6 players: any mix of people (pass-and-play) and bots at
  five levels, every battlefield from the PC game or a random one, four board sizes,
  roll-your-own or automatic dice, fixed or rolled turn order, the battlefield editor,
  "Watch bots battle", and Continue (the game is saved to the SD card as you play).
- **Online play with the PC and Mac app** (and other GameCubes) on your network, using the
  app's own protocol:
  - *Host a game here*: this GameCube runs the app's game server (port 47800) and answers
    its room-code search (UDP 47801), so PC players just type the room code.
  - *Join with a room code*: finds a PC, Mac or GameCube hosting that room on the network.
  - *Join by the host's address*: for networks that block the search.
  Seats are taken with the app's leases, every move is shared whole with its revision,
  and armies deploy at the same time through the app's per-army records.
- **The rules and the bots** are the PC game's, translated to C function by function and
  checked against the original JavaScript (200 seeded bot games, about 88,000 game
  states, come out identical; every state reads and writes in the PC app's format).
- **The battlefield**, drawn by the GameCube's graphics chip:
  - real shadows: the figures, trees and structures are drawn from the sun into the
    picture memory, copied out as a softened texture and projected onto the ground
    (redrawn at 30 Hz while things move, with low-poly stand-ins for the figures);
  - water that ripples, done entirely by the graphics chip: a bump map of the PC game's
    waves, used as an indirect texture and scrolled by texture matrices, bends the water
    texture and breaks the sun's glint into sparkles; the shore foam flickers with it;
  - lava and crystals that glow and pulse; trees that sway;
  - S3TC-compressed (CMPR) terrain textures at 256x256 with mipmaps;
  - the PC game's own scenery, structures (walls, towers, ruins, shrines, bridges) and
    holiday decorations, from its models;
  - the PC game's sculpted miniatures (about 3,000 triangles each, from display lists),
    moving, dropping in, lunging, shaking and falling as on the PC, with its hit flashes,
    shot tracers, red or blue mist with the wounds dealt, and splashes;
  - every roll thrown as 3D dice (skull and shield dice, or a d20 in the seat's colour);
  - 480p and 16:9 (Settings);
  - the CPU and the graphics chip work side by side: the CPU builds the next frame while
    the chip draws this one (a draw-done interrupt puts each frame on screen);
  - a frame-rate counter (Settings > Frame rate) shows frames a second and the CPU's time
    a frame on real hardware.
- **Sound**: the PC game's music (menu, battle, victory, defeat) and every sound effect,
  rendered from its own synthesizer and played by the DSP; the songs stream from ARAM.
  Music and Sound effects volumes are in Settings.
- **Character portraits** in the draft, the roster and the card details.
- **The System look** of the other GameCube apps, reviewed with Better Design: a short
  main menu, the setup in its own form, one type and spacing scale, and soft scroll edges.

## Building

The GitHub build (`.github/workflows/build.yml`) builds `hexbound.dol` with the libogc2
Docker image, checks the rules against the original JavaScript, and uploads the SD card
folder. To build yourself:

    docker run --rm -v "$PWD:/src" -w /src ghcr.io/extremscorner/libogc2:latest make
    make package        # -> package/hexbound/

`dist/opening.bnr` comes from `python3 tools/make_banner.py`. `dist/hexbound.dat` is made
from the PC game's own code (its `js/` folder beside the project, and `npm install` in
`bake/`):

    node bake/bake_assets.js dist/hexbound.dat        # terrain textures, miniatures
    node bake/bake_audio.js /tmp                       # music and sound effects -> /tmp/snd.pack
    node bake/bake_extra.js dist/hexbound.dat /tmp/snd.pack   # scenery, structures, dice, portraits, sound

### Testing on a PC

`pc/` runs the same program on Linux with a software stand-in for the GameCube's graphics
chip, driven by a script, and saves screenshots:

    sh pc/mkinclude.sh /path/to/libogc2     # once: copies libogc2's headers
    make -f pc/Makefile
    HB_WIDE=1 ./pc/testhost pc/scripts/watch.txt     # -> pc/shots/*.ppm

### Checking crossplay

`verify/crossplay.js` is a PC player: the PC game's own rules, its client protocol, and the
app's real `server.js` and LAN finder (from the app's source). With the PC test build:

    node verify/crossplay.js pchost & HB_AUTOJOIN=XPLY ./pc/testhost pc/scripts/xplay_join.txt
    HB_AUTOHOST=1 ./pc/testhost pc/scripts/xplay_host.txt & node verify/crossplay.js gchost

Both print PASS when each side has taken a seat and drafted against the other.

### Checking the rules

    gcc -O2 -ffp-contract=off -Isource/rules -o replay verify/replay.c source/rules/*.c -lm
    node verify/ref.js 100 100 /tmp/r.json && ./replay /tmp/r.ev /tmp/c.out && node verify/compare.js /tmp/r.json /tmp/c.out

## Layout

    source/          the program: main.c, ui.c (screens and controls), game.c (the game
                     thread, actions, bots, saving), game_net.c (online play), board3d.c
                     (the 3D battlefield), dice3d.c, audio.c, assets.c (hexbound.dat),
                     and the System-look platform files
    source/rules/    the rules and bots in C, and the PC app's JSON format
    verify/          plays the same games through the JavaScript and the C and compares them
    bake/            builds hexbound.dat from the game's own three.js and sound code
    tools/           gen_data.py (the C tables), make_banner.py
    pc/              the PC test build

## Credits

- Controller button icons: SmashWiki, "Button icons (GCN)" by Toomai Glittershine, CC BY-SA 4.0 (see tools/buttons/CREDITS.txt).
