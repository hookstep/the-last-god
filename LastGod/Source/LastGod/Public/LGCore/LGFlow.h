// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// the new player's first minutes and the moments between parts, engine-free so Tests/LGFlowTests.cpp checks them.
//   First play     a new install's first arrival (decided once, when the arrival begins): Arin starts closer to the well
//                  and the raid's scene opens at the chains, so the first fight comes about 20 s after launch
//   First raid     the raid of a player who has not finished the practice before it (no bot): its win is a good moment
//                  (LGReview), the one-time cards waiting for it
//   Raid guard     the first raid keeps the practice's floor to its end: a new player is never taken under a quarter of
//                  his health in it (the raiders attack and defend as ever)
//   Raid won       Chapter One's raid won: a checkpoint there (a quit no longer replays the raid and its practice) and
//                  the father's scene by itself a beat later (no walk back to him)
//   Next part      the end of a Book One part: a card with the next part's name, its hook line
//                  and a still from the game, Continue first (the progress is already saved)
//   Cold open      1.0.47: the raid's scene is the bell and the father's "(line)" (about 12 s, not 41.4), and a
//                  first play opens on it with no walk before it: the first input comes about 15 s after launch
//   Father taken   1.0.47: the awakening's narrator says he is taken, still breathing, and he is gone from the next shot on
// Each one has a switch (ALGGameMode: lg.FirstFightFast, lg.RaidWonAsk, lg.FirstRaidGuard, lg.RaidWonFlow, lg.NextPartCard,
// lg.ColdOpen, lg.FatherTaken)
#pragma once

#include <string>

namespace LGCore
{
	struct Flow
	{
		// ---- first play ----
		// the arrival of a new install's first play: a player (no bot, no title backdrop), the new player's screen
		// (LGCore::Wire::HudNewPlayer), the practice not yet finished, not a fight restarted after a defeat
		static bool FirstPlay(bool bSwitch, bool bAutomated, bool bMenuBackdrop, int HudLessons, bool bTutorialDone, bool bRestartingFight);
		// where the arrival places Arin (JS metres down the lane; the well is at 16 and USE reaches 3 m): 2 m short of USE,
		// so the stick is still needed and "Speak to Father" still comes from the player's own walk
		static constexpr double WellZ = 16.0, UseReach = 3.0;
		static constexpr double ArrivalZ = 27.0, FirstArrivalZ = 21.0;
		static double ArrivalStartZ(bool bFirstPlay) { return bFirstPlay ? FirstArrivalZ : ArrivalZ; }
		static constexpr float FirstRaidFrom = 0.f;
		// the time a scene opens at: From when it leaves at least MinSceneLeft seconds of the scene, else the start
		static constexpr float MinSceneLeft = 2.f;
		static float SceneFrom(float From, float Seconds) { return From > 0.f && From <= Seconds - MinSceneLeft ? From : 0.f; }
		// a scene's sequence may open past its start in the data itself ("from": the cold open is LS_C1_Attack from the
		// bell). The time asked by the game (RunScene's From) is used when it is later than that and leaves MinSceneLeft;
		// the data's own opening is the floor (an asked time out of range never replays the shots the data cut)
		static float SceneOpens(float Asked, float DataFrom, float Seconds)
		{
			const float A = SceneFrom(Asked, Seconds), D = SceneFrom(DataFrom, Seconds);
			return A > D ? A : D;
		}

		// ---- the film never far ahead of the scene ---- A scene has two clocks. The film (the sequence: its lenses,
		// their cuts) follows the world's time; the scene's own clock (the people's poses, the lines, what a scene does
		// at which second, its end) counts at most 0.1 s of a frame. So it may be ahead by FilmLeadMost and no more;
		// beyond that it is set back to the scene's clock plus that much, in the same frame. FilmLeadMost is by time,
		// not by frames, and shorter than the shortest kept shot (the forge's 1.3 s) less the longest step a film takes
		// in one frame at 2 pictures a second: a kept shot holds its lens over a cut that comes early (ULGCameraGuard),
		// no longer than that
		static constexpr float FilmLeadMost = 0.5f;
		// the limit that sets the film back is this much further out than the place it is set back to: the scene's
		// clock is a float added up frame by frame, the engine keeps the film as a whole picture and a part of one, so
		// the two drift by millionths of a second. Far above that rounding, far under what an eye sees
		static constexpr float FilmLeadSlack = 0.02f;
		static float FilmHeld(float FilmS, float SceneS) { return FilmS > SceneS + FilmLeadMost + FilmLeadSlack ? SceneS + FilmLeadMost : FilmS; }

