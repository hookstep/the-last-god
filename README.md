<h1 align="center">THE LAST GOD: the combat code of a phone game</h1>

<p align="center">
  Code of the coming version 1.0.54, December 2026 ·
  <a href="https://github.com/hookstep/the-last-god/actions/workflows/tests.yml"><img src="https://github.com/hookstep/the-last-god/actions/workflows/tests.yml/badge.svg?branch=main" alt="The state of the tests"></a>
</p>

<p align="center">
  <img src="docs/media/mardun.webp" width="800" alt="Arin fights Mardun, a giant of ice, on a frozen lake: two burning blades on chains against a great axe">
</p>

<p align="center">
  <b>The C++ of a released 3D action game for Android and iPhone, made in India with Unreal Engine 5.8.</b><br>
  Foes that take turns, combos, bosses, a camera that keeps still on a phone.<br>
  Read it, run its rules in two minutes, change them, use them in your own game.
</p>

<p align="center">
  <b><a href="docs/WHERE-TO-CHANGE.md">I want to change X, where is it?</a></b> ·
  <b><a href="docs/USE-IT-IN-YOUR-GAME.md">Use it in your own game</a></b> ·
  <b><a href="docs/FIRST-ISSUES.md">Twelve first tasks</a></b> ·
  <b><a href="CONTRIBUTING.md">How to contribute</a></b>
</p>

<p align="center">
  Play it first? Chapter One is free:
  <a href="https://play.google.com/store/apps/details?id=in.hookstep.thelastgod">Google Play</a> ·
  <a href="https://apps.apple.com/app/id6838025166">App Store</a>
</p>

## See it, then read it

<table>
<tr>
<td width="48%"><img src="docs/media/raid.webp" width="420" alt="Arin among several raiders in a snowy village, fire on the ground around him"></td>
<td><b>Five foes around you, and it still feels fair.</b><br>
Before a foe lifts his weapon he books the moment his blow will land. If that moment is too close to another blow, he waits: <code>StrikeBook</code> in <a href="LastGod/Source/LastGod/Public/LGCore/LGFoeBrain.h"><code>LGFoeBrain.h</code></a>. The same file has ten more small rules that make a foe look as if he thinks.</td>
</tr>
<tr>
<td width="48%"><img src="docs/media/hammer.webp" width="420" alt="Arin holds the boss Veyr's hammer by its haft and turns it out of his grip"></td>
<td><b>Tear the hammer out of the boss's hands and hit him with it.</b><br>
Catch, resist, twist, rip, strike. A miss never restarts the fight, it gives you more time at the next try: <a href="LastGod/Source/LastGod/Public/LGCore/LGHammer.h"><code>LGHammer.h</code></a>.</td>
</tr>
</table>

And the clip at the top: **two blades on chains.** What a press does while a move still plays, what chains into what, when you may dodge out: [`LGComboCore.h`](LastGod/Source/LastGod/Public/LGCore/LGComboCore.h). The giant himself: [`LGMardunFight.h`](LastGod/Source/LastGod/Public/LGCore/LGMardunFight.h).

The clips show scenes of the game without its buttons and bars. They are not under the code's licence, see [TRADEMARK.md](TRADEMARK.md). **The art is not in this repository**, see [what is here](#what-is-here-and-what-is-not).

# Three doors

## 1. Just look (nothing to install)

Start with these four.

1. [`LGFoeBrain.h`](LastGod/Source/LastGod/Public/LGCore/LGFoeBrain.h): eleven small rules of what a foe thinks. The list at the top is the whole idea.
2. [`LGComboCore.h`](LastGod/Source/LastGod/Public/LGCore/LGComboCore.h): from a press to a move. At the top stands what goes in, what comes out, and the least code that runs.
3. [`LGCamSteady.h`](LastGod/Source/LastGod/Public/LGCore/LGCamSteady.h): how the camera of a phone game holds still while the hero walks.
4. [`LGFoeFightTests.cpp`](Tests/LGFoeFightTests.cpp): how such rules are tested. It plays more than ten thousand whole fights without a picture and counts who wins.

Then [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) shows how the parts hang together, and [docs/WHERE-TO-CHANGE.md](docs/WHERE-TO-CHANGE.md) says which file does what.

