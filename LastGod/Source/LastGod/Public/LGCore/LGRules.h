// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// the small rules of the save, the title menu and the phone build, engine-free so Tests/run-tests.sh checks
// them without the engine (LGSave, LGMenu, LGTouch and LGGameplay call these; they hold no copy of their own):
//   Reached          the furthest chapter a save has opened: replaying an earlier chapter keeps it
//   CarriesLockList  whether a save has a lock list of its own (a save no checkpoint has written yet has none)
//   MaxHealthWith    Arin's health with the Heartwood segments he has bound
//   ContinueRow      the title menu's Continue row (after the ending it says so)
//   NewGameGate      New Game with a save present asks once more before it erases it
//   PhoneFrameLimit  the phone build's frame limit (PhoneFrameRate: the player's 30 / 60)
//   GovernorStep     round 24: the frame-rate governor's step down (sags, heat) and back up
//   PhoneInput       a move's keyboard input (L, H, E, Q, F) in the phone's button names
//   Pages            a long text (the third-party notices) cut into pages a menu can show
#pragma once

#include <string>
#include <vector>

namespace LGCore
{
	// Part 2: Chapter IV, the Stormteeth
	constexpr int FirstChapter = 1, LastChapter = 10, Part1LastChapter = 3;
	// Book Two's parts follow Book One's (11 = Book Two Chapter I, 12 = Chapter II, 13 = Chapter III); they never move Book One's
	// reached chapter. BookTwoLastChapter: the last one that is in the game
	constexpr int BookTwoFirstChapter = 11, BookTwoLastChapter = 13;
	inline bool IsBookTwo(int Chapter) { return Chapter >= BookTwoFirstChapter; }
	// a Book Two chapter's name ("" for any other part): the one place it is written, read by the shop, the Continue row
	// and the reminder
	inline const char* BookTwoName(int Part) { return Part == 11 ? "The Glowing Stone" : Part == 12 ? "The Unwaking Sea" : Part == 13 ? "The Tamarind Coast" : ""; }
	// How far Book Two is open: a chapter begun is open, and a chapter finished opens the next one that is in the game.
	// Only ever grows. bFinished: this chapter's ending ("complete")
	int BookTwoReachedAfter(int BookTwoReached, int Chapter, bool bFinished);
	// The same for a save as it loads. One written by a build that ended at part 11 says 11 and stands at "complete", or has
	// "11|complete" among its CheckpointsSeen when he went back to an older part since: either opens the next chapter. The
	// same for a build that ended at part 12
	int BookTwoReachedOnLoad(int BookTwoReached, int Chapter, const std::string& Checkpoint, const std::vector<std::string>& CheckpointsSeen);

	// A save written by 1.0.4 or earlier has no Reached field (it loads as 1): the chapter it stands in is the furthest
	// it has opened
	int ReachedOnLoad(int Reached, int Chapter);
	// A checkpoint in NowChapter written over a save that stood in WasChapter
	int ReachedAfter(int Reached, int WasChapter, int NowChapter);

	// A save no checkpoint has written yet (New Game, Chapter Select on a fresh install) carries nothing: no locked
	// move, no upgrade, no sap. Its empty lock list is not "every move unlocked": the starting locks stand. Every
	// checkpoint writes either a locked move or the upgrade that unlocked the last one, so a written save is never empty
	bool CarriesLockList(int LockedMoves, int UpgradesOwned, int Sap);

	float MaxHealthWith(int HeartwoodSegments);

	// The last chapter's ending checkpoint: Continue from it replays that chapter. Part 1's ending (Chapter III
	// "complete", written by every 1.0.12 save that finished the game) now leads on into Chapter IV
	bool IsPartComplete(int Chapter, const std::string& Checkpoint);
	std::string ContinueRow(int Chapter, const std::string& Checkpoint);
	// Where Continue opens: a Part 1 ending goes on to Chapter IV's first checkpoint, a finished Book Two chapter to the next
	// one's (the last one that is in the game plays again from its start), anything else where it stands
	void ContinueTarget(int Chapter, const std::string& Checkpoint, int& OutChapter, std::string& OutCheckpoint);