		// ---- what a stage does in its scene goes by the scene's clock ----
		// The director counts at most SceneStepMost of a frame (lines, lenses, the carrying, the ash's cards), and the stage's own clock (the
		// kneel's hold, the roar, the ash's rise, "from the scene's end he is gone") takes the same step while its scene runs, so the two never
		// part on a slow phone. A frame of 0.1 s or less is counted whole
		static constexpr float SceneStepMost = 0.1f;
		static float SceneStep(bool bSwitch, bool bInScene, float Dt) { return bSwitch && bInScene && Dt > SceneStepMost ? SceneStepMost : Dt; }
		// Arin's kneel is a clip that plays by the world's time (down over AwakeningKneelDown, held from AwakeningKneelHoldAt): on
		// such a phone it would be over before the stage's clock holds it, and he would stand up between his father's lines. Where
		// the clip is more than KneelLeadSlack ahead of the stage's clock it is set back to it (seconds of the kneel, both). Never
		// forward, and never past the place it is held at
		static constexpr float KneelLeadSlack = 0.3f;
		static float KneelHeld(float ClipS, float StageS)
		{
			const float Want = StageS < AwakeningKneelHoldAt ? (StageS > 0.f ? StageS : 0.f) : AwakeningKneelHoldAt;
			return ClipS > Want + KneelLeadSlack ? Want : ClipS;
		}
		// the ash's cloud is taken away this long after FatherAshAt, by the stage's clock
		static float AshLasts(bool bCarried) { return AshGone + (bCarried ? 3.f : 1.f); }
		static bool AshOver(bool bSwitch, bool bCarried, float SinceAshAt) { return bSwitch && SinceAshAt > AshLasts(bCarried); }

		// ---- the cold open ----
		// The first fight should come soon. The raid's scene is the cold open, LS_C1_Attack from the bell to the father's last word: the bell
		// tolls over the pass (attack_04) and "(line)" (attack_05), then the fight. The father's other lines from the old scene are his in the
		// awakening (below)
		static constexpr float ColdOpenFrom = 20.67f; // the bell's shot (frame 620; attack_04 at 20.92)
		// It shows who gave Arin the burning blades. Where it cannot be shown the scene still ends at 32.3
		static constexpr float ColdOpenEnd = 37.8f;
		static constexpr float ColdOpenSeconds() { return ColdOpenEnd - ColdOpenFrom; }
		// a first play (FirstPlay) has no walk before it: the arrival hands straight to the raid at the raid's own spot, 3 m
		// from the well (ALGGameMode::BeginStage Attack puts a far Arin there too), once the loading gate is down. Everyone
		// else (a New Game after the practice, a replay, the bots) walks to the father and presses USE as before, and sees
		// the same short scene
		static bool ColdOpen(bool bSwitch, bool bFirstPlay) { return bSwitch && bFirstPlay; }
		static constexpr double ColdOpenZ = 19.0;
		// the first input of a first play: control returns as the scene ends (the practice's first prompt HandOverSeconds
		// later). ColdOpenTarget is counted from the village on screen (the loading gate down); from the process's launch
		// the load comes first
		static float ColdOpenInputSeconds(float LoadSeconds) { return LoadSeconds + ColdOpenSeconds(); }
		// 18, was 15: for who skips nothing the birth of the blades stands between the two (ColdOpenEnd). It is skipped with
		// the scene's own hold like everything before it
		static constexpr float ColdOpenTarget = 18.f;
		// the step keys sent with stage_reached (LGEventsRuntime::StageReached; a-z, 0-9 and _): the cold open began, a scene
		// skipped (its key from the scene's name), the father taken
		static constexpr const char* ColdOpenKey = "cold_open";
		// ("LS_C1_Awakening" -> "skip_c1_awakening"; Events::StageKey cleans and cuts it to 24 characters)
		static std::string SkipKey(const std::string& Sequence);
		// a scene of parts 1 to 3 seen to its end ("saw_c1_awakening"); empty for the later parts
		static constexpr int LastSeenPart = 3;
		static std::string SeenKey(int Part, const std::string& Sequence);
		static constexpr const char* TakenKey = "father_taken";

