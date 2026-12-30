# Use it in your own game

You may take single parts of this code into your own game, also into one you sell. The rules are plain C++17. They know nothing of Unreal, so they run in any engine, or in a program of your own.

This page says which files belong together, what you call each frame, and which units the numbers have.

## Pick a part

Headers (`.h`) are in `LastGod/Source/LastGod/Public/LGCore`, the rest (`.cpp`) in `LastGod/Source/LastGod/Private/LGCore`, tables in `LastGod/Content/Data`.

| Part | Files to copy | Tables | What you call | Units |
| --- | --- | --- | --- | --- |
| **Combos:** from a press to a move | `LGCoreTypes.h`, `LGComboCore.h`, `LGComboCore.cpp`, `LGMoveTable.h`, `LGMoveTable.cpp`, `LGMovePath.h`, `LGMovePath.cpp` | `Moveset.csv`, `Roots.csv` | `Press` and `Release` for the buttons, `Tick` each frame. `NotifyConnected` when a blow hit, `NotifyLanded` when he lands, `TryCancel` before he rolls or jumps | seconds, metres, degrees |
| **Whose turn is it to strike:** many foes, and still fair | `LGFoeBrain.h`, `LGFoeBrain.cpp`, `LGDifficulty.h`, `LGDifficulty.cpp` | none | `StrikeBook::Prune` each frame, then `StrikeBook::Ask` for each foe who wants to strike | seconds, metres, degrees |
| **Poise:** when a blow stops a foe, and when he goes on | `LGPoise.h`, `LGPoise.cpp` | none | `Poise::Apply` for each blow, `Poise::Interrupts` right after it, `Poise::Tick` each frame | seconds |
| **Jump, double jump, glide** | `LGCoreTypes.h`, `LGAirCore.h`, `LGAirCore.cpp` | none | `Jump` and `DoubleJump` for the button, `StepAir` and `SteerAir` each frame | seconds, metres |
| **Falls:** which one hurts and which one kills | `LGFall.h` | none | `Fall::Landing` when he lands (soft, hard or lethal), `Fall::Damage` for the health it costs | metres |
| **A camera that does not jump on stairs** | `LGCamSteady.h` | none | `StepOffset` each frame, and add what it gives to the height the camera looks at | centimetres, degrees, seconds |
| **Auto-run and auto-attack** for thumbs | `LGAutoplay.h`, `LGAutoplay.cpp` | none | `AutoRun::Tick` and `AutoAttack::Tick` each frame | seconds, metres. Probes in centimetres |
| **A steady frame rate** on a phone that gets hot | `LGPace.h` | none | `Pace::Feed` once a second, then draw at the `Rate` and `Size` it gives | seconds, frames |

There is more in the same folder. Each file says in its `#include` lines which others it needs, and the other half of a header is the `.cpp` of the same name, if there is one.

## Put it into your project

1. Make a folder `LGCore` where your compiler looks for headers, and copy the files into it. The lines `#include "LGCore/LGComboCore.h"` then work as they are.
2. Add the `.cpp` files to your build. They need C++17 or newer and nothing else.
3. In an Unreal project the folders `Source/YourGame/Public/LGCore` and `Source/YourGame/Private/LGCore` do the same.

Everything lives in the namespace `LGCore`. Nothing there reads a file, opens a window or prints: you hand in text and numbers, and you get numbers back.

## Combos

[`Examples/Combo.cpp`](../Examples/Combo.cpp) is a whole program of about 80 lines. Start from it.

```sh
python3 try.py combo LLH
```

The machine tells you what happens through a `ComboHost` that you write. The two calls that matter most:

- `OnMoveStarted`: play the animation of this move.
- `OnSweep`: a blade is dangerous now, and its head is at this place. Ask your engine what stands between the hand and the head, and hurt it.

The head's place is in metres, seen from where he stood when the move began: `Z` is forward, `X` to his left, `Y` up. `LGCore::ToUnreal` in `LGCoreTypes.h` turns it into Unreal's centimetres.

## Whose turn it is

A foe does not strike when he likes. He books the moment his blow will land, and he starts only when that moment is free:

```cpp
#include "LGCore/LGFoeBrain.h"

using namespace LGCore::FoeBrain;

StrikeBook Book; // one for each hero

// once each frame, before the foes think
void BeginFrame(float Now) { Book.Prune(Now); }

// may this foe lift his weapon now?
// AskedAt: since when he waits. Alive: how many foes are in the fight
bool MayStrike(int Foe, float YawDeg, float DistanceM, float AskedAt, float Now, int Alive)
{
	const EMode Mode = EMode::Warrior;
	// from lifting the weapon to the hit
	const float Lead = TellFloor(Mode, ETell::First) + ContactAfter(EBlow::Strike, DistanceM);

	StrikeBook::Entry Mine;
	Mine.Foe = Foe;
	Mine.YawDeg = YawDeg; // where he stands round the hero
	Mine.Asked = AskedAt;

	float StillToWait = 0.f;
	const float Pause = ClearGap(Mode, Alive);
	const int Together = GroupCap(Mode, 1, 0, Alive);
	return Book.Ask(Mine, Now, Lead, Pause, Together, StillToWait);
}
```

When it says yes, play the wind-up, and let the blow land `Lead` seconds later. When it says no, let him walk round the hero and ask again. When a foe dies, call `Book.Drop(Foe)`.

[`Examples/FiveFoes.cpp`](../Examples/FiveFoes.cpp) does this with five foes and prints a picture: `python3 try.py fight`.

## What the licence asks of you

Keep the note at the top of our files, and tell the people who get your game that it uses them and where the source is. If you change one of our files, give them your version of that file under the same licence: your own files stay yours. [FAQ-licence.md](FAQ-licence.md) has the longer answers.

The names, the characters and the art of THE LAST GOD are not part of this: [TRADEMARK.md](../TRADEMARK.md).

## Did you use it?

Show us in the [Discussions](https://github.com/hookstep/the-last-god/discussions), under "Show and tell". If a part was hard to take out, say so there too. Making it easier is a good first pull request.