	// a stage that waits out its scene's length on its own clock (Chapter I's awakening, 28 s; its ending) and the
	// player skips the scene: the clock is cut to the stage's short tail, never lengthened. (It ran on: after a skipped
	// awakening Arin walked free for up to 27 s with no objective, the kneel forced on him, before the trial began)
	constexpr float AwakeningSkipTail = 0.3f, EndingSkipTail = 3.f;
	inline float StageClockAfterSkip(float Left, float Tail) { return Left < Tail ? Left : Tail; }
	// a timed beat's clock ("limit", the {left} countdown) runs only in play: not through the scene that opens it
	// (the previous beat's exit scene took 15 of the 75 s on the first try; a retry, which has no scene, got them all).
	// A beat with no limit keeps counting through its scenes, as its "time" waits and hints always did
	inline bool BeatClockRuns(float BeatLimit, bool bInCutscene) { return !(BeatLimit > 0.f && bInCutscene); }
	// a skipped scene's (or a skipped line's) recorded voice fades out over this long, and the music's duck with it
	constexpr float SkipVoiceFade = 0.15f;
	// Part 2: each chapter's map ("L_Chapter7_LongHall"...) and its chapter data's name; Chapter II opens on the
	// village map (its dawn part) and Chapter X goes home to it ("chapter10"); 0 / "" for a map no chapter owns
	int ChapterOfMap(const std::string& MapName);
	std::string PartOf(const std::string& MapName, int Chapter);
	// the foe looks a part can dress, so a map warms only its own under the loading gate: its spawns' kinds ("kind":
	// "Raider" is the three raider variants, "Shield" the shieldbearer), plus Chapter I's stages' own foes (the raid's
	// raiders, the hunter's trial, Veyr), in the order first met, each once. Without bBosses the nine bosses are left
	// out: Veyr's look alone queued ~350 PSOs, 18 s of compiling on the Mali-G57 under the title screen's gate; a
	// boss's intro scene dresses its look on the scene's person, so its pipelines compile while the scene plays
	std::vector<std::string> FoeLooksOfPart(int Chapter, const std::string& PartJson, bool bBosses = true);
	bool IsBossLook(const std::string& Key);

	// The title menu's New Game row. With a save present the first pick only arms it (the row then says what the next
	// pick does); moving the selection, going back or reopening the menu disarms it
	struct NewGameGate
	{
		bool bArmed = false;
		// true: start the new game now
		bool Pick(bool bHasSave);
		void Disarm() { bArmed = false; }
		std::string Row() const;
		// the row as Pick() finds it, armed or not
		static bool IsRow(const std::string& Row);
	};

	// Config/DefaultDeviceProfiles.ini asks for the same number (t.MaxFPS); the user settings' frame limit replaces that
	// cvar whenever they are applied, so the game sets the limit there too
	constexpr float PhoneFrameLimit = 30.f;
	// Settings > Frame rate: 60 when asked for, else the 30 above
	float PhoneFrameRate(int Asked);