		// ---- a first play's wait is the beginning of the story (lg.WaitStory) ----
		// An Android phone's first start builds 500 to 750 graphics programs behind the loading card, 1 to 18 a second: three
		// phones of four were let in by the card's own limit (25 s) alone, and the scene's 12 s came on top. Of 117 new
		// Android players of 1.0.48, 58 had left before that first scene, half of them within 7 s of a black card. So the card
		// of a first play shows the village from its first second, with the wind and the bell, and where what is left of the
		// wait can hold it the narrator says the scene's own first line there ("(line)"). The scene then
		// opens on the father, 7.3 s nearer to the first input. A phone that is through sooner sees the whole scene, as before
		static bool WaitStory(int Switch, bool bAndroid, bool bColdOpenPending) { return bColdOpenPending && (Switch >= 2 || (Switch == 1 && bAndroid)); }
		static constexpr float CardLineFrom = 4.f;    // (the bell first; and by then the phone's pace is known)
		static constexpr float CardOpensAt = 28.f;    // the father's shot (frame 840), "(line)" 0.24 s into it
		static constexpr float CardLineRest = 0.4f;   // the words stay this long after the voice
		static constexpr float CardFade = 0.45f;      // the card's picture goes over into the scene's
		static constexpr const char* CardVoice = "attack_04";
		// the card's own clock. The loading gate's takes a map's load, or the time the app was away, in one frame: on that one the
		// bell rang three to five times within a tenth of a second after a load, and whoever came back found the narrator's line
		// over. Here the first frame is 0 (Was < 0) and no frame is worth more than half a second
		static constexpr float CardFrameMost = 0.5f;
		static float CardClock(float Was, float FrameSeconds) { return Was < 0.f ? 0.f : Was + (FrameSeconds < CardFrameMost ? FrameSeconds : CardFrameMost); }
		// how long the card still stands, as far as it can be known: what is left at the pace so far, and never past its limit
		// (nothing built yet: the limit. also while files are still being read (bReads): the programs do not know when that ends)
		static float CardWaitLeft(float Elapsed, float Cap, int Left, int Built, bool bReads = false);
		// he begins as soon as his whole line fits into it: the card never stands longer than it had to because of him
		static bool CardTells(float Elapsed, float WaitLeft, float LineSeconds) { return LineSeconds > 0.f && Elapsed >= CardLineFrom && WaitLeft >= LineSeconds; }
		// (and should the phone be through sooner than it looked, he is let finish)
		static bool CardHolds(float Elapsed, float LineAt, float LineSeconds) { return LineAt >= 0.f && Elapsed < LineAt + LineSeconds; }
		// when a card may go, once everything asked for is built. Any loading card: after half a second in which nothing was left to
		// build (what is still being loaded behind it may ask for more). A first play's card also looks at the loading itself, and once
		// nothing is being loaded either it need not wait that long: a fifth of a second is enough, in at least three pictures (a frame
		// counts for CardStillMost and no more, so that one long one does not stand for a calm nobody saw)
		static constexpr float GateCalm = 0.5f, CardCalm = 0.2f, CardStillMost = 0.07f;
		static constexpr float TrialEmptyFor = 3.f;   // nobody alive in the hunter's trial for so long: on to the gate (ALGGameMode::TickTrial)
		static float CardStill(float Was, float FrameSeconds, bool bNothingComes) { return !bNothingComes ? 0.f : Was + (FrameSeconds < CardStillMost ? FrameSeconds : CardStillMost); }
		// how many programs a card still waits for. With the list alone (lg.ListFirst): only for what was recorded of the first two minutes and
		// comes with the game, while it is being built under this card (ListMost, the most of it seen); what the map may need besides is built in play
		static unsigned CardWaitsFor(bool bListAlone, unsigned ListMost, unsigned ListLeft, unsigned MapLeft) { return bListAlone && ListMost > 0 ? ListLeft : ListLeft + MapLeft; }
		static bool CardMayGo(bool bFirstCard, float Clear, float Still) { return Clear >= GateCalm || (bFirstCard && Still >= CardCalm); }
		// the ember bar: what is built, never behind the clock (at its limit the card goes, whatever is left), never backwards
		static float CardBar(float Was, float Elapsed, float Cap, int Left, int Most);
		// the bell on the card: the second toll N (0, 1, ...) comes at, and how loud it is (low under his voice; the first tolls as
		// loud as the scene that follows: at 0.8 they were 6 dB over it, -9.9 against -15.7 LUFS in the app's own sound)
		static float CardTollAt(int N) { return N < 4 ? 0.4f + 2.7f * N : 8.5f + 5.4f * (N - 3); }
		static float CardTollLoud(float At, float LineAt, float LineSeconds) { return CardHolds(At, LineAt, LineSeconds) ? 0.2f : LineAt >= 0.f ? 0.34f : 0.42f; }
		// where the raid's scene opens: asked (lg.FirstRaidFrom), and on the father once the card has said the bell's line
		static float RaidOpens(float Asked, bool bTold) { return bTold && Asked < CardOpensAt ? CardOpensAt : Asked; }
		// two moments of a first play that are not steps of the story (LGEventsRuntime::MomentReached): the first picture after
		// the card, and his first own touch once the scene has given him the controls
		static constexpr const char* FirstLookKey = "first_look";
		static constexpr const char* FirstTouchKey = "first_touch";

