# Sandbox: play the fight without our art

Our levels, characters and animations are not in this repository. So this small plugin gives you a grey floor, a hero and three foes made of the engine's own boxes and balls. They are moved by the game's real code: the same combos, the same jump, the same foes waiting for their turn. The keys are the game's too. You change a number or a rule and see at once what it does.

![The hero has thrown one foe into the air, the other two lift their weapons](../../../docs/media/sandbox.jpg)

## What you need

- **Unreal Engine 5.8**, from the Epic Games Launcher. It is free to download and takes tens of gigabytes.
- **A C++ compiler.** Windows: Visual Studio with "Game development with C++". Mac: Xcode, opened once so that it finishes its setup.
- **This repository**, cloned with git.

We built and played it on a Mac with an Apple chip. It should work on Windows in the same way, but we have not tried that yet. If you try it there, please open an issue and say how it went, good or bad.

## Start it

1. Double-click `LastGod/LastGod.uproject`. Unreal says that some modules are missing and asks if it should build them. Say **Yes**. The first build takes several minutes, and for a while nothing seems to happen. The first start is slow too, because Unreal prepares its shaders.
2. The editor opens an empty black level. That is right: the floor and the fighters appear when you play.
3. Press **Play** (Alt+P) and click into the picture.

The Output Log says in red that Unreal failed to find a few files, for example `SM_FatherSword` and `SKM_Manny_Simple`. That is the art that is not in this repository. The sandbox does without it.

If the editor only says that the project could not be compiled, build it from a terminal. There you see the reason. On a Mac:

```sh
"/Users/Shared/Epic Games/UE_5.8/Engine/Build/BatchFiles/Mac/Build.sh" LastGodEditor Mac Development -project="$PWD/LastGod/LastGod.uproject"
```

On Windows, in PowerShell:

```powershell
& "C:\Program Files\Epic Games\UE_5.8\Engine\Build\BatchFiles\Build.bat" LastGodEditor Win64 Development -project="$PWD\LastGod\LastGod.uproject"
```

## The keys

| Key | What it does |
| --- | --- |
| W A S D, mouse | move, look |
| J or left mouse button | light blow |
| K or right mouse button | heavy blow |
| Space | jump, once more in the air |
| L, or a short tap on Shift | roll |
| Shift held | run |
| Q | guard; pressed just before a blow lands, it is a parry |
| E, F, R | pull with the chain, fire, fury |
| X | chains or hammer |
| Tab | lock on to a foe |

## What the words on the screen mean

- **move, next**: the move that plays now, how far it is, and what a light or a heavy press would play next.
- **WINDS UP, STRIKES, open**: what each foe does. The same as colours: amber means a blow is coming, red means it lands, green means he is open, blue means he is hit, violet means he is off his feet.
- **turn booked, HAS THE TURN**: foes do not all strike at once. Each one books the moment when his blow lands. This is `LGFoeBrain.h`, and it is worth reading.

## Change a number

1. Leave the game running. Open `LastGod/Content/Data/Moveset.csv` in a text editor.
2. Find the row `L1`, the first light blow. In the column `Damage`, make `12` a `60`.
3. Save. About a second later the round starts again, and the first blow hits five times as hard.

`Tuning.csv` works the same way (try `Air.jumpSpeed`), and so does `Plugins/Sandbox/Data/Sandbox.json`: which foes stand there, how many, how strong and how far away. If a file has a mistake, the screen says so. Mend it and save again. Before you send a change, put back what was only a try: `git checkout LastGod/Content/Data`.

Two limits: `Weapons.json` (the hammer) is read once, so start the editor again after a change. And after you change `Moveset.csv` or `Tuning.csv` for good, run `python3 try.py Core`.

## Change a rule

The rules are plain C++ in `LastGod/Source/LastGod/Private/LGCore` and `Public/LGCore`.

1. Change the rule. Run the tests for it, for example `python3 try.py FoeBrain`. They need no Unreal and are quick.
2. Close the editor, build again with the command above, and open it. A change in one `.cpp` file took us 21 seconds. A change in a header such as `LGFoeBrain.h` builds most of the game again.

A small one to begin with: in `LGFoeBrain.cpp` look for `ClearGap` and make its first three numbers `4.f`. The foes now leave four seconds between their blows, and the screen says so. (`python3 try.py FoeBrain` then tells you what that breaks. That is its job.) If a build fails, Unreal says that a module could not be found: mend the line it names and build again.

## Better bodies

Do you want to see a person and not boxes? In the editor open the Content Drawer, then **Add > Add Feature or Content Pack > Third Person**, and press Play again. The game finds Unreal's own mannequin by itself, and it walks and jumps. The blows have no animation here, so watch the ball over each head.

These files belong to Epic. Git ignores them here, so they do not end up in your change. Please leave it like that.

## Your own level

Make a new level with a floor and a **Player Start**, save it and press Play. The sandbox uses your level as it is. The foes stand in front of the Player Start.

## Does it still work?

This plays by itself for half a minute, without a window, and then tells you:

```sh
"/Users/Shared/Epic Games/UE_5.8/Engine/Binaries/Mac/UnrealEditor-Cmd" "$PWD/LastGod/LastGod.uproject" -game -nullrhi -RenderOffscreen -nosound -unattended -stdout -SandboxCheck | grep "SANDBOX CHECK"
```

The last line is `SANDBOX CHECK PASSED`, or it says what failed. With `-SandboxPictures=/some/folder` and without `-nullrhi` it also saves pictures. They are good to have in a pull request.

## What it is not

- It is not the game. No story, no bosses' stages, no menus, no sound, no effects.
- `Raider`, `Hunter`, `Shieldbearer`, `Warden`, `Drowned` and `Thornling` fight here as they should. The bosses stand and fight too, but much of what they do belongs to their own levels, so expect odd things.
- It is never part of a build for a phone or a computer. The plugin is switched on for the editor only, and its build file stops any other build.
- No rule lives in this folder. It only puts people on a floor and shows what the rules do. New rules belong in `LGCore`, where the tests can reach them.
