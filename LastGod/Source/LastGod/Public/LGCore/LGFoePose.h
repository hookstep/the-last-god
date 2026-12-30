// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// what a foe
// shows in his opening. Rule 3 (LGFoeBrain.h) gives every foe a rest after his last blow, but the rest was a timer and an
// idle body. Here is what the body does with it, without the engine: Tests/LGFoePoseTests.cpp checks every rule and row, the
// runtime (LGFoeBody.cpp) only asks and moves the clip.
//   the swing    a clip's stroke arrives on the blow: the raising is stretched over the tell, the stroke keeps its own speed
//   the rest     after a blow that went past him he goes down over his weapon; the getting up ENDS WITH THE REST, so it says
//                that the window closes. After one that landed he only takes his weapon back; a boss roars over Arin after a big
//                one. A boss goes down for a big blow that missed, never for a plain one: down after every blow he looked weak
//   the holds    bound by a chain, stunned, the anchor in the ice: down, straining, and up at the end
//   the rest of it: the reach before a grab, a long tell's gathering, a guard, a sidestep, a roar at a new phase, the stop of a
//                foe held back by the lesson
// Clips are named as in their own files. A hero body's lie under /Game/Characters/V06/<Body>/Anims (Scripts/
// build_foe_poses.py brings them in, the row "Pose_<clip>@<Body>" in AnimMapV06.csv finds them); the mannequin's ship already
// ("Pose_<clip>" in AnimMapExtra.csv). A body without a row here, or a clip that is not in the build, plays as before.
#pragma once

#include "LGCore/LGFoeBrain.h"

namespace LGCore::FoePose
{
	using FoeBrain::EBlow;
	using FoeBrain::EFoe;

	// ---- the bodies. Hollow to Ashmaid have a skeleton and clips of their own; the others are the mannequin, told by kind
	enum class EBody { None, Hollow, Mardun, Briar, Ashblade, Ashguard, Ashmaid, Drowned, Shieldbearer, Warden, Wickeye, Thornling, Count };
	// Hero: the hero mesh's name ("Ashblade"; "Drowned" is Mardun's, he alone wears it), empty on the mannequin
	EBody BodyOf(const char* Hero, EFoe F);
	bool HeroBody(EBody B);
	// the name in AnimMapV06.csv ("@Drowned" for Mardun), or the kind's
	const char* NameOf(EBody B);

	// ---- the moments
	// Threat: a boss's big blow has found Arin, and he stands over him. Gather: the first part of a long tell, before the swing
	// itself. Turn: Veyr between two phases. Dodge: a boss's sidestep or leap out of the way
	enum class EMoment { None, Rest, RestHeavy, Spent, SpentShort, Chest, Stuck, Held, Broken, Guard, GuardBroken, Roar, Reach, Stop, Draw, Reload, Rise, Threat, Gather, Turn, Dodge, Count };
	const char* NameOf(EMoment M);

	// ---- a pose. Head: from its start, one after another. Stretch, Loop or Sway: whatever time is left between. Tail: counted
	// back from the end, so that the last frame falls on the last moment
	enum class ERole { Head, Stretch, Loop, Sway, Tail };
	struct Row
	{
		EBody Body;
		EMoment Moment;
		ERole Role;
		const char* Clip;
		float From, To, Rate; // seconds inside the clip, backwards if To is the smaller (a Loop starts at From, runs to To, goes on from 0)
		float BossRate;       // a tail's speed on a boss (0: the same): a raider is up in 0.35 to 0.4 s, a boss takes half a second
		float Blend;          // seconds from whatever he was doing into this part
		int Way = 0;          // 1: his second way of doing it, so that two men side by side need not do the same
	};
	const Row* Rows(int& N);

	struct Plan
	{
		static constexpr int Most = 5;
		const Row* R[Most] = {};
		int N = 0;
		bool bBoss = false;
		float Tempo = 1.f, Wait = 0.f, Beat = 0.f; // how fast he gets up; s before he goes down; how far into its round a loop begins (Vary)
		bool Empty() const { return N == 0; }
		int Way() const { return N > 0 ? R[0]->Way : 0; }
		float RateOf(int I) const { return R[I]->Role != ERole::Tail ? R[I]->Rate : Tempo * (bBoss && R[I]->BossRate > 0.f ? R[I]->BossRate : R[I]->Rate); }
		float Seconds(int I) const { return (R[I]->To > R[I]->From ? R[I]->To - R[I]->From : R[I]->From - R[I]->To) / RateOf(I); }
		float HeadSeconds() const;
		float TailSeconds() const;
		int Middle() const; // the part between, or -1
	};
	// what this body shows in this moment, or the nearest thing it has (spent short -> spent -> the short recovery; broken ->
	// held -> spent ...). Empty: nothing, he plays as he did
	Plan PlanOf(EBody B, EMoment M, bool bBoss, int Way = 0);  // (a second way that is not there: the first)
	Plan Exactly(EBody B, EMoment M, bool bBoss, int Way = 0); // only its own rows
	// two men kneeling and rising in step look like a show. Nth: his number and how often he has rested. Others: the clips that
	// foes near him have gone into a moment ago (Plan::R[0]->Clip): he takes the way nobody has just taken, else his own turn
	int WayOf(EBody B, EMoment M, bool bBoss, int Nth, const char* const* Others, int NOthers);
	// and no two quite alike in time: a moment later, up a little quicker, another beat of the loop. (Regular foes: a boss is
	// alone with Arin, and his windows were chosen for where they begin)
	void Vary(Plan& P, int FoeId, int Nth);

