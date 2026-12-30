# How the code is built up

This page tells how the code is built up. If you only want to know which file to open for a change, use [WHERE-TO-CHANGE.md](WHERE-TO-CHANGE.md). File names without a folder are in `LastGod/Source/LastGod`: headers in `Public`, the rest in `Private`.

## Two layers

```
  LGCore          plain C++17: std::string, std::vector, numbers. No Unreal header anywhere.
     ^            Decides: may this press chain, does this blow land, where does the camera want to be.
     |            Tested by the programs in Tests/, which need only a compiler.
  LastGod         the Unreal module. Asks LGCore, then plays the animation, moves the body, draws the button.
     ^
  LastGodEditor   editor-only helpers and commandlets for the build scripts.
```

The rule is simple: **a decision goes into `Public/LGCore`, its picture goes into the Unreal file of nearly the same name.** `LGCore/LGHammer.h` knows when the hammer hits and how hard. `LGHammerRuntime.cpp` swings it. Most pairs are named like this: `LGCore/LGTalk.h` and `LGTalkRuntime.cpp`, `LGCore/LGPeopleStop.h` and `LGPeopleStopRuntime.cpp`.

Why it is done this way: a phone build is slow to make and to try, a test program takes seconds. A rule that can be tested in seconds gets tested.

## From a thumb to a hit

1. `LGTouch` (phone) or Enhanced Input (keys and gamepad, built in code, so no input assets are needed) turns a press into an action name.
2. `ALGCharacter::OnAction` receives it. The test bots call the same function, so they play by the same rules as a player.
3. `ULGComboComponent` hands it to `LGCore::ComboMachine` (`LGCore/LGComboCore.h`), which knows the moves of `Content/Data/Moveset.csv`: how long each takes, what chains from it, when it can be broken off.
4. The machine calls back through `LGCore::ComboHost`: a move started, a chain sweeps from here to there, a slam reached the ground.
5. The component sweeps the world, hits `ALGEnemy`, asks for the hit-stop (`ULGHitStopSubsystem`), the effects (`ULGFXSubsystem`) and the sound (`ULGAudioSubsystem`). `ULGTetherComponent` draws the chains.

## Foes

- `ALGEnemy` (`LGEnemy.cpp`) is every foe's body and state machine. `LGFoes.cpp` holds the kinds.
- `LGCore/LGFoeBrain.h` with `LGFoeMind.cpp` are eleven rules of what a foe thinks. Each is one bit of the console variable `lg.FoeRules`, so each can be switched off alone.
- The first of them decides whose turn it is. A foe books the moment his blow will land in the `StrikeBook`, which `ULGAttackTokenSubsystem` keeps. If the moment is too close to another blow, he waits. `python3 try.py fight` shows it without the engine.
- `LGCore/LGTokenCore.h` is the older way: only a few foes hold a token, the others circle. It is there behind `lg.FoeAggro 0` and `1`. The game plays with 2.
- Bosses have a rules file and an Unreal file each: `LGVeyr`, `LGMardunFight`, `LGThornFight`. `LGCore/LGBossMoves.h` is what they share. The bosses of the later chapters are not here. Where a shared file still names one of them, `LGLaterOpen.h` answers with nothing.

## The story and the levels

- `ALGGameMode` (`LGGameMode.cpp`) runs the first part by hand-written stages.
- `ALGChapterDirector` (`LGChapter.cpp`) runs every later part from a JSON file, a list of beats: show a goal, run these actions, wait for this, go on. The format is written down at the top of `LGChapter.h`. **The JSON files are the story and are not here.**
- `ALGPuzzleActor` and its children (`LGPuzzle.cpp`, `LGPuzzleBook.cpp`) are what stands in the world and can be used.
- `ULGLookSubsystem` applies a look (light, fog, sky, exposure) from `Content/Data/Look*.json`.

## The camera

