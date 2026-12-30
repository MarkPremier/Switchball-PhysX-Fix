# Switchball PhysX mod

Brings the AGEIA PhysX card content of *Switchball* (2007) to **Switchball HD** on Steam, on any PC, without a PhysX card.

The 2007 game had four levels with flowing water that only players with a PhysX card ever saw. Switchball HD left them out. This mod converts those levels from your own 2007 copy, runs the water in HD and adds each level as a **PhysX** tile at the end of its world's menu.

> **This is an early version (0.9).** The water, the tank and its lever in Cave World 5 and the Metalball tearing cloth have been checked in the running game. The Cloud, Ice and Lava levels, the water cannons and the water wheels have mostly been checked in test programs so far. The same goes for what is new in 0.9.2: the realistic water, the two rows on the settings page, the 2007 ball and the loading pictures. Please [report](https://github.com/MarkPremier/Switchball-PhysX-Fix/issues) what you find.

## What it adds

- **Four bonus levels** with the 2007 layout: Ice World 6, Cave World 5, Cloud World 5 and Lava World 4. HD's own levels stay as they are, and the bonus levels do not count towards times, medals, awards or leaderboards.
- **Water**: tanks with a working lever, troughs, water cannons you can steer and fire, and water wheels that power things. The water pushes the ball.
- **The 2007 water sounds**, and the 2007 start of the Lava World music in its bonus level.
- **Cloth that tears in the middle** under the Metalball, with frayed edges, and a pattern that stays still on the cloth. This works in HD's own single player levels too.
- **Two rows on the game's settings page**: *PhysX Water* switches between a realistic look and the 2007 look, *Ball Physics* between HD's ball and the 2007 one. Both work at once, also in the middle of a level.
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
| PhysX Water | **Realistic** (default): clear water with reflections, foam where it breaks up, and spray. **2007**: the bright blue look of the original. |
| Ball Physics | **HD** (default). **2007**: the Marble and the Powerball are up to 11% heavier and have more grip, and in Sky, Ice and Cloud World the Marble keeps spinning longer. Lava World, the Airball and the Metalball are the same in both games. Races and co-op always use HD's ball. |

Best times made with the 2007 ball are kept on your computer but not sent to the online leaderboards.

More, optional. Make a text file `physx_water\settings.ini` in the game folder with lines such as `rip=0`. It is read when a level loads.

| Setting | Default | Meaning |
|---|---|---|
| `rip` | 1 | 0: the Metalball tears cloth as in stock HD |
| `pin` | 1 | 0: the cloth pattern slides, as in stock HD |
| `fray` | 1 | 0: large straight tears without frayed edges |
| `spray` | 1 | 0: no fine spray around fast water (realistic look only) |
| `tankSpeed` | 2.6 | how fast water leaves a tank |
| `tankRate` | 160 | drops per second from a tank |

More are in `dll/common.h`.

## Known limits

- HD has one ready-made loading picture per world. The Cave and Ice bonus levels have their own; Cloud and Lava still show the world's.
- The water is tuned to look and move like videos of the 2007 game, not measured on a PhysX card.

## How it works

`PhysXLoader64.dll` is replaced by a small DLL that passes everything on to the original (kept as `PhysXLoader64_original.dll`) and adds the following:

- **Water** (`dll/water.cpp`): software fluids of PhysX 2.8.4, the version that HD already ships. The mod finds the level's tanks, levers, cannons and wheels among the game's bodies, runs the emitters and drains, and hands the water's push to the ball itself, because software fluids do not move bodies.
- **Drawing** (`dll/render.cpp`, `dll/water.hlsl`): the drops are drawn into the game's Direct3D 12 frame as one smooth surface.
- **Bonus levels** (`dll/bonus.cpp`): the new tiles start a level under HD's own number for custom levels, so nothing is recorded.
- **Settings page and ball** (`dll/menu.cpp`, `dll/ball.h`): two more rows of the kind the page already has. The 2007 values are given to the live ball, and HD's own are put back exactly.
- **Cloth** (`dll/rip.h`, `dll/clothlook.cpp`), **sounds** (`dll/sound.cpp`) and **music** (`dll/music.cpp`).

`installer/Setup.cs` unpacks the 2007 data and converts the levels.

## Building

- `dll/build.cmd` needs Visual Studio with the Windows SDK, and the headers of the PhysX 2.8.4 SDK, which are not included. Set `SDK` to that SDK's folder (the one that contains `Physics`, `Foundation`, `Cooking` and `PhysXLoader`).
- `installer/build.cmd` needs only Windows. It puts the DLL and the loading pictures into the installer.
- `pictures/make.ps1` turns a screenshot into a loading picture for a bonus level.
- `swport.py` and `test/` are development tools. They expect the author's folders and extracted 2007 files.

## Credits

*Switchball* and *Switchball HD* are by Atomic Elbow. This is an unofficial fan project, not connected to Atomic Elbow, Sierra or NVIDIA. The code is under the [MIT License](LICENSE).
