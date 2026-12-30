# I want to change X. Which file?

Find your line, open the file, change it, run the test in the last column. `python3 try.py FoeBrain` runs `Tests/LGFoeBrainTests.cpp`, and so on. (Windows: `py try.py FoeBrain`.)

Three short names are used in the tables:

- **Rules/** is `LastGod/Source/LastGod/Public/LGCore/`. If a header there only names a function, its body is in the `.cpp` of the same name in `LastGod/Source/LastGod/Private/LGCore/`.
- **Unreal/** is `LastGod/Source/LastGod/Private/`
- **Data/** is `LastGod/Content/Data/`

"Sandbox" in the last column means: there is no test for the feel of it. Look at it in the [Unreal sandbox](../LastGod/Plugins/Sandbox/README.md). `Moveset.csv` and `Tuning.csv` are read again when you save them while you play.

## The hero

| I want to change | Go to | Try it with |
| --- | --- | --- |
| How long a blow takes, how hard it hits, what follows it | `Data/Moveset.csv`, one row for each move. `L1` is the first light blow, `H1` the first heavy one. `Startup`, `Active` and `Recovery` are seconds, `NextL` and `NextH` are what follows | `Core`, sandbox |
| How long the picture stands still when a blow lands | `Data/Moveset.csv`, column `HitStop` | sandbox |
| How early a press is accepted, what may be broken off | `Rules/LGComboCore.h` | `Core` |
| Jump, gravity, gliding | `Data/Tuning.csv`, the `Air.` rows. The rules: `Rules/LGAirCore.h` | `Core`, sandbox |
| Roll, side-step, guard, parry, stamina, the fury meter | `Data/Tuning.csv`, the rows `Dodge.`, `Sidestep.`, `Guard.`, `Stamina.`, `Fury.` | `Core`, sandbox |
| Falling: from which height it hurts, from which it kills | `Rules/LGFall.h` | `Fall` |
| The hammer | `Rules/LGHammer.h`, played in `Unreal/LGHammerRuntime.cpp` | `Hammer` |
| Keys and gamepad | `Unreal/LGCharacter.cpp`, the function `BuildInput`. The list of all keys: `Data/InputMapping.md` | sandbox |
| Auto-run and auto-attack | `Rules/LGAutoplay.h` | `Autoplay` |

## The foes

| I want to change | Go to | Try it with |
| --- | --- | --- |
| Whose turn it is to strike, and how long the pauses are | `Rules/LGFoeBrain.h` (`StrikeBook`, `ClearGap`, `GroupCap`) | `fight`, `FoeBrain`, `FoeFight` |
| How long a foe shows that he will strike, how long he stands open afterwards | `Rules/LGFoeBrain.h` (`TellFloor`, `RestFloor`) | `fight`, `FoeBrain` |
| That they answer when you always do the same | `Rules/LGFoeBrain.h` (`HabitBook`) | `FoeBrain` |
| What Story, Warrior and Godslayer change | `Rules/LGDifficulty.h` | `Difficulty`, `Gameplay` |
| The strings of blows with the hammer | `Rules/LGFoeStrings.h` | `FoeStrings` |
| How much a foe takes before he staggers | `Rules/LGPoise.h` | `Core` |
| What sprays when a blow lands | `Rules/LGBlood.h` | `Blood` |
| How a beaten foe leaves the field | `Rules/LGFoeFinish.h` | `FoeFinish` |
| Foes and ledges, foes and chasms | `Rules/LGFoeLedge.h`, `Rules/LGFoeFall.h`, `Rules/LGPit.h` | `FoeLedge`, `FoeFall`, `Pit` |
| Which foes stand in the sandbox | `LastGod/Plugins/Sandbox/Data/Sandbox.json` | sandbox |

## The bosses

| I want to change | Go to | Try it with |
| --- | --- | --- |
| What all bosses share: moves by phase, power moves | `Rules/LGBossMoves.h` | `BossMoves` |
| Veyr | `Rules/LGVeyr.h`. How he falls: `Rules/LGHammer.h` | `Gameplay`, `Hammer` |
| Mardun, on the ice | `Rules/LGMardunFight.h` | `MardunFight` |
| The Thornwarden | `Rules/LGThornFight.h` | `ThornFight` |

The bosses of the later chapters are not in this repository.

## The camera

| I want to change | Go to | Try it with |
| --- | --- | --- |
| That it keeps still while he walks | `Rules/LGCamSteady.h` | `CamSteady` |
| How far away it is | `LastGod/Source/LastGod/Public/LGCameraRig.h` (`ExploreDistance`, `CombatDistance`, `SprintDistance`) | sandbox |
| Looking around with the EYE button | `Rules/LGFreeLook.h` | `Eye` |
| What a scene's camera must show | `Rules/LGSceneLens.h`, `Rules/LGTwoShot.h` | `SceneLens`, `TwoShot` |

## The phone

| I want to change | Go to | Try it with |
| --- | --- | --- |
| The touch buttons: place, size, who gets the finger | `Rules/LGControls.h`, drawn by `Unreal/LGTouch.cpp` | `Controls`, `Customize` |
| When an iPhone taps back in your hand | `Rules/LGHaptics.h` | `Haptics` |
| Which phone gets which settings | `LastGod/Config/DefaultDeviceProfiles.ini` | `TierRules`, `WeakPhones` |
| What gives way when a phone gets hot or slow | `Rules/LGPace.h`, `Rules/LGFrameBudget.h`, used by `Unreal/LGPerf.cpp` | `Pace`, `FrameBudget` |
| How long a scene's skip button is held | `Rules/LGSkipHold.h` | `SkipHold` |

## Words, light, saving

| I want to change | Go to | Try it with |
| --- | --- | --- |
| Hints and tips | `Rules/LGGuides.h` | `Guides` |
| Goals and prompts in Hindi | `Rules/LGScreenHindi.h` | no test yet: [task 6](FIRST-ISSUES.md#6-tests-for-the-words-on-the-screen-in-hindi) |
| Light, fog and colours of a place | `Data/Look.json` and its brothers `Data/Look_*.json`, applied by `Unreal/LGLookSubsystem.cpp` | `python3 try.py --python` says when one can no longer be read |
| What a defeat costs and where he stands up again | `Rules/LGDeath.h` | `Death` |
| The quiet help after some defeats | `Rules/LGHelp.h` | `Help` |
| What is saved | `Unreal/LGSave.cpp`. Old save files to test with: `Tests/saves` | `Core` |

## The example, the tests and the tools

| I want to change | Go to |
| --- | --- |
| The five foes in the terminal | `Examples/FiveFoes.cpp` |
| The presses and moves in the terminal | `Examples/Combo.cpp` |
| How the tests are built and run | `try.py` |
| What runs on GitHub for each pull request | `.github/workflows/tests.yml` |
| What may be in this repository at all | `Tools/check_public_tree.py` |

Not in the list? Two ways to find it:

```sh
git grep -n "glide" -- LastGod/Source     # a word from the game
python3 try.py --list                     # the tests, named after what they test
```

Or ask in the [Discussions](https://github.com/hookstep/the-last-god/discussions). If you had to ask, the line is missing here, and adding it is a good first pull request.
