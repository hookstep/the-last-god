// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// Chapter One: what Arin's father does from the level's start to the scene he is taken in. Arms folded, his back to the
// lens, eighteen seconds of a raid fought round a man who did not stir.
//   Watch    his sword in his hand, he walks his few steps before the well and looks up the lane; near his son he turns to him
//   Bring    the raid's scene: he has seen them come, turns back and brings the sword on his own words
//   Give     it goes from his hand into Arin's
//   Fetch    the raid: he runs up the lane to the fire
//   Pull     and pulls a burning log out of it
//   Hold     "(line)": he holds the lane with it, in the player's picture and out of his way: a cut
//            at the raider who comes near, a step in, a step back, the log held across
//   Help     one raider left (and the practice over): he comes down beside that one, strikes at him and steps into his blow
//   Struck   the blow catches him, at the latest that raider's last swing as he falls; the log falls (a blow from behind, or with
//            no ground at his back, bends him where he is)
//   Return   (the raid won with nobody near enough to have struck him: the wound he hid bends him on the spot)
//   Stagger  bent over, to the well, round his son and round what stands in the yard
//   Fall     he goes down where the next scene finds him, and raises himself on his arms
//   Down     there he lies, breathing, his eyes on his son
// Every movement is a ready-made clip (ClipOf). This only says which one, where in it and how much of it, and where he is:
// his way over the ground is always the clips' own (a walk's stride, a lunge's step), so his feet do not slide, and in the
// raid he never stands for more than StillMax.
// No engine here: Tests/LGFatherRaidTests.cpp plays whole raids through it. His body is Private/LGFatherRuntime.cpp.
// Places are the level's metres (x to the right, z down the path Arin comes by); directions are degrees, 0 along +x, 90 along
// +z, clockwise from above. That is the yaw of his actor as it stands: the body looks along its own +Y.
#pragma once

namespace LGCore
{
namespace FatherRaid
{
	struct V2
	{
		double X = 0.0, Z = 0.0;
	};

	// ---------------------------------------------------------------- places
	constexpr V2 Marker{ -0.8, 16.0 };    // where the map stands him
	constexpr V2 Ahead{ -1.35, 13.95 };   // the end of his few steps, on the line from Arin's place in the scene through the marker
	constexpr V2 Son{ 0.0, 19.0 };        // where the raid's scene stands Arin
	constexpr V2 Fire{ -4.0, 10.0 };      // the pit up the lane
	constexpr V2 PullAt{ -3.13, 8.96 };   // from here he reaches into it, clear of the planks and of the snow bank
	constexpr V2 Lane{ -1.5, 8.0 };       // the lane's mouth between the houses
	constexpr V2 FallAt{ 0.1, 13.05 };    // where the next scene finds him (ALGGameMode::LayFather), facing FallYaw
	constexpr double FallYaw = 180.0;
	constexpr double GateYaw = -90.0;     // up the lane, where they come from

	// ---------------------------------------------------------------- the scene's clock (LS_C1_Attack, chapter1.json)
	constexpr double SceneOpens = 20.67;  // the first picture of it
	constexpr double TurnsBack = 24.0;    // he turns round to his son
	constexpr double SaysIt = 28.24;      // "(line)": the lens for the two stands from the cut before it (28.0, "holdShots"), 3 m between them
	constexpr double ArinReaches = 28.8;  // Arin's own reach begins (the hand is out 0.6 to 1.07 s into it)
	constexpr double Changes = 29.65;     // the sword changes hands, as "sword!" ends and before "Keep them away" begins
	constexpr double GiveGap = 1.20;      // metres between them then: the two hands meet (his fist 0.48 m before him, Arin's 0.75 m; at
	                                      // 0.95 m Arin's hand was past it, at his father's elbow, and the sword hopped into it)
	constexpr double Goes = 32.0;         // "Go!" is said (his voice ends at 32.03, the scene at 32.3): he is off himself
	// a lens that holds them both is only found while they stand 2.6 to 3 m apart (LGCore::TwoShot; the narrowest
	// picture, a tablet's, asks most), and one found there keeps them all the way up: so near he is when the picture
	// cuts to them, and from his first word on he walks up quickly with the sword held out.
	constexpr double SeenFrom = 28.0, SeenGap = 2.95;
	constexpr double HoldsOutIn = 0.35;   // seconds his arm needs for it
	// the sword in his son's hand until the scene ends: taken as his father held it, level across the two of them, and as Arin's
	// arm sinks its point sinks with it to the ground between them. How far it is turned from where his closed hand would point
	// it (at his father's belt) toward straight down: degrees, by the seconds since it changed hands
	constexpr double TakeFor = 0.16;      // seconds from the one hand into the other
	constexpr double BladeSinks = 62.0;
	double BladeDown(double SinceGiven);

