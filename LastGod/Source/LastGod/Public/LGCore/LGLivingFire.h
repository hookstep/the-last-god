// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// Chapter One: the fire that speaks. On the old shrine's altar stood a smooth yellow ball, close up and alone in the
// picture while a voice spoke "from the fire". Here is how a fire stands there instead: its tongues, how each one licks up and
// falls back, the flames that come loose at the top, how all of it swells with the voice that speaks from it, and the shape a
// tongue has when it is drawn.
// No engine here: Tests/LGChapterOneTests.cpp holds it, Private/LGLivingFireRuntime.cpp only draws what this says.
// Centimetres from the middle of the logs, z up from the altar's top; seconds; the voice's loudness from 0 (silent) to 1.
#pragma once

namespace LGCore
{
namespace LivingFire
{
	struct FTongue
	{
		double X = 0.0, Y = 0.0, Z = 0.0;    // its foot
		double Wide = 0.0, Tall = 0.0;
		double TipX = 0.0, TipY = 0.0;       // how far its tip hangs over its foot
	};
	// the body stands round the logs; the heart is in the middle; loose flames leave at the top
	enum class EKind { Body, Heart, Loose };
	constexpr int Bodies = 6, Hearts = 3, LooseOnes = 3, All = Bodies + Hearts + LooseOnes;
	constexpr EKind KindOf(int I) { return I < Bodies ? EKind::Body : I < Bodies + Hearts ? EKind::Heart : EKind::Loose; }

	// how the fire follows a voice: up with a syllable at once, down slowly, so that it swells with the words and does not twitch
	struct FVoice
	{
		double Level = 0.0;
		void Tick(double Dt, double Loud);
	};

	// how tall the whole fire stands: 1 in rest, a slow breath of BreathSeconds about it, up to VoiceLift more with a loud voice
	constexpr double BreathSeconds = 4.0, BreathLift = 0.05, VoiceLift = 0.42;
	double Swell(double Clock, double Voice);
	FTongue Tongue(int I, double Clock, double Voice);
	// ---- its colours: what the flame's material sends out, linear light. The game's picture takes a fifth of every colour
	// away and pulls what is bright to white: a gold heart came out as cream there (worked out with the engine's own table and
	// Look.json's grade). So there is next to no blue in them (blue is what makes a flame pale), the heart is
	// yellow and white only at its foot, the body orange, and what stands outside or comes loose is red: the darkest part of
	// a fire is its tips
	enum class EFlame { Body, Heart, Red };
	constexpr int Flames = 3;
	constexpr EFlame FlameOf(int I) { return KindOf(I) == EKind::Heart ? EFlame::Heart : I < 3 ? EFlame::Body : EFlame::Red; }
	struct FHue { double Bright; double Outer[3]; double Core[3]; };
	constexpr FHue HueOf(EFlame F)
	{
		return F == EFlame::Heart ? FHue{ 6.0, { 0.68, 0.195, 0.006 }, { 1.0, 0.47, 0.030 } }
			: F == EFlame::Body ? FHue{ 3.9, { 0.62, 0.070, 0.002 }, { 1.0, 0.24, 0.006 } }
			: FHue{ 3.5, { 0.50, 0.045, 0.002 }, { 1.0, 0.15, 0.004 } };
	}
	// how bright a flame is now (the material's Brightness), and the share of its light the fire gives (about 1 in rest)
	double Bright(EFlame Flame, double Clock, double Voice);
	double Light(double Clock, double Voice);
	// the highest its tips come over the altar's top in rest and with a loud voice (the close shot is aimed by them)
	constexpr double RestTall = 70.0, LoudTall = 95.0;
	// a scene's view is of the fire: it stands within ShotNear centimetres of the lens and this near the middle of the picture
	// (Cos: between the view's axis and the way to the fire's middle)
	constexpr double ShotNear = 700.0, ShotCos = 0.978;
	constexpr bool ShotIsOfIt(double Distance, double Cos) { return Distance < ShotNear && Cos > ShotCos; }
	// ---- the ending's second shot, while the fire speaks (Scripts/cutscenes.json, LS_C1_Ending; the start camera's metres).
	// Keyed, it looks a metre in front of the altar and past it: a wall and a dark cliff are in the picture, the fire is not,
	// and nobody else (seen). The lens stands here instead, the fire in the middle from its stones to its tips,
	// over the words. A shot keyed anew is left as it is: only the old one is known here, by its own way through the place
	struct FSpot { double X = 0.0, Y = 0.0, Z = 0.0; };
	constexpr FSpot KeyedFrom{ 1.9, 3.4, -31.5 }, KeyedTo{ 1.4, 3.3, -32.0 };
	constexpr FSpot CloseFrom{ 2.28, 3.86, -30.83 }, CloseTo{ 1.99, 3.82, -31.11 }, CloseLook{ 0.0, 3.72, -33.0 };
	constexpr double KeyedWithin = 0.15;
	// the keyed lens is on the old shot's way: true, and Out is where it stands instead, as far along
	bool CloseShot(const FSpot& Lens, FSpot& Out);
	// ---- what is drawn of it. The flame's picture is the temple lamp's, painted on a flat card for a flame 20 cm high. Cards of
	// a fire's size were cones of paper with straight sides, and a bright line stood where two of them crossed (seen in the
	// ending's close shot). So a tongue is a ribbon, no wider than the flame that is painted on it: it is turned to
	// the lens, a bend and a swelling climb it, and it closes to a point. One mesh for a fire, one draw for each of its colours
	struct FLick { FTongue T; EFlame Colour = EFlame::Body; int Own = 0; }; // (Own: which one it is; each bends in a time of its own)
	struct FPoint { double X = 0.0, Y = 0.0, Z = 0.0, U = 0.0, V = 0.0; };
	constexpr int Rows = 17, Columns = 3, Points = Rows * Columns;
	// Lens: where it is, in centimetres from the fire's foot, as everything here
	void Ribbon(const FLick& Lick, double Clock, const FSpot& Lens, FPoint (&Out)[Points]);
	// half as wide as the flame is painted on its card at a height (0 its foot, 1 its tip), and how far it sways there; shares of
	// the card (Scripts/build_mandir.py, _flame)
	double Painted(double Up);
	constexpr double PaintedSway = 0.05;
	// the altar's fire, all of it: its tongues and the sparks that fly up from it
	constexpr int Sparks = 7, Licks = All + Sparks;
	FLick LickOf(int I, double Clock, double Voice);
	// how much of a tongue is left at a distance when it is seen as far as To (0: from anywhere): it shrinks over the last fifth
	constexpr double Shows(double Off, double To) { return To <= 0.0 || Off <= 0.8 * To ? 1.0 : Off >= To ? 0.0 : (To - Off) / (0.2 * To); }
	// ---- the mountain gate's crown (LGPuzzle.cpp, the Bellward Seal): a small one stands on the lowest iron of its ring
	// (LGCore/LGIronRing.h: 77 cm open), low enough that the ring stays a ring with a hole; it leaps when the ring is to be
	// seen and is gone with the seal. Its foot under the ring's middle, cm
	constexpr double CrownSize = 0.38, CrownFoot = 37.0;
	// how big it burns, times that: the ring's flare (0..1, the hint's pulse too) and the heat of a held chain
	constexpr double CrownBurn(double Flare, double Heat) { return 1.0 + 0.6 * Flare + 0.2 * Heat; }
	// the ring of stones it burns in: the village's fire pit made this small
	constexpr double RingScale = 0.34;
}
}