		// ---- the awakening's length in its three parts (Arin, his father, the narrator), so that the scene ends with its
		// last line and not after a silent shot
		static constexpr float AwakeningSeconds = 41.5f;
		static constexpr float AwakeningNarrationAt = 33.85f;
		// Arin kneels at his side through the father's lines (shots 1-3; was 21 s) and roars as the ash rises (was 21.1 s).
		// He goes down over 1.0.46's 21 s, the same pose frame for frame through the first shots (stretched to 33.9 s his head
		// stood higher in his first close-up and left its frame), and the kneel is held still from 19.5 s, before its clip
		// ends and blends out, to the end of the father's lines
		static constexpr float AwakeningKneelSeconds = 33.9f;
		static constexpr float AwakeningKneelDown = 21.f;
		static constexpr float AwakeningKneelHoldAt = 19.5f;
		static constexpr float AwakeningRoarAt = AwakeningNarrationAt - 0.25f;
		// the ash rises from him a second into the narration (the "father_taken" step is sent then: the player heard it), and
		// from the scene's end his body is gone: the next shot is play, at the trial
		static constexpr float FatherAshAt = AwakeningNarrationAt + 1.0f;
		static constexpr float FatherTakenAt = AwakeningSeconds;
		// the scene comes out of black: for its first eight pictures or so Arin was still being posed and the lens for the two not
		// yet chosen (seen). Black for AwakeningBlack, then up to AwakeningFadeIn; the lens is chosen in between
		static constexpr float AwakeningBlack = 0.2f, AwakeningFadeIn = 0.6f, AwakeningLensAt = 0.1f;
		// a fade that begins above 1 is all black until it comes down to 1
		static constexpr float AwakeningFadeFrom = AwakeningFadeIn / (AwakeningFadeIn - AwakeningBlack);
		// the black ash of the narrator's words is seen: it closes over him, lifts, and leaves an empty place. In seconds from
		// FatherAshAt: thick enough to hide him, off the ground, gone
		static constexpr float AshCovers = 1.5f, AshLifts = 1.7f, AshGone = 5.6f;
		// how thick it is (0..1) and how high it has risen (metres)
		static float AshThick(float T)
		{
			const float In = T / 1.2f, Out = (AshGone - T) / 2.2f, K = In < Out ? In : Out;
			return K <= 0.f ? 0.f : K >= 1.f ? 1.f : K * K * (3.f - 2.f * K);
		}
		static float AshHigh(float T) { return T <= AshLifts ? 0.f : 0.85f * (T - AshLifts) * (T - AshLifts); }
		// only where the forge is not shown the same line goes over play as before (LGCore::Forge::SaidOverPlay). There
		// is no "say" behind the scene
		static constexpr const char* ForgingVoice = "awakening_05";
		// a scene line is kept when it begins at or after the opening time (a line cut in half is dropped, not half-heard)
		static bool KeepsLine(float LineAt, float From) { return LineAt + 0.01f >= From; }
		// (the scene audit's lip gate: Veyr's and Arin's boss lines restarted each other 17 frames running): the scene
		// line to show at a time, the latest begun whose window (At .. At + Seconds) still holds it, -1 for none. Lines in
		// order of At. A line once followed is never gone back to: the director had looked past the line it was showing for
		// one it was not, so two windows that overlapped swapped every frame and restarted both voices
		static int CutLineAt(const float* At, const float* Seconds, int Count, float T);
		// a scene starting over an in-play line still on screen ends that line when its voice is done (one still
		// speaking is let finish: cut, it would stop mid-word)
		static bool EndsPlayLineAtScene(bool bPlayLineUp, bool bVoicePlaying) { return bPlayLineUp && !bVoicePlaying; }
		// the first fight's time from launch, as the parts add up (seconds): the map's load, the walk to USE's reach at a jog,
		// the tap, the scene from its opening and the practice's hand-over (the practice waits 0.8 s after the scene)
		static constexpr float JogSpeed = 5.9f, UseTapSeconds = 1.f, HandOverSeconds = 0.8f;
		static float FirstFightSeconds(float LoadSeconds, double StartZ, float SceneSeconds, float From);
		static constexpr float FirstFightTarget = 20.f;