	// one pose under way, moved a frame at a time by the clock of the rest itself
	struct Frame
	{
		const Row* Part = nullptr; // null: nothing to show now (a short recovery waits for its moment; or it is over)
		float At = 0.f;            // seconds inside its clip
		float Blend = 0.f;
		bool bNew = false;         // another clip, or a jump inside this one: start it through the blend
	};
	struct Player
	{
		Plan P;
		int I = -1;
		float Pos = 0.f, Age = 0.f, Way = 0.f, Shown = 0.f, Due = -1.f; // (Due: how long the rest still ran, a frame ago)
		const char* Clip = nullptr;
		bool bOn = false;

		void Start(const Plan& In) { *this = Player(); P = In; bOn = In.N > 0; }
		void Stop() { bOn = false; I = -1; Clip = nullptr; }
		// another clip had the body meanwhile (he was struck): the next frame comes in through its blend again
		void Again() { Clip = nullptr; }
		// Dt since the last frame, Left: how long the rest still runs. Both in the player's seconds
		Frame Step(float Dt, float Left);
		bool Rising() const { return bOn && I >= 0 && P.R[I]->Role == ERole::Tail; }
		bool Low() const { return bOn && I >= 0 && P.R[I]->Role != ERole::Tail; }
		// another clip has the body for this frame: his time runs on
		void Wait(float Dt, float Left) { Age += Dt; Due = Left; }
		// his time was set longer in the middle of it (a hook, a chain, the bared tail burned again), and what he shows cannot
		// fill it: he is getting up already, or has nothing but that, or the part between would hardly move any more. He would
		// stand on one picture until his old ending fits again: a pose for the new time has to take its place (Anew)
		bool Outlived(float Left) const;
		// after a reel in the middle of it: down again only with time to be down, and then to get up
		bool GoesBack(float Left) const;
	};

	// ---- which one
	constexpr float SpentFrom = 1.15f;                       // a regular foe's rest from here on looks spent
	constexpr float BossShortFrom = 0.9f, BossSpentFrom = 1.15f;
	// the rest after a blow. T: how long it really is (the player's seconds). bHeavySwing: the heavy swing's clip was the last.
	// A boss is down only if the blow missed and was a big one: a string, a red one (bRed: one that is red only for him, Veyr's
	// sweep), or one whose rest is long (a perfect dodge). A big one that landed: he stands over Arin and roars
	EMoment PickRest(EFoe F, EBlow B, bool bString, bool bMissed, float T, bool bHeavySwing, bool bRed = false);
	bool Falls(EMoment M); // Spent or SpentShort: he goes down
	// a boss's strike runs on for half a second behind his blow. Out of it he goes down so long after the blow (a swing may have
	// its own: Swing::Fall), not from the stand he would be back in when it ends
	constexpr float FallFrom = 0.28f;
	// a stagger nobody gave a pose to (a chain, a full gauge, a broken guard): once his reel is over and this much is left
	constexpr float OwedFrom = 0.6f, HeldFrom = 2.2f;
	EMoment PickOwed(bool bBoss, float Left);
	// after a reel in the middle of a pose he goes back down with his getting up and this much more left. With less, but this
	// much, he takes his weapon up again where he stands. With more than what he did can fill (he was roaring over Arin, or
	// nocking an arrow, and a chain has bound him for five seconds): whatever fills it. None: he is as good as up
	constexpr float BackFrom = 0.3f;
	EMoment Back(EBody B, EMoment M, bool bBoss, bool bHeavySwing, float Left);
	bool Fills(const Plan& P, float Left); // time to be down in it and to get up again; or a getting up alone, about as long as that
	// a rest that is this much longer than it was a frame ago has been set anew. He may stand in one picture for StandMost of it
	constexpr float LongerBy = 0.1f, StandMost = 0.3f;
	EMoment Anew(EMoment M, bool bBoss, float Left); // an open chest, a stuck weapon, a broken guard stay what they are; else by its length now
	// the rest is over: out of the last of his getting up into his stand. (A clip's end is never quite the stand itself, and a
	// giant pulled into it in a seventh of a second jerks)
	constexpr float OverBlend(bool bBoss) { return bBoss ? 0.35f : 0.25f; }
	// a boss's roar at half his health: its own length, whatever a rest would be, and it waits until he is free
	constexpr float RoarS = 1.2f;
	// a long tell: he gathers, and the swing begins so long before the blow (Veyr's howl; the Shieldbearer's shield comes up
	// before it strikes). Worth it with GatherFrom left for the gathering
	constexpr float HowlSwingS = 0.6f, BashSwingS = 0.42f, GatherFrom = 0.25f;