	// ---------------------------------------------------------------- the rules
	constexpr double StillMax = 2.0;      // seconds: the longest he may stand in the raid
	constexpr double KeepOff = 1.2;       // metres he keeps from Arin and from the lens
	constexpr double KeepBeside = 0.85;   // the same for a step while the two of them fight one raider
	constexpr double BlowReach = 2.6, BlowHalfAngle = 62.0; // the raider's own blow (LGEnemy: 2.8 m, 69 degrees), a little inside it
	// the last raider falls: his axe still comes round on whoever is this near him, and a little further ahead of him
	constexpr double LastSwing = 2.4, LastSwingAhead = 3.1, LastSwingHalf = 100.0;
	constexpr double StaggerMost = 9.0, StaggerWon = 4.0; // seconds: then he goes down where he is (the raid won, his son waits for his scene)
	constexpr double SceneReadyAt = 1.0;  // seconds into his fall he is on the snow: his scene may begin (its first picture comes out of black; after this
	                                      // the clip throws both his legs up, seen)

	// ---------------------------------------------------------------- the burning log
	constexpr double GrabAt = 1.34;       // seconds into the pulling clip: his hand closes, the log level and straight ahead of him
	constexpr double GrabUp = 0.40;       // metres over the ground his hand is then: the height of the log on the fire's stones
	constexpr double GrabFrom = 0.36;     // metres from PullAt: only from here does his hand reach the log (else he tries again later)

	// ---------------------------------------------------------------- the clips
	enum class EClip : int { Idle, Walk, Jog, Guard, Cut, CutBack, Offer, Pull, TurnL, TurnR, Struck, Wounded, Fall, Prop, Count };
	struct FClip
	{
		const char* Path;   // under /Game/Characters/Anims/
		double Seconds;     // its length (the body scales to the asset's own)
		double Stride;      // a loop that walks: metres over the ground in one round of it
		bool bLoop;
	};
	const FClip& ClipOf(EClip C);
	// a blow or a hit that takes a step: metres along his facing at this second of the clip, so that the foot on the ground stays
	double TravelOf(EClip C, double At);

	// one clip of the picture: laid over the ones before it by its share, the first is the whole pose
	struct FShow
	{
		EClip Clip = EClip::Idle;
		double At = 0.0;     // seconds into it
		double Share = 1.0;
	};
	constexpr int MaxShow = 6;

	// ---------------------------------------------------------------- what he is told every step
	struct FFoe
	{
		V2 At;
		double Yaw = 0.0;    // where the raider faces
		bool bBlow = false;  // his blow is landing now
		V2 Go;               // how he moves, metres a second
		bool bRaised = false; // his weapon is up: the blow comes
		bool bDown = false;  // he lies, flies or hangs in the chains: no swing from him
	};
	struct FWorld
	{
		double Dt = 0.0;
		double SceneTime = -1.0;   // the raid's scene: its clock (below 0: not running)
		double ForgeTime = -1.0;   // the blades are born in this scene (LGCore/LGForge.h) and this is its second in the picture now shown; below 0: they are not
		bool bRaid = false;        // the raid is in play
		bool bWon = false;         // the raid is won, his scene has not begun
		bool bCut = false;         // the picture cut just now (the scene's first frame; back to play it glides, so nobody may jump then)
		bool bTeaching = false;    // the practice still needs the last raider (LGCore::Controls::FatherWaits)
		bool bMayBeStruck = true;  // lg.FatherStruck
		V2 Arin, Lens;
		double LensYaw = -90.0;    // where the picture looks
		const FFoe* Foes = nullptr;
		int NumFoes = 0;           // the raiders on their feet
	};

	enum class EAct : int { Watch, Bring, Give, Forge, Fetch, Pull, Hold, Help, Struck, Return, Stagger, Fall, Down };
	const char* NameOf(EAct A);

	// what happened in this step (the body's sounds, sparks and props)
	struct FNow
	{
		bool bReach = false;   // Arin puts his hand out
		bool bGive = false;    // the sword leaves his hand
		bool bGrab = false;    // the log is in his hand
		bool bSwing = false;   // the log cuts the air
		bool bHit = false;     // the blow catches him
		bool bDrop = false;    // the log leaves his hand
		bool bLand = false;    // his body meets the snow
		bool bFoot = false;    // a foot comes down
		bool bPlaced = false;  // he was put somewhere else behind a cut of the picture (no way was walked)
	};

