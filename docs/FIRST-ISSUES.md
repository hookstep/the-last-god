# Twelve first tasks

Each of these is real work that the project needs, and each can be finished with what is in this repository. You do not need our art, and only the last one needs Unreal Engine.

How it goes: find the task's [issue](https://github.com/hookstep/the-last-god/issues?q=is%3Aissue+is%3Aopen+label%3A%22good+first+issue%22), write "I take this", and follow [CONTRIBUTING.md](../CONTRIBUTING.md#from-the-fork-to-the-merged-change). If you have never changed anything here, do [the ten-minute change](../CONTRIBUTING.md#your-first-change-in-ten-minutes) first. Every new source file begins with the four licence lines that its neighbours have. The times are a guess for somebody who sees the code for the first time. Take as long as you like.

| | Task | Difficulty | Time | You need |
| --- | --- | --- | --- | --- |
| 1 | [A start page in Hindi](#1-a-start-page-in-hindi) | easy, no code | 2 hours | Hindi |
| 2 | [Files that lean on headers they do not include](#2-files-that-lean-on-headers-they-do-not-include) | easy | 30 minutes | C++ |
| 3 | [Tests for the speed streaks](#3-tests-for-the-speed-streaks) | easy | 1 hour | C++ |
| 4 | [Tests for "go on where you stopped"](#4-tests-for-go-on-where-you-stopped) | easy | 1 hour | C++ |
| 5 | [Comments that point to nowhere](#5-comments-that-point-to-nowhere) | easy, many can take it | 30 minutes for each file | reading C++ |
| 6 | [Tests for the words on the screen in Hindi](#6-tests-for-the-words-on-the-screen-in-hindi) | medium | 2 hours | C++, reading Hindi |
| 7 | [The move table and its C++ struct can drift apart](#7-the-move-table-and-its-c-struct-can-drift-apart) | medium | 2 hours | Python |
| 8 | [Tests for the invisible walls](#8-tests-for-the-invisible-walls) | medium | 3 hours | C++, a little geometry |
| 9 | [An archer among the five foes](#9-an-archer-among-the-five-foes) | medium | 3 hours | C++ |
| 10 | [One header for what every test repeats](#10-one-header-for-what-every-test-repeats) | medium | 3 hours | C++ |
| 11 | [Make it run on Windows, and keep it running](#11-make-it-run-on-windows-and-keep-it-running) | medium | half a day | a Windows computer |
| 12 | [Choose the difficulty in the sandbox](#12-choose-the-difficulty-in-the-sandbox) | medium | half a day | Unreal Engine 5.8 |

In the tasks, `Rules/` stands for `LastGod/Source/LastGod/Public/LGCore/`.

## 1. A start page in Hindi

**Goal.** Somebody who reads Hindi more easily than English opens the project and knows in two minutes what it is and how to run it.

**File.** A new one: `docs/README.hi.md`.

**What to do.** Say in Hindi what [README.md](../README.md) says in its three doors: look, run without Unreal, open in Unreal. Leave commands, file names and words like *pull request* in English, as everybody does when they talk. Write it as you would explain it to a friend, not word for word. Then add a line under the buttons at the top of `README.md` that leads there.

**Done when** `python3 Tools/check_public_tree.py` finds every link, and you have followed your own page from the first command to the five foes.

## 2. Files that lean on headers they do not include

**Goal.** Every rule file includes what it uses. Today these compile because another header happens to bring it along. With the next compiler that may stop.

**Files.** All in `LastGod/Source/LastGod/`.

| File | Uses | Needs |
| --- | --- | --- |
| `Public/LGCore/LGControls.h` | `std::pair` | `<utility>` |
| `Public/LGCore/LGLamp.h` | `std::sqrt` | `<cmath>` |
| `Public/LGCore/LGMoveTable.h` | `std::string` | `<string>` |
| `Private/LGCore/LGControls.cpp` | `std::strtof` | `<cstdlib>` |
| `Private/LGCore/LGFace.cpp` | `std::move` | `<utility>` |
| `Private/LGCore/LGFlow.cpp` | `std::max` | `<algorithm>` |
| `Private/LGCore/LGPuzzleCore.cpp` | `std::sqrt` | `<cmath>` |
| `Private/LGCore/LGTalk.cpp` | `std::initializer_list` | `<initializer_list>` |

**How to test.** `python3 try.py` still passes. If you have a second compiler: `CXX=g++ python3 try.py Core`.

**Done when** each of them includes what it uses. If you find one more, add it.

## 3. Tests for the speed streaks

**Goal.** When a chapter opens, streaks of light rush over the screen. How strong they are at each moment is one small function, and it has no test here.

**Files.** Read `Rules/LGWarp.h` (30 lines) and `LastGod/Source/LastGod/Private/LGCore/LGWarp.cpp`. Write `Tests/LGWarpTests.cpp`. [`Tests/LGRaidGraceTests.cpp`](../Tests/LGRaidGraceTests.cpp) is a short test to copy the form from.

**What to check.** Nothing shows before the start, and nothing once it has faded, `RampOut` seconds after `Until`. Every value stays between 0 and 1. The speed only rises until the shot ends. When a timed shot and the loading screen's hold run together, the stronger one wins.

**How to test.** `python3 try.py Warp`. It finds your new file by its name.

**Done when** it passes, and it fails after you break something in `LGWarp.cpp` on purpose. Try that, then put it back.

## 4. Tests for "go on where you stopped"

**Goal.** A saved game knows the name of a checkpoint. Three small functions turn that name into a place in the story. If they are wrong, somebody loses an evening of play.

**Files.** Read `Rules/LGResume.h` and `LastGod/Source/LastGod/Private/LGCore/LGResume.cpp`. Write `Tests/LGResumeTests.cpp`. The comment on top of the header is your list.

**What to check.** `StartBeat`: a known name, no name, a name that is not in the list any more, an empty list. `PlaceBeat`: the beat's own checkpoint, else the last one before it, else -1. Numbers outside the list must not crash. `Writes`: its own name, the name in `SaveAs`, or nothing.

**How to test.** `python3 try.py Resume`

**Done when** every sentence of the comment has a check.

## 5. Comments that point to nowhere

**Goal.** Some comments name a script, a test or a document of the full project that is not here. That confuses everybody who follows them.

**Files.** This lists them:

```sh
python3 Tools/check_public_tree.py --missing
```

**What to do.** Pick **one** source file. Read the comment, understand it, and say the same without the missing file, or drop the pointer. Keep the reason that the comment gives: it is the useful part. Do not touch code.

**How to test.** `python3 try.py` still passes (some tests read our source files as text), and `git diff` shows comments only.

**Done when** your file is gone from the list. One file for each pull request, please. Name the file when you take it, so that two people do not do the same.

## 6. Tests for the words on the screen in Hindi

**Goal.** The game can show its goals and prompts in Hindi. The rule that puts the right button's name behind the Hindi words has no test here.

**Files.** Read `Rules/LGScreenHindi.h`. Write `Tests/LGScreenHindiTests.cpp`. The class starts empty: fill it with words of your own by `Add("Open the door · E", "दरवाज़ा खोलो")`.

**What to check.** The button at the end of the line, for a player with keys and for a player on a phone (there `E` has another name). A line with a number that changes each second: the file says `{left}`, the game says `34`. A goal of two lines where only one has Hindi words: it stays in English as a whole. A text without Hindi words: `Find` says `false`.

**How to test.** `python3 try.py ScreenHindi`

**Done when** each rule in the comment on top of the header has a check.

## 7. The move table and its C++ struct can drift apart

**Goal.** `LGMoveRow.h` has one field for each column of `Moveset.csv`. Unreal matches them by name. If somebody adds a column to one of them only, a number is lost without a word.

**Files.** Read `LastGod/Source/LastGod/Public/LGMoveRow.h` and the first line of `LastGod/Content/Data/Moveset.csv`. Write `Tests/move_row_test.py`.

**What to do.** Read the names of all `UPROPERTY` fields and the names of all columns. Behind the first column (`Name`, the row's own name) both lists must be the same, in the same order. Print what differs and return 1, or return 0.

**How to test.** `python3 try.py --python` runs every file in `Tests/` that ends in `_test.py`.

**Done when** it passes, and it fails when you take out one column or one field.

## 8. Tests for the invisible walls

**Goal.** The play area is made of polygons that overlap. The walls follow the edge of all of them together. The rule for that is plain geometry in one header, without a test here.

**Files.** Read `Rules/LGPlayWalls.h` (70 lines). Write `Tests/LGPlayWallsTests.cpp`.

**What to check.** One square of 4 by 4 metres has 16 metres of wall. Two squares that overlap have no wall inside the other one. An edge is cut where the other area's edge crosses it. Nothing changes when the corners are listed the other way round.

**How to test.** `python3 try.py PlayWalls`

**Done when** it passes, and it fails after you take the condition with `InsideAny` out of `Lay()`. Put it back afterwards.

## 9. An archer among the five foes

**Goal.** `python3 try.py fight` shows five foes with axes. The rule also knows foes who shoot, and treats them differently. Nobody can see that yet.

**Files.** `Examples/FiveFoes.cpp`. In `Rules/LGFoeBrain.h` look at `bShooter` in `StrikeBook::Entry`, at the third number of `ClearGap`, and at `ContactAfter` for `EBlow::WickBolt`.

**What to do.** Make foe 5 an archer. He stands 10 metres away and does not walk up. He books his turn with `bShooter = true`. His arrow needs time to arrive. Print him so that one can tell him apart, and count the living archers for `ClearGap`.

**How to test.** `python3 try.py fight`. The last line must still say that the hero can always get away. Then make two of them archers and see what happens to the pause.

**Done when** the picture shows it and a new reader understands the picture without the code.

## 10. One header for what every test repeats

**Goal.** All 66 test programs carry their own `Check()`, and 61 of them their own way to read a file.

**Files.** Write `Tests/LGTest.h` with both and with the line at the end that says how many checks failed. Move five short tests over to it: `LGBellFallTests.cpp`, `LGHapticsTests.cpp`, `LGLessonWordsTests.cpp`, `LGRaidGraceTests.cpp`, `LGRuleWordTests.cpp`. The others can follow in later pull requests.

**How to test.** `python3 try.py BellFall Haptics LessonWords RaidGrace RuleWord`

**Done when** the five use it, print the same number of checks as before, and a check that fails still makes the program return 1.

## 11. Make it run on Windows, and keep it running

**Goal.** `try.py` is written for Windows too. All test programs build for Windows with g++ (we did that on Linux), but nobody has run them on a Windows computer yet.

**Files.** `try.py`, and `.github/workflows/tests.yml` at the end.

**What to do.** Run `py try.py fight`, then `py try.py`, and write down what happens. Mend what stands in the way. Likely places: the compiler's flags in the class `Compiler`, line endings, and paths with `\` in them. When it works, add a job with `windows-latest` to the workflow, so that nobody breaks it again.

**How to test.** On your own computer, and by the job in your pull request.

**Done when** the Windows job is green. If you get only half the way, send what you learned: that is worth as much.

## 12. Choose the difficulty in the sandbox

**Goal.** The game has three difficulties, and they change a lot about the foes. The sandbox has no way to choose one.

**Files.** `LastGod/Plugins/Sandbox/Data/Sandbox.json` and `ReadSandboxFile` in `LastGod/Plugins/Sandbox/Source/LGSandbox/Private/LGSandboxGameMode.cpp`. The names are in `Rules/LGDifficulty.h`. Look at how `ULGSaveSubsystem::Difficulty` in `LGSave.cpp` finds out which one is on.

**What to do.** Let `Sandbox.json` say `"difficulty": "Godslayer"`, use it for the round, and show it in the text on the screen. A name that does not exist must give a clear message, as a foe's wrong `kind` does.

**How to test.** [Start the sandbox](../LastGod/Plugins/Sandbox/README.md), press Play, change the word in the file, save. The round starts again with the other difficulty. The foes' health and pauses must change.

**Done when** all three work without leaving the game.

---

# When these are gone

Smaller things that are also open. Each is worth a pull request, no question needed.

- `Tests/LGStoreTests.cpp` knows the game's version number by heart (`VersionInfo=`), so it must be changed for every release. It should only check that the numbers for iOS, Mac and Android in `LastGod/Config/DefaultEngine.ini` agree.
- `Rules/LGBeatHold.h` says how long a scene waits for what is still going on, for example for a boss who is falling. It has no test here.
- `Rules/LGIronRing.h` and `Rules/LGLamp.h` build a door ring and a lamp out of numbers. A test could check that every triangle has an area and that all of them face the same way. For the lamp it will find 32 that have none.
- A row that is missing in [WHERE-TO-CHANGE.md](WHERE-TO-CHANGE.md).