	// ---- the swing on its blow
	struct Swing
	{
		EBody Body;
		bool bHeavy;          // the body's heavy key, else its strike key
		const char* Key;      // what the clip tables call it
		const char* Clip;
		float Down, Land, Length; // the stroke begins, it meets him, the clip ends (measured from the raw keys, not in the engine)
		float Fall = FallFrom;    // so long after the blow he may go down out of it: less where the blow itself has bent him double
		float LetGo = 0.f;        // the clip goes on into something else here (0: it ends by itself)
	};
	const Swing* Swings(int& N);
	// null: no numbers for this one, it plays as before (the archer's knife and draw, the drake's rider)
	const Swing* SwingOf(EBody B, EBlow W, bool bHeavy);
	struct SwingStart { float From = 0.f, Rate = 1.f, Blend = 0.06f; };
	// how long the stroke is seen. A body of Size times a man's swings slower, by the root of it: a giant's weapon that crosses
	// the picture in three frames has no weight
	float StrokeS(const Swing& S, float Size);
	// Lead: seconds until the blow counts
	SwingStart StartSwing(const Swing& S, float Lead, float Size = 1.f);
	// the clip's speed now: At inside the clip, Left until the blow counts (0 or less: it has, and he follows through)
	float SwingRate(const Swing& S, float At, float Left, float Size = 1.f);

	// ---- killed on his knees: he goes over from there (a death clip would stand him up first), turned about the point between his
	// feet. The way that brings his highest bone lowest, as 1.0.49 has it, is head first for one who leans forward: up to a metre of
	// him ended under the snow, and his legs stood in the air. So head and trunk stay on the ground as he turns; he takes the way in
	// which he lies lowest at the end, goes over just so far, and straight from the lean the last blow gave him (cm at size 1; degrees)
	struct Joint { float X = 0.f, Y = 0.f, Z = 0.f; bool bTrunk = false; }; // from that point, as he is shown, with the lean taken off
	int PartOf(const char* Bone);                                           // 2: head or trunk, 1: an arm or a leg, 0: neither (cloth, horns, helpers). In small letters
	struct Lean { float X = 0.f, Y = 0.f; float Deg() const; };             // how far, and where to
	struct Topple
	{
		static constexpr int Steps = 9;
		static constexpr float TrunkCm = 8.f, LimbCm = 45.f, KeepCm = 5.f;  // so high his spine lies; so deep a hand or a foot may go in; so much better another way must be than the one he leans
		static float Seconds(float Size);                                   // a giant falls slower, by the root of his size
		Lean From, To;
		float Raised[Steps] = {};
		Lean At(float Gone) const;                                          // 0: as the blow finds him, 1: he lies
		float Up(float Gone) const;                                         // cm
	};
	Topple ToppleOf(const Joint* J, int N, Lean From, Lean Away);           // Away: from the blow (length 1); he goes that way, against it or to a side

	// ---- on foot: the crouched walk of the hidden walk driver, for whoever comes on slowly or waits near him
	constexpr float ProwlMostMps = 2.8f, ProwlFromM = 5.5f;
	bool Prowls(EFoe F, float WantMps, float DistM, bool bHeldBack);
	// down into it and up again, held steady (his head is 40 cm lower in it: he must not bob). Slow for a moment, he goes down; a
	// short stop he waits out crouched; when he has to run he is up at once
	struct Prowl
	{
		static constexpr float DownS = 0.2f, UpS = 0.12f, StandS = 1.2f;
		bool bOn = false;
		float For = 0.f; // s: for how long it has been otherwise
		bool Step(bool bNow, float WantMps, float Dt); // bNow: Prowls() says so
	};
	// held back by the lesson: crouched, just out of reach, each paces to and fro where the lens sees him, never round behind a
	// player who is looking for a button (often only one raider is left), and never into the next one. Before he turns, and
	// after a while anyway, he stops with his blade low
	struct LessonPace
	{
		static constexpr float Mps = 1.8f, WalkS = 3.6f, StopS = 0.9f, LeastS = 1.1f;
		static constexpr float ArcDeg = 80.f, RoomDeg = 48.f, NearDeg = 18.f; // (18 degrees of their ring: 1.1 m, a body is 0.9 m wide)
		float Side = 0.f; // +1: to smaller angles round Arin, as the slide in TickChase
		float T = 0.f;    // s: into this walk or this stop
		bool bStop = false;
		// OffDeg: where he is round Arin, 0 straight beyond him as the lens sees it. LessDeg, MoreDeg: how far it is to the next
		// one on the side of the smaller and of the larger angles (360: nobody). Returns his slide, m/s
		float Step(float Dt, int FoeId, float OffDeg, float LessDeg, float MoreDeg);
	};
}