Three stages in this order: `ULGCameraRig` (where the camera wants to be), `ULGCameraGuard` (what stands in the way, in play and in scenes), `ALGCameraManager` (the final view, and the numbers the camera's tests read). The rules are in `LGCore/LGCamSteady.h`, `LGSceneLens.h`, `LGTwoShot.h` and `LGLensNear.h`. `LGCameraGuard.cpp` is the longest file of the project. Be patient with it.

## Phones

- `ULGPerfSubsystem` (`LGPerf.cpp`) measures the frame rate and the heat and gives up quality step by step. Rules: `LGCore/LGRules.h`, `LGPace.h`, `LGFightSize.h`.
- `Config/DefaultDeviceProfiles.ini` holds the settings of each tier and our rules that sort phones into tiers by their graphics chip and memory. Many of its comments are the reason why one chip gets one setting. `Tests/LGTierRulesTests.cpp` holds it in place.
- Unreal has phone rules of its own, and ours belong between them. The engine's are not in this repository: `python3 Tools/merge_phone_rules.py <engine folder>` writes the whole list to `Config/Android/AndroidDeviceProfiles.ini`, a file git ignores.
- `LGTouch.cpp`, `LGCore/LGControls.h` and `LGCore/LGMenuLayout.h` are the buttons and menus for thumbs.
- `LastGod_UPL.xml` is the Java side on Android, `Private/IOS/LGApple.mm` the iPhone side.

## Saving

`ULGSaveSubsystem` in `LGSave.cpp`: one slot for the story, one for the settings. `Tests/saves` has files in the byte layout of earlier builds. A change that would lose something from an old save fails there.

## What stands in for what is not here

| Not here | In its place | What happens |
| --- | --- | --- |
| The part that sells and checks purchases | `LGCore/LGShop.h` with fixed answers, `LGShopRuntimeOpen.cpp` | No store. Nothing can be bought, nothing counts as owned, Chapter One is open |
| The later chapters' own bosses and set pieces | `LGCore/LGLaterRules.h` and `LGLaterOpen.h`: empty answers, so that the shared code still builds | None of them appears |
| The check that a copy is genuine | `LGIntegrityRuntimeOpen.cpp` | The answer is always "unknown" |
| The rule for when the game asks for a rating | `LGReviewOpen.cpp` | Nobody is asked |
| The usage statistics service | An empty address in `LGCore/LGEvents.h` | Nothing is sent |
| Google Play Games and Game Center ids | Empty settings | The sign-in shows "Not available" |

These stand-ins were written for this repository from the headers.

## Tests

`python3 try.py` compiles `Private/LGCore/*.cpp` once and links it to each `Tests/LG*Tests.cpp`. Each of these is one program with its own `main`. There are two kinds of checks in them:

- **Rules played out.** Simulated players and foes, thousands of frames, and a check on the result.
- **Wiring read as text.** The program opens a `.cpp` file and looks for the line that calls the rule. This is crude. It is there because the engine cannot be started in a test that must take a second. When you rename something on the Unreal side, such a check may fail although nothing broke: change the check in the same pull request.

Inside the engine there are bots: `-devChapterBot=<folder>` plays a part to its end, `-devBot=<folder>` plays every move, `-devTouchBot=<folder>` plays with injected fingers. They need the levels, so they are for reading here. What does run here is the sandbox (`Plugins/Sandbox`): a grey floor, the hero and three foes, see [its page](../LastGod/Plugins/Sandbox/README.md). A part is started with the map option `?devChapter=<number>`.

## Words and habits you will meet

- **Part** and **chapter**: Book One's ten parts are told as three chapters and an epilogue, Book Two starts at part 11. `LGCore/LGBook.h` translates.
- **Metres and centimetres**: level data is in metres with x to the right, y up and z towards the camera. This comes from the game's first prototype, and comments call it "JS metres". Unreal wants centimetres. The conversion is in `LGTypes.h`.
- **`lg.` console variables**: nearly every change can be switched off with one, 0 plays as before.
- **Version numbers in comments** (1.0.34, r45): the release in which something came in or was mended.
