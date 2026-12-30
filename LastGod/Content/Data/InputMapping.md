# Enhanced Input mapping: THE LAST GOD (keys + gamepad)

`ALGCharacter::BuildInput()` builds these actions and the mapping context in code (`IMC_Arin_Code`) whenever no `MappingContext` asset is assigned on Arin, so the keys work in a fresh checkout. To hand the mapping to designers, create `IA_*` assets with the same names and an `IMC_Arin` asset with the bindings below, then assign it to `MappingContext`. The C++ binds actions by name, so nothing else changes.

## Actions

| Action | Value | Triggers on | What it does |
|---|---|---|---|
| `IA_Move` | Axis2D | Triggered / Completed | walk, jog, sprint; steers the Ember Cyclone (2.4 m/s), the glide and air drift |
| `IA_Look` | Axis2D | Triggered | camera yaw / pitch (the lock-on overrides yaw) |
| `IA_Light` | Bool | Started / Completed | L: Kindling string, branches, air string; hold 0.28 s at the end of a light's active window = Ember Cyclone |
| `IA_Heavy` | Bool | Started / Completed | H: Ashfall string, branches, Starfall in the air; hold 0.32 s = Updraft (keep holding to leap after the foe) |
| `IA_Jump` | Bool | Started / Completed | Ash Leap (tap 1.6 m, hold 2.16 m); in the air Ember Step; hold while falling = Cinder Drift |
| `IA_Roll` | Bool | Started | Ash Roll (3.3 m, 0.8 s, i-frames 0.46 s); in the last 0.26 s of a wind-up = Cinder Slip |
| `IA_Shift` | Bool | Started / Completed | tap (< 0.2 s) = roll, hold = sprint; with Q = Ash Fury |
| `IA_Sprint` | Bool | Started / Completed | gamepad sprint (L3) |
| `IA_Walk` | Bool | Started / Completed | walk (1.6 m/s) |
| `IA_Guard` | Bool | Started / Completed | hold = Shackle Guard; a press 0.2 s or less before a blow lands = Shackle Snap (parry); held 0.15 s or more + L / H / F = Cinder Maelstrom / Rift Brand / Pyreshard (after the awakening) |
| `IA_Fury` | Bool | Started | Ash Fury at a full meter |
| `IA_Pull` | Bool | Started | E: interact (the well, the ember), Pyre Bind on a broken giant, Seize an open foe in reach (Hearthbreak; H while lifting = Cinder Hurl), Chainfall an open foe within 12 m, else Tether Pull / Skyhook |
| `IA_Surge` | Bool | Started | Ember Surge: a 12 m cone of fire; burns the thorn seal at the gate |
| `IA_Lock` | Bool | Started | lock on / off (nearest foe within 25 m) |
| `IA_Swap` | Bool | Started | the chains or the hammer in his hands, once the hammer is his |
| `IA_Sidestep` | Bool | Started | gamepad Flicker Step in the stick's direction |
| `IA_TapF/B/L/R` | Bool | Started | keyboard Flicker Step: the same direction twice within 0.25 s |
| `IA_Pause` | Bool | Started | the move list |
| `IA_Back` | Bool | Started | Android's back button and back gesture |
| `IA_FreeLook` | Bool | Started / Completed | look around freely while it is held; Arin goes on where he was going |

## Keyboard and mouse

| Key | Action |
|---|---|
| W A S D, arrow keys | `IA_Move` (W and S swizzled to Y, S and A negated); double-tap = Flicker Step |
| Mouse | `IA_Look` (Y negated) |
| J, left mouse | `IA_Light` |
| K, right mouse | `IA_Heavy` |
| Space | `IA_Jump` |
| L | `IA_Roll` |
| Left Shift | `IA_Shift` (tap roll, hold sprint) |
| C | `IA_Walk` |
| Q | `IA_Guard` (Shift+Q = Ash Fury) |
| R | `IA_Fury` |
| E | `IA_Pull` |
| F | `IA_Surge` |
| Tab, middle mouse | `IA_Lock` |
| X | `IA_Swap` |
| Left Alt (hold) | `IA_FreeLook` |
| Esc | `IA_Pause` |

## Gamepad (Xbox names, PlayStation in brackets)

| Button | Action | Why there |
|---|---|---|
| Left stick | `IA_Move` | |
| Right stick | `IA_Look` | |
| X [Square] | `IA_Light` | light on the left face button, heavy above it: the usual action-game hands |
| Y [Triangle] | `IA_Heavy` | hold for Updraft without leaving the face buttons |
| A [Cross] | `IA_Jump` | jump, then light/heavy in the air with the thumb rolling left/up |
| B [Circle] | `IA_Roll` | |
| L3 | `IA_Sprint` | |
| LT [L2] | `IA_Guard` | hold to guard, a tap just before a blow parries; held + X / Y / RB = the ember powers |
| RT [R2] | `IA_Pull` | Tether Pull / Skyhook / Seize / Chainfall / Pyre Bind / interact |
| RB [R1] | `IA_Surge` | |
| LB [L1] | `IA_Sidestep` | Flicker Step toward the stick |
| R3 | `IA_Lock` | |
| D-pad up | `IA_Fury` | at a full meter |
| D-pad left | `IA_Swap` | |
| D-pad down (hold) | `IA_FreeLook` | |
| Menu [Options] | `IA_Pause` | |

Triggers are analog axes mapped to boolean actions: the default actuation threshold (0.5) starts them. Add an `InputTriggerPressed` with a lower threshold to the LT mapping if parries feel late on a soft trigger.
