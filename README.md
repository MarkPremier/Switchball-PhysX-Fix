# Switchball PhysX mod

Brings the AGEIA PhysX card content of *Switchball* (2007) to **Switchball HD** on Steam, on any PC, without a PhysX card.

The 2007 game had four levels with flowing water that only players with a PhysX card ever saw. Switchball HD left them out. This mod converts those levels from your own 2007 copy, runs the water in HD and adds each level as a **PhysX** tile at the end of its world's menu.

> **This is an early version (0.9).** The water, the tank and its lever in Cave World 5, the water cannons in Ice World 6, Cave World 5, Cloud World 5 and Lava World 4, and the Metalball tearing cloth have been played in the running game. The levels have not all been played from start to finish with this version, and the 2007 ball has mostly been checked in test programs. Please [report](https://github.com/MarkPremier/Switchball-PhysX-Fix/issues) what you find.

## What it adds

- **Four bonus levels** with the 2007 layout: Ice World 6, Cave World 5, Cloud World 5 and Lava World 4. HD's own levels stay as they are, and the bonus levels do not count towards times, medals, awards or leaderboards.
- **Water**: tanks with a working lever, troughs, water cannons you can steer and fire, and water wheels that power things. The water pushes the ball, a cannon's jet knocks crates away, and walls, fences, crates and other objects stop it.
- **The blue 2007 glass** on the water cannons, water tanks and glass tubes of these levels, which bends what is behind it.
- **The 2007 water sounds**, and the 2007 start of the Lava World music in its bonus level.
- **Cloth that tears in the middle** under the Metalball, with frayed edges, and a pattern that stays still on the cloth. This works in HD's own single player levels too.
- **Steadier shadows and smooth ropes**, in HD's own levels too: far shadows no longer pop in and out, and ropes are round and bend instead of being made of straight rods. Only the picture changes.
- **Three rows on the game's settings page**: *PhysX Water* switches between a realistic look and the 2007 look, *PhysX Cloth* between realistic tears and the 2007 way, *Ball Physics* between HD's ball and the 2007 one. All work at once, also in the middle of a level.
- **Open all worlds**: an optional button that unlocks all 30 single player levels. It can be undone.

## You need

1. **Switchball HD** on Steam, for Windows.
2. **A 2007 copy of Switchball**: the CD version, or the free demo from June 2007, which contains the four levels as well. Only its data file `switchball.batch` is read. The 2007 game does not have to start, and it often won't on a modern PC.

No game files are included here. That is why the second item is needed.

## Install

1. Install the 2007 game or its demo.
2. Download the zip from [Releases](https://github.com/MarkPremier/Switchball-PhysX-Fix/releases) and extract it.
3. Close Switchball HD and start `SwitchballPhysXSetup.exe`. It looks for both games by itself; use **Browse...** if it finds the wrong one or none.
4. Press **Install**. It takes a few seconds.
5. In the game, choose Single Player and the Ice, Cave, Cloud or Lava world. The **PhysX** tile is the last one in the row.

The program is not signed, so Windows may warn about it ("More info" > "Run anyway"). You can also [build it yourself](#building).

**Playing online:** the cloth change also affects HD's own levels. Put Steam in offline mode, or press **Remove**, before you play for the leaderboards.

## Remove

Start `SwitchballPhysXSetup.exe` again and press **Remove**. It puts back the original of every file it changed. If you used **Open all worlds** and want your own progress back, press **Close them again** and open Single Player in the game once before you remove the mod.

After a game update, or after Steam's "Verify integrity of game files", press **Install** again.

## If something is wrong

| Problem | Try |
|---|---|
| "Close Switchball HD first" | The game is still running; check the system tray and Task Manager. |
| "already holds an earlier version of this mod" | Remove that version first. Or use Steam: Properties > Installed Files > Verify, then install again. |
| No PhysX tile | Press **Install** again; an update may have replaced the menus. |
| The tile is there but does nothing, or there is no water | Look at `physx_water\log.txt` in the game folder. A line saying that `switchball.exe` is different means that the game was updated and the mod has to be adapted. |
| No water sounds | They are decoded with Microsoft Edge or Chrome while installing. Without either, the water is silent. |

When you report a problem, attach `physx_water\log.txt`. It is written again at every start of the game, so copy it before you restart.

The mod was made for one build of Switchball HD (build 534, `switchball.exe` SHA-256 `41ecfee8...93a422b2`). With another build the installer asks first, and the parts that no longer fit switch themselves off.

## Settings

In the game, on its own settings page:

| Row | Choices |
|---|---|
| PhysX Water | **Realistic** (default): clear water with reflections, foam where it breaks up, and spray. **2007**: drawn the way the original did it, with its own two pictures: crinkled, nearly clear water that turns bright blue where it piles up. Both move and push the same, so every puzzle plays the same. |
| PhysX Cloth | **Realistic** (default): the Metalball rips a hanging cloth open in the middle, with frayed edges. **2007**: the ball drops through and the cloth stays up with small, straight-edged rips, as in videos of the original with its PhysX effects. |
| Ball Physics | **HD** (default). **2007**: the Marble and the Powerball are up to 11% heavier and have more grip, and in Sky, Ice and Cloud World the Marble keeps spinning longer. Lava World, the Airball and the Metalball are the same in both games. Races and co-op always use HD's ball. |

Best times made with the 2007 ball are kept on your computer but not sent to the online leaderboards.

More, optional. Make a text file `physx_water\settings.ini` in the game folder with lines such as `rip=0`. It is read when a level loads.

| Setting | Default | Meaning |
|---|---|---|
| `rip` | 1 | 0: the Metalball tears cloth as in stock HD, also with *Realistic* |
| `pin` | 1 | 0: the cloth pattern slides, as in stock HD |
| `fray` | 1 | 0: large straight tears without frayed edges |
| `spray` | 1 | 0: no fine spray around fast water (realistic look only) |
| `cannonView` | 1 | camera while you man a water cannon. 1: from above and behind, as in 2007, 0: HD's, low behind the barrel |
| `globe` | 2 | the blue glass in the PhysX levels: the water cannon's bowl, the dome on every water tank and the glass tubes. All of it fades into the distance like the rest of the level. 1: blue and bending what is behind it, as in 2007, with a smooth round outline, 2: the same with the 2007 models' own slightly angular outline, 0: HD's clear glass with its pale outline. Read when the game starts |
| `size07`, `bend07`, `blue07` | 0.13, 0.03, 0.55 | the 2007 water look: size of a drop, how far it bends the picture behind it, how blue it is |
| `puddle` | 0 | 1: cannon water lying thinly on a floor is drawn as one joined, smoother sheet |
| `jetLow` | 0.15 | how much lower the jet of Cloud World 5's fixed cannon leaves the barrel, so that the large crate stops it instead of letting it over the top; it still reaches the rails at the same height. The barrel tips down with it, so that the water leaves from its middle. 0: as in the level file |
| `cannonMouse` | 0.3 | how far a water cannon turns with the mouse. 1: as far as HD's normal cannon |
| `cannonLife` | 10 | the longest a drop from a cannon can last, in seconds |
| `cannonRest` | 1.5 | cannon water slower than this has landed and starts to seep away. 0: it stays, which slows Cave World 5 down |
| `cannonSeep` | 6 | how long, in seconds, landed cannon water takes to seep away. It gets shorter by itself while someone sprays without a pause |
| `cannonFric` | 0.005 | how much the ground brakes cannon water. Lower: it slides off the platform before it can seep away |
| `cannonBounce` | 0.25 | how much the cannon's water bounces off walls and floors. 0: a jet straight against a wall slips away along its foot and seems to vanish |
| `cannonSplash` | 1.4 | spray thrown up where the jet hits a wall or floor. 0: none |
| `cannonWall` | 1 | PhysX sometimes lets water straight through a wall, a floor, the ball or a crate. 1: the mod notices, stops it there and says so in the log. 0: off |
| `objects` | 1 | 1: every object in the level stops water, from walls, kerbs, fences and lamps to crates and barrels, and loose ones get pushed; 0: only what the 2007 level files marked. Read when a level starts |
| `cannonWood` | 1 | 1: wooden posts, logs and boards within reach of a cannon you can aim stop water, 0: most of them let it through, as in the 2007 level files. Read when a level starts |
| `cannonRamp` | 1 | 1: a wooden ramp that a cannon fills (Lava World 4) takes the jet in and carries the water to its end without spraying it back out, 0: off |
| `rampSpeed` | 2.2 | How fast the water runs along that ramp |
| `plankSplash` | 1.6 | how far the water spreads on the planks at the end of the Cave World 5 trough. 0: it falls straight through the gaps |
| `plankHold` | 0.45 | share of that water that runs across the gaps between the planks instead of dripping through |
| `cannonPush` | 0.7 | how hard the cannon's jet pushes crates |
| `cannonHatch` | 1 | 1: the ball sits in the cannon's hatch, out of the water's way, 0: HD's place in front of the barrel, where it breaks up the jet |
| `rope` | 1 | ropes drawn round and bent, in every level. 0: as in stock HD, straight six-sided rods |
| `shadows` | 2 | shadows of objects far towards the sun no longer pop in and out. 2: in every level, 1: only in the PhysX levels, 0: as in stock HD |
| `tankSpeed` | 2.6 | how fast water leaves a tank |
| `tankRate` | 160 | drops per second from a tank |

More are in `dll/common.h`.

## Known limits

- HD has one ready-made loading picture per world. The bonus levels have their own, and their loading screen says *PhysX Level*, in English whatever the game's language.
- The water is tuned to look and move like videos of the 2007 game, not measured on a PhysX card.

## How it works

`PhysXLoader64.dll` is replaced by a small DLL that passes everything on to the original (kept as `PhysXLoader64_original.dll`) and adds the following:

- **Water** (`dll/water.cpp`): software fluids of PhysX 2.8.4, the version that HD already ships. The mod finds the level's tanks, levers, cannons and wheels among the game's bodies, runs the emitters and drains, and hands the water's push to the ball itself, because software fluids do not move bodies.
- **Drawing** (`dll/render.cpp`, `dll/water.hlsl`): the drops are drawn into the game's Direct3D 12 frame as one smooth surface. The 2007 look follows that game's `fluid.fx` and `distort.fx` instead: each drop is a small crinkled picture that only adds to how far the scene behind it is bent, and one step over the whole picture does the bending and the blue. Its two pictures are unpacked from your own 2007 game.
- **Bonus levels** (`dll/bonus.cpp`): the new tiles start a level under HD's own number for custom levels, so nothing is recorded. For testing, a line such as `cloudworld5 5` in `physx_water\start.txt` starts that level at its savegate 5; without that file every level starts at its beginning.
- **Settings page and ball** (`dll/menu.cpp`, `dll/ball.h`): three more rows of the kind the page already has. The 2007 values are given to the live ball, and HD's own are put back exactly.
- **Water cannons** (`dll/water.cpp`): HD looks up the cannon's stand under the normal cannon's name, does not find it and leaves out the hinge that turns it left and right; here it finds it. Fire is held, not tapped. HD also holds the ball right in front of the nozzle, which breaks the jet into a wide spray; here the ball sits in the hatch and the jet stays narrow. In the game PhysX sometimes stops colliding cannon water with the level in one block of space, and the water then falls through walls and floors there. The mod notices drops that pass through something solid and stops them itself in that block.
- **The cannon's bowl** (`dll/bulb.cpp`, `dll/water.hlsl`): HD compiles its shaders from text at start. Its two glass shaders are made to skip the bowls of the PhysX levels' water cannons, and the mod draws those itself: one skin that bends and tints the picture behind it. The bowl, the domes on the water tanks and the glass tubes of Cloud 5 and Ice 6 all use the 2007 shaders' own formula and numbers (`glass.fx`, `distort.fx`). 2007 worked out the view direction as if every glass stood at the level's origin, which gives the bowl its look: most of it shows what is well beside the cannon, and the picture turns over towards the rim. Only the glass and sun colours are measured from recordings, as the files do not hold them. The tubes stand 0.005 aside in the PhysX levels, because the regular Cloud 5 has 20 tubes in the same places and those must keep HD's glass. All of it, like the water, are faded with HD's own fog formula and sky picture. All other glass stays as HD has it.
- **Ropes** (`dll/rope.cpp`): HD draws a rope as up to eight straight rods, so it has corners and its twist breaks at every joint. Here each rope is one round tube that bends through the same parts. Only the picture changes, not how ropes move.
- **Shadows** (`dll/shadow.cpp`): HD's shadow camera starts only 20 units from the ball, so in wide levels whole shadows appear and vanish as you move. Here it starts 100 units away, in every level.
- **Cloth** (`dll/rip.h`, `dll/clothlook.cpp`), **sounds** (`dll/sound.cpp`) and **music** (`dll/music.cpp`).

`installer/Setup.cs` unpacks the 2007 data and converts the levels.

## Building

- `dll/build.cmd` needs Visual Studio with the Windows SDK, and the headers of the PhysX 2.8.4 SDK, which are not included. Set `SDK` to that SDK's folder (the one that contains `Physics`, `Foundation`, `Cooking` and `PhysXLoader`).
- `installer/build.cmd` needs only Windows. It puts the DLL and the loading pictures into the installer.
- `pictures/make.ps1` turns a screenshot into a loading picture for a bonus level.
- `swport.py` and `test/` are development tools. They expect the author's folders and extracted 2007 files.

## Credits

*Switchball* and *Switchball HD* are by Atomic Elbow. This is an unofficial fan project, not connected to Atomic Elbow, Sierra or NVIDIA. The code is under the [MIT License](LICENSE).