## 2. Run it in two minutes (no Unreal Engine)

You need [git](https://git-scm.com/downloads), [Python 3](https://www.python.org/downloads/) and a C++ compiler. If you have no compiler, the script tells you the one command that installs it on your system. No git? Press **Code**, then **Download ZIP**, on this page.

```sh
git clone https://github.com/hookstep/the-last-god.git
cd the-last-god
python3 try.py fight
```

On Windows write `py try.py fight`.

You see five foes round one hero, moved by the game's own rule:

```
  foe 1  >>>>wwwX----->>.....wwwX------>....wwwX-------->...wwwX-----
  foe 2  >>>>>>...wwwX----->.wwwX-------->>.wwwX------>>....wwwX-----
  foe 3  >>>>>>>>>wwwX--------->..wwwX--------->>.wwwX-------->..wwwX
  foe 4  >>>>>>>>>>>...wwwX--------->..wwwX------->....wwwX------>>ww
  foe 5  >>>>>>>>>>>>>>wwwX------>.....wwwX----->......wwwX------->..

  >  walks up to the hero     .  waits for his turn
  w  lifts his weapon         X  strikes             -  stands open: hit him now

18 blows, 7 of them together with another one, so that one roll avoids both.
The shortest pause: 1.05 s. The hero's roll takes 0.80 s, so he can always get away.
```

Two more to try. Neither needs anything else installed.

```sh
python3 try.py combo LLH    # light, light, heavy: which moves come out?
python3 try.py fights       # three kinds of player against eleven groups of foes
```

The second one is how we find out whether a rule is any good. Each fight is played a hundred times. The players are small programs, not people. Six of its lines, for an average player on Warrior, first without the eleven rules of `LGFoeBrain.h` and then with them:

| Fight | Won, of 100 | Blows he takes |
| --- | --- | --- |
| Three raiders in the village | 100 → 100 | 3.1 → 1.4 |
| A patrol: raider, shield, warden | 88 → 100 | 5.2 → 2.6 |
| An ambush of five | 89 → 100 | 6.6 → 4.2 |
| Veyr, the first boss | 1 → 75 | 3.8 → 2.3 |
| Mardun, the giant of ice | 84 → 100 | 13.7 → 7.5 |
| The Thornwarden | 99 → 100 | 8.4 → 3.5 |

With the rules a foe shows his blow long enough and leaves time to answer it. (The numbers differ a little from one computer to another.)

Now change a number and watch the foes change. [Your first change in ten minutes](CONTRIBUTING.md#your-first-change-in-ten-minutes) shows how, step by step.

All tests, or only some of them:

```sh
python3 try.py                  # everything, a few minutes the first time
python3 try.py FoeBrain Pit     # two of them; after the first time this takes seconds
python3 try.py --help
```

It runs on macOS and Linux. For Windows we have built every program with the g++ that the script suggests, but nobody has run them there yet. If you try it, [tell us what happened](https://github.com/hookstep/the-last-god/issues/new?template=does-not-run.yml), also when it just worked.

## 3. Open it in Unreal Engine 5.8

There is a sandbox: a grey floor, the hero and three foes, made of the engine's own boxes and balls. They have no art, but they move, strike, dodge and die by the game's own rules and numbers.

<img src="docs/media/sandbox.jpg" width="800" alt="The sandbox: the hero and his foes, made of boxes and balls, on a grey floor">

You need [Unreal Engine 5.8](https://www.unrealengine.com/download) (free to download, tens of gigabytes) and a C++ compiler: Xcode on a Mac, [Visual Studio with its C++ game tools](https://dev.epicgames.com/documentation/en-us/unreal-engine/setting-up-visual-studio-development-environment-for-cplusplus-projects-in-unreal-engine) on Windows.

1. Double-click `LastGod/LastGod.uproject`. Unreal asks if it should build the missing modules: **Yes**. The first time takes several minutes.
2. The editor opens an empty black level. That is right.
3. Press **Play** and click into the picture. W A S D and the mouse move him, J strikes, L rolls. All keys are written at the bottom.

Now leave it running, open `LastGod/Content/Data/Moveset.csv` in a text editor, change the `Damage` of the row `L1` from `12` to `60`, and save. The round starts again, and his first blow hits five times as hard.

**[The sandbox's own page](LastGod/Plugins/Sandbox/README.md)** has the rest: what the words on the screen mean, how to change a rule and not only a number, what to do when it does not build. We built and ran it on a Mac with an Apple chip. On Windows the steps should be the same, but nobody has tried them yet.

# What is here and what is not

| Here | Folder |
| --- | --- |
| The rules of the game in plain C++17: combos, foes, the bosses of Chapter One, camera, falls, phone controls | `LastGod/Source/LastGod/Public/LGCore`, `Private/LGCore` |
| The Unreal side: characters, touch buttons, menus, frame rate, effects | `LastGod/Source/LastGod` |
| The numbers: moves, jumps, foes, looks, and which phone gets which settings | `LastGod/Content/Data`, `LastGod/Config` |
| The sandbox | `LastGod/Plugins/Sandbox` |
| More than 60 test programs and a few checks in Python | `Tests` |
| Two small programs that use the rules without the engine | `Examples` |

| Not here | What that means for you |
| --- | --- |
| The art: levels, characters, animations, pictures, voices, music | You cannot play the story from this repository, and you cannot package the phone game |
| The story files | The part that runs the story is here to read, but has nothing to run |
| The part that sells and checks purchases, the part that talks to our server, and the check that a copy is genuine | Small stand-ins are here for them: `LGShop.h` with fixed answers, and files with `Open` in their name. Nothing is sold here and no play data is sent to us |
| The later chapters' own bosses and set pieces | The three bosses of Chapter One are here, with their rules, numbers and tests |
| The rule for when the game asks for a rating | `LGReviewOpen.cpp` stands in for it. Nobody is asked |
| The engine's own list of phone rules | Only our rules are in `LastGod/Config/DefaultDeviceProfiles.ini`. `Tools/merge_phone_rules.py` joins them with the list in your own engine |
| Our build and release scripts, keys and server addresses | Some comments name a file that is not here |

This is a copy of our private project without the parts above. We bring it up to date when a new version of the game is out, and each of these copies has a [release](https://github.com/hookstep/the-last-god/releases) that says what is new. So the history here is not the game's whole history.

# Join in

- **Say hello or ask anything:** [Discussions](https://github.com/hookstep/the-last-god/discussions). No question is too small. English does not have to be perfect.
- **Do something small first:** [twelve tasks](docs/FIRST-ISSUES.md) that can be finished with this repository alone, from half an hour to half a day.
- **Know how it works here:** [CONTRIBUTING.md](CONTRIBUTING.md) goes from the fork to the merged change, with every command. You have to be 18 or older to send code. Issues, ideas and test reports are welcome from everybody.
- **Something does not run?** [Tell us](https://github.com/hookstep/the-last-god/issues/new?template=does-not-run.yml). That is a real contribution: you may be the first on your kind of computer.

Also here: [AI-POLICY.md](AI-POLICY.md), [CODE_OF_CONDUCT.md](CODE_OF_CONDUCT.md), and [SECURITY.md](SECURITY.md) for a weakness that should be told in private.

# Licence

The code is open source, under the [Mozilla Public License 2.0](LICENSE). The game is not: its name, story, characters, art, animations, levels, voices and music are reserved, see [TRADEMARK.md](TRADEMARK.md). The game is in the stores. Its first chapter is free, the rest is one purchase.

You may use the code in your own game, also in one you sell. Tell the people who get your game where the source of our files is, and if you changed one of them, make your version of that file available under the same licence. [docs/USE-IT-IN-YOUR-GAME.md](docs/USE-IT-IN-YOUR-GAME.md) shows which files belong together, and [docs/FAQ-licence.md](docs/FAQ-licence.md) answers the usual questions.

If you send us a change, you also allow us to use it in closed versions. [CONTRIBUTING.md](CONTRIBUTING.md) says in plain words what that means. Third-party parts keep their own licences: [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

THE LAST GOD uses Unreal® Engine. Unreal® is a trademark or registered trademark of Epic Games, Inc. in the United States of America and elsewhere. No engine code is in this repository.