	// the frame-rate governor (heating and frame drops on mid-range phones). Fed one window of a few seconds
	// at a time: the frames per second it measured, the target (30 or 60) and the phone's thermal state (Android's
	// getThermalStatus: 0 none, 1 light, 2 moderate, 3 severe and up; -1 unknown). Two sagging windows in a row (under
	// 88% of the target) or a moderate thermal state step it down one; severe steps it down at once; eight good windows
	// in a row (96%+, cool) step it back up. Steps 0 (none) .. GovernorMaxStep; Bad and Good carry the run counts
	constexpr int GovernorMaxStep = 4;
	int GovernorStep(int Step, double Fps, double Target, int Thermal, int& Bad, int& Good);
	// soak: a phone (or the emulator) held back by its CPU gains nothing from fewer pixels: a sag-driven step
	// that has not raised the frame rate by 5% within three windows is given back and sags stop stepping (only heat
	// still steps down). Fed and updated each window: the memory of the last sag step
	struct GovernorMemory { double FpsBefore = 0.0; int Waited = 0; bool bNoGain = false; };
	int GovernorStepGuarded(int Step, double Fps, double Target, int Thermal, int& Bad, int& Good, GovernorMemory& Mem);
	// what a step costs: the screen percentage, and how many levels shadows, effects, post-processing and view distance
	// drop. Round 27 the first step cuts what costs draw calls, shadows and view distance, before pixels
	struct GovernorCut { int ScreenPercent; int Shadows; int Effects; int Post; int View; bool bForce30; };
	GovernorCut GovernorCutAt(int Step);
	// on a phone a small prop has a draw distance by its size, and the smallest cast no shadow (a cup, a stone, a
	// lantern). One rule on what is seen: a prop is drawn until it stands under
	// Share per cent of the picture's height through the game's own lens; 8 m of radius and over, the ground and the cliffs
	// are always drawn. ViewScale: the engine's own factor on every draw distance (r.ViewDistanceScale), taken out again
	constexpr float PlayLensTall = 52.f; // degrees, the picture's height (LGCameraRig.h Fov)
	constexpr float AlwaysDrawnRadius = 800.f;
	float PhoneDrawDistance(float BoundsRadius, float Share, float ViewScale = 1.f);
	// (lg.CullKeepUsed): at the low end's larger shares a lantern to be broken would go at 3 to 5 m and a hook's ring
	// at 10, though the chain takes it from 14 to 16; at an iPhone's 2 per cent its flame still went at 5.6 m, and the
	// cage looked unlit.
	float UsedDrawDistance(float BoundsRadius, float DrawDistance);
	// each prop is measured once, as it stands when the map starts. A small piece that play shows, carries or lets grow later
	// stands hidden then, or next to nothing, and that says nothing about how it will be seen: the flame in his hand went at 2 to 3 m
	// on a weak phone, whose lens is 3.4 m and more from it, the icicle of a riddle's first hint at 9 cm. False: such a piece, drawn
	// as far as what he uses (UsedDrawDistance)
	constexpr float SmallPiece = 30.f, NoSizeYet = 1.f; // cm of radius
	bool PhoneMeasures(float BoundsRadius, bool bShownAtStart);
	bool PhoneShadowless(float BoundsRadius, bool bStandsAlone = false); // (a pot stands alone on open ground, a hand's breadth under the size: without a shadow it floats)

	// the share of the shadow's reach over which its end fades, as a look states it (part 8: the last 0.3), made ready for an engine
	// that multiplies it (r.Shadow.CSMShadowDistanceFadeoutMultiplier: 1, on iPhone and iPad 2.5: 0.3 faded there from 10 m of 40 on)
	float ShadeSoftEnd(float Share, float EngineTimes);

	std::string PhoneInput(const std::string& Input);

	// Text in pages of at most MaxLines lines. A line that is only a form feed ends the page there; otherwise a page
	// ends at a blank line when it has one in its second half, so a paragraph is not cut where that can be helped. No
	// page starts or ends with blank lines, none is empty
	std::vector<std::string> Pages(const std::string& Text, int MaxLines);

	// Veyr's numbers, 1.0.26's (bHard false)
	// and 1.0.27's. Health is a multiplier on the spawn health; times in seconds; damage in Arin's health points
	struct VeyrTuning { float HealthScale, Damage, HeavyDamage, Windup, Recover, PoiseAfterStagger; bool bFollowUp, bFireNeedsPoise; float LungeReach, LungeAfter; };
	VeyrTuning VeyrTuningFor(int Phase, bool bHard);
}