	enum class EStart : int
	{
		Watch,   // the level's start
		Post,    // the raid again after a defeat: at his post, the log in his hand
		Lying,   // a save that opens after the raid
	};

	class FPlan
	{
	public:
		void Start(EStart How, V2 Arin = Son);
		void Step(const FWorld& W);

		// where and how he is
		V2 At = Marker;
		double Yaw = GateYaw;
		double HeadYaw = 0.0;      // the head on the body, degrees, + to his right
		EAct Act = EAct::Watch;
		bool bSword = true, bLog = false;
		// how far his right arm holds the sword out over his walk (Offer's right arm alone, 0 to 1), and where in that clip it is
		double HeldOut() const;
		double HeldAt = 0.0;
		FNow Now;
		int Show(FShow (&Out)[MaxShow]) const;
		double WeightOf(EClip C) const;  // its part of the pose
		double Speed() const { return LastSpeed; }  // metres a second along his facing in the last step
		double StillFor() const { return Still; }
		double ActFor() const { return ActT; }
		// he lies where his scene begins (also true while no raid has begun: nothing to wait for)
		bool ReadyForScene() const;
		bool IsHurt() const { return Act >= EAct::Struck && Act != EAct::Return; }

	private:
		enum class EDo : int { Stand, Guard, Look, Go, Step, Turn, Cut, Pull, Struck, Wounded, Fall, Down };
		struct FLayer
		{
			EClip Clip = EClip::Idle;
			double At = 0.0, Rate = 1.0, In = 0.0, Age = 0.0;
			double Share() const;
		};
		static constexpr int MaxLayers = 4;
		FLayer L[MaxLayers];
		int N = 0;

		EDo Do = EDo::Stand;
		double DoT = 0.0, DoFor = 0.0, ActT = 0.0, Clock = 0.0, Still = 0.0, SinceCut = 9.0, HelpIn = 0.0, PostT = 9.0, LastSpeed = 0.0, WayLeft = 99.0, StepDt = 0.0, CutPause = 1.9;
		double Beat = 0.0, Run = 0.0, WantBeat = 0.0, WantRun = 0.0, Hold = 1.0; // the walk: rounds of the clip a second (below 0: backward), and how much of it is a run
		double Yaw0 = 0.0, Yaw1 = 0.0, StepLeft = 0.0, SwayT = 0.0, Held = 0.0;
		V2 Goal, Post, HurtFrom;
		FFoe LastFoe;              // the raider nearest to him while one stood
		bool bLastFoe = false;
		bool bGrabbed = false, bLanded = false, bSwung = false, bPassing = false, bReached = false;
		int Turnabout = 0, Turns = 0; // (Turns: the way round he has taken to the well, -1 left, 1 right)

		void Begin(EAct A);
		void Small(const FWorld& W);
		void Lay(EClip C, double In, double From = 0.0, double Rate = 1.0);
		void Advance(double Dt);
		void Head(const FWorld& W);

		void Stand(double For);
		void Guard(double For);
		void LookAtBlade(double For);
		void Go(V2 To, double InBeat, double InRun);
		void Walk(double InBeat, double InRun);
		void StepBy(double Metres);
		void Turn(double To);
		void CutAt();
		bool Doing(const FWorld& W);   // carries on what he does; true when it is done

		void DoWatch(const FWorld& W);
		void DoBring(const FWorld& W);
		void ToTheFire();
		void DoHold(const FWorld& W);
		void DoHelp(const FWorld& W);
		void DoStagger(const FWorld& W);
		void ToTheWell(const FWorld& W, double R);
		void Blow(const FWorld& W, V2 From);
		void Bend();

		double Steer(const FWorld& W, V2 To) const;
		bool Hits(const FWorld& W, V2 P, V2 From, double Extra = 0.0, double In0 = 0.0, double Keep = KeepOff) const;
		bool Clear(const FWorld& W, double Metres) const;
		V2 BestPost(const FWorld& W) const;
		bool HelpAt(const FWorld& W, const FFoe& R, V2& Out) const; // false: nowhere beside that raider can he stand
		bool CutFits(const FWorld& W, const FFoe& R) const;
		bool FireIsFree(const FWorld& W) const;
		const FFoe* Nearest(const FWorld& W, V2 To) const;
		bool Crowded(const FWorld& W);
	};

	// where the burning log's handle sticks out of the fire before he has it
	V2 LogHandle();
}
}