		// ---- the first raid ----
		// decided when the raid begins, before its practice can finish: a player (no bot) who has not finished the practice
		static bool FirstRaid(bool bAutomated, bool bTutorialDone) { return !bAutomated && !bTutorialDone; }
		// its win is a good moment (LGReview::GoodMoment), this many seconds after the last raider falls at the
		// earliest. A later raid, and a save past this point, keep the older moments: the end of the father's scene, a
		// boss down, Chapter One won
		static constexpr double RaidAskDelay = 2.0;
		static bool AsksAtRaidWon(bool bSwitch, bool bFirstRaid) { return bSwitch && bFirstRaid; }
		// while that moment waits and is this young, the one-time cards wait for it
		static constexpr double AskHoldsCardsFor = 12.0;
		static bool CardsWaitForAsk(bool bAskPending, double SinceMoment) { return bAskPending && SinceMoment < AskHoldsCardsFor; }

		// ---- the first raid's guard ----
		// the practice keeps a new player at a quarter of his health or more while it teaches; the rest of his first raid
		// now does too. A blow takes him no
		// lower than the floor, or than he already is when under it; nothing about the raiders changes
		static constexpr float FirstRaidFloor = 0.25f;
		static bool GuardsFirstRaid(bool bSwitch, bool bFirstRaid) { return bSwitch && bFirstRaid; }
		// the health left after a blow of Amount (ULGHealthComponent::ApplyDamage); Floor 0: no floor (every other body)
		static float AfterHit(float Health, float Amount, float Floor)
		{
			const float Low = Floor > 0.f ? (Floor < Health ? Floor : Health) : 0.f;
			const float Left = Health - Amount;
			return Left > Low ? Left : Low;
		}

		// ---- the raid won ----
		// the checkpoint written when the raid is won; a Continue from it opens on the Father stage (StartPlay), and his
		// scene follows by itself
		static constexpr const char* FatherCheckpoint = "father";
		// the father's scene by itself FatherBeat seconds of play after the win (the last raider's fall, the grief music;
		// counted while the loading gate is down and no scene runs), with no foe near. Never while a good moment waits
		// and is younger than AskWaitMax, nor within SceneAfterAsk of an ask (LGReview). Walking up to him (2 m) starts
		// it too, under the same wait; USE starts it at once, as before
		static constexpr float FatherBeat = 3.f;
		static constexpr double AskWaitMax = 10.0, SceneAfterAsk = 6.0;
		static bool FatherSceneWaitsForAsk(bool bAskPending, double SinceMoment, double SinceAsk)
		{
			return (bAskPending && SinceMoment < AskWaitMax) || SinceAsk < SceneAfterAsk;
		}
		static bool FatherSceneDue(bool bAuto, bool bNear, float Calm, bool bFoeNear, bool bCinematic, bool bAskPending, double SinceMoment, double SinceAsk)
		{
			return !bCinematic && !bFoeNear && !FatherSceneWaitsForAsk(bAskPending, SinceMoment, SinceAsk) && (bNear || (bAuto && Calm >= FatherBeat));
		}

		// ---- Chapter One's checkpoints ----
		// the stages of Chapter One in ELGStage's order (LGTypes.h; ALGGameMode static_asserts that the two line up). The save
		// names each by StageName (ALGGameMode::SaveChapterOne writes them)
		enum class EStage { Arrival, Attack, Father, Awakening, Trial, Gate, Ascent, Boss, Altar, Complete };
		static constexpr int StageCount = 10;
		// the father's body from the awakening's FatherTakenAt on, and at every later stage of Chapter One (a skipped
		// scene, a load at the trial, the gate, Veyr or the shrine): hidden, he was taken. Chapter II's dawn finds only his cowl
		static bool FatherGone(bool bSwitch, EStage S, float AwakeningTime)
		{
			return bSwitch && (S > EStage::Awakening || (S == EStage::Awakening && AwakeningTime >= FatherTakenAt));
		}
		static const char* StageName(EStage S);
		// the stage a saved Chapter One checkpoint opens on, in every load path (Continue, Chapter Select, the YOU FELL page's
		// choice, lg.Start, -devStart=): "attack", "father", "trial", "gate", "boss" and "altar"; any other word (the arrival,
		// one a later stage never saves, one from another build) opens the arrival, as before. A save written before 1.0.45
		// keeps its stage: "boss" still opens Veyr's fight
		static EStage StageOfCheckpoint(const std::string& Checkpoint);
		// the checkpoint the YOU FELL page calls the current one, from the last stage that saved one (ALGGameMode's
		// Checkpoint): the arrival (the raid's retry), the trial, the gate, Veyr, the shrine
		static const char* CheckpointOfStage(EStage S);
		// Veyr down, the shrine's stage saves a checkpoint, so a quit there no longer means fighting him again
		static constexpr const char* AltarCheckpoint = "altar";
		// where a load at a checkpoint past the hunter puts Arin, on the ground at JS (0, z), facing on up the path (JS yaw
		// pi): the gate's on the trial ground 9 m short of the seal, the crown ring in PULL's reach; the shrine's on the stone
		// path 6 m short of the ember, past Veyr's ground, inside the darshan's threshold and outside the ember's touch (a
		// darshan still owed follows after its settle, as when he walks up after Veyr). The trial and Veyr's fight place him
		// themselves
		static constexpr double GateZ = -5.0, EmberZ = -33.0;
		static constexpr double GateLoadZ = 4.0, AltarLoadZ = -27.0;
		static bool PlacesOnLoad(EStage S) { return S == EStage::Gate || S == EStage::Altar; }
		static double LoadZ(EStage S) { return S == EStage::Gate ? GateLoadZ : S == EStage::Altar ? AltarLoadZ : 0.0; }

		// ---- the next part ----
		// the card between two Book One parts: a later part opens next (never a second map of the same part, never Book
		// Two), for a player (no bot), and only when that part can be played (a part that is not here meets the
		// paywall instead, as before)
		static bool ShowsNextCard(bool bSwitch, bool bAutomated, int EndedPart, int NextPart, bool bCanPlayNext);
		// "Next Â· The Drowned Road"
		static std::string NextTitle(int NextPart);
		// the next part's hook, in the words of its own opening (2..10); "" for any other
		static const char* NextHook(int NextPart);
		// the text under the rows: the hook, then that the progress is kept
		static std::string NextBody(int NextPart);
		static constexpr const char* NextKept = "Your progress is saved. Continue now, or later from the title screen.";
		// the still beside it: the chapter card art of the Book chapter the next part belongs to (/Game/UI/Cards/T_Card_<key>)
		static const char* NextArt(int NextPart);
		static constexpr const char* ContinueRow = "Continue";
		static constexpr const char* TitleRow = "Title screen";
		// the anonymous steps (stage_reached keys): the card seen, and each choice
		static constexpr const char* CardKey = "next_card";
		static constexpr const char* ContinueKey = "next_continue";
		static constexpr const char* TitleKey = "next_title";
		// the still's box, in the menu's units from the screen's centre: ArtShare of the screen's width at most and ArtHighMax
		// of its height at most, the picture's own shape kept, its right edge Margin in from the screen's, centred on the
		// screen's middle line and pushed down by Drop (clear of the title)
		static constexpr float ArtShare = 0.42f, ArtHighMax = 0.56f;
		// the card's two short rows on a phone: a column this wide at most (48 dp tall, as every row), so their band never
		// reaches the still on a narrow screen
		static constexpr float RowsDp = 240.f;
		struct FBox { float X = 0.f, Y = 0.f, W = 0.f, H = 0.f; };
		static FBox NextArtBox(float ScreenW, float ScreenH, float Margin, float Drop, float PicW, float PicH);
		// a picture that fills the whole screen (a chapter card's): its own shape kept, the middle kept, what sticks out cut off; from
		// the screen's top left corner. A picture with no size takes the screen's shape
		static FBox CoverBox(float ScreenW, float ScreenH, float PicW, float PicH);
		// the text under the rows wraps Gap short of the still (from the rows' left edge), never narrower than MinWrap
		static float BodyWrapBeside(float BodyLeft, const FBox& Art, float Gap, float MinWrap)
		{
			const float W = Art.X - Gap - BodyLeft;
			return W > MinWrap ? W : MinWrap;
		}
	};
}
