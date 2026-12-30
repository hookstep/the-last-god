// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// the death moment and the checkpoint choice. Now the killing blow plays out (slow motion, his fall, the lens pulling
// back, the colour draining under a vignette, the death sting) and a "YOU FELL" page asks: Try again ("Retry from last
// checkpoint" before) (the default), Choose checkpoint (any checkpoint of this chapter the player has reached) or
// Title. Engine-free so Tests/run-tests.sh checks it (Tests/LGDeathTests.cpp); ALGGameMode::TickDefeat and LGMenu.cpp
// use it.
#pragma once

#include "LGCore/LGMenuLayout.h"

#include <string>
#include <vector>

namespace LGCore::Death
{
	// ---- the moment: pure functions of the real seconds since the killing blow ----
	constexpr float SlowDilation = 0.25f; // the world at a quarter speed while he falls
	constexpr float SlowHold = 0.9f;      // until then, then eased back to full speed by SlowEnd
	constexpr float SlowEnd = 1.4f;
	constexpr float StingAt = 0.0f;       // the music's death sting (ULGMusicSubsystem::Defeat) with the blow
	constexpr float ScreenAt = 1.6f;      // the "YOU FELL" page (2.0 before: the lens and the colour end here)
	constexpr float MaxDesaturation = 0.85f;
	// the bots' path (no page): the 1.0.34 times, unchanged so their runs stay comparable
	constexpr float AutoFadeOutAt = 1.3f, AutoRespawnAt = 2.6f, AutoEndAt = 3.9f;
	// a retry from the page: the black fade in, short (the player already waited for the page)
	constexpr float RetryFadeIn = 0.45f;

	float Dilation(float T);     // SlowDilation .. 1
	float PullBack(float T);     // 0 .. 1: the lens backs off and rises over him
	float Desaturation(float T); // 0 .. MaxDesaturation
	float Vignette(float T);     // 0 .. 1 (the renderer maps it from the look's own vignette up to a heavy one)
	// true once, on the tick that crosses At (Prev < At <= T)
	inline bool Crossed(float Prev, float T, float At) { return Prev < At && T >= At; }
	inline bool ScreenDue(float T) { return T >= ScreenAt; }
	// the page is for players; automated runs (the move, chapter, QA, touch and music bots) keep the old automatic respawn
	// unless the death E2E asks for the page
	inline bool UseScreen(bool bAutomated, bool bQAWantsScreen) { return !bAutomated || bQAWantsScreen; }

	// ---- the checkpoints ----
	struct Checkpoint
	{
		std::string Id;    // the save's checkpoint id (Chapter I: a stage name; later chapters: the beat id)
		std::string Label; // what the chooser shows
	};
	// a chapter part's beat as the director reads it: its id, its objective (may be empty) and whether it is a checkpoint
	// (a "checkpoint" or a boss arena's "retry" spot)
	struct Beat
	{
		std::string Id, Objective;
		bool bCheckpoint = false;
		std::string Name = {}; // the place's own name for the chooser (the beat's "name"); "" = made from the objective
	};
	// an objective line in plain words: the timer and button marks dropped (" · {left} s", " · E", "(E)", "({n}/{total})")
	std::string Clean(const std::string& Objective);
	// a chooser label: the clean line cut at its first ": " or ". " and held to MaxLabel characters
	constexpr size_t MaxLabel = 44;
	std::string ShortLabel(const std::string& Objective);
	// the part's checkpoints in beat order, each by its own name ("Use the HAMMER: break the ice" stood there as
	// "Use the HAMMER"; every checkpoint of the chapters has one, Tests/LGDeathTests.cpp). Without a name: one with no objective (a boss's arena, a scene) takes the next
	// beat's line ("Mardun, the Drowned King"), else its id in words
	std::vector<Checkpoint> FromBeats(const std::vector<Beat>& Beats);
	// Chapter I (the village part, run by ALGGameMode's stages): the stages it saves at that the page offers, in order
	std::vector<Checkpoint> ChapterOne();
	// the save's key for a reached checkpoint: "<part>|<id>"
	std::string Key(int Part, const std::string& Id);
	// a checkpoint reached: into the save's list once (oldest dropped past MaxSeen)
	constexpr size_t MaxSeen = 256;
	void NoteSeen(std::vector<std::string>& Seen, int Part, const std::string& Id);
	// the checkpoints of this part the player may go back to: the ordered list, kept to the ones in Seen and the current
	// one, in order, each once; ids the part does not have are dropped
	std::vector<Checkpoint> Reached(const std::vector<Checkpoint>& Ordered, const std::vector<std::string>& Seen, int Part, const std::string& Current);

	// ---- the page ----
	constexpr const char* Title = "YOU FELL";
	constexpr const char* RowRetry = "Try again"; // ("Retry from last checkpoint" read as "all over again")
	constexpr const char* RowChoose = "Choose checkpoint";
	constexpr const char* RowTitle = "Title";
	constexpr const char* RowBack = "Back";
	constexpr const char* ChooserTitle = "Choose checkpoint";
	// Retry first (the default), Choose only when there are at least two checkpoints to pick from, Title
	// 1.0.50: bOnlyRetry: that row alone (OnlyRetry). 38 of 100 left on this page after their first defeat by Veyr
	std::vector<std::string> ScreenRows(size_t ReachedCount, bool bOnlyRetry = false);
	// at Veyr, the first two times he fells Arin (Defeats: 0 for a fall there); from the third on a player who is stuck sees
	// the way out, and so in every other place. Not on Godslayer (bFair)
	constexpr int OnlyRetryUntil = 2;
	inline bool OnlyRetry(bool bVeyr, bool bFair, int Defeats) { return bVeyr && bFair && Defeats <= OnlyRetryUntil; }
	// what the page says at Veyr instead of a tip: that DODGE will show itself (bLights: a touch screen where it does), or that
	// what he did to Veyr stays done; "" where the usual tip stands
	std::string VeyrBody(int PhaseReached, bool bLights);
	// the chooser: each reached checkpoint's label (the current one marked), then Back
	std::vector<std::string> ChooserRows(const std::vector<Checkpoint>& Reached, const std::string& Current);
	// what the page says under its rows
	std::string ScreenBody(const std::string& Tip);
	std::string ChooserBody();

	// big touch rows on the death pages: 64 dp, 22 sp, a wide column, the list a little lower than the other pages, the
	// title at 34 sp
	constexpr float BigRowDp = 64.f, BigTextSp = 22.f, BigColDp = 460.f, BigTitleSp = 32.f, BigTitleGapDp = 64.f;
	void BigLayout(MenuLayout::FLayout& L, int N, float W, float H);
	// (an iPhone 16: the whole page was laid out anew): the YOU FELL page and its chooser in one centred column (two or
	// three for a long chooser) inside the screen's safe area, the title above and the note below, all centred. Rows 56 dp,
	// never under 46 dp (44 pt on an iPhone); every row of a page at one text size. L.TitleY is the title's top, L.HintY the
	// note's top and L.HintPt its size (these pages draw no hint)
	struct FSafe { float L = 0.f, T = 0.f, R = 0.f, B = 0.f; }; // Slate units the island / notch and the home bar take
	constexpr float PageRowDp = 56.f, PageMinRowDp = 46.f, PageTextSp = 20.f, PageMinTextSp = 14.f, PageTitleSp = 28.f, PageBodySp = 15.f;
	constexpr float PageSideDp = 16.f, PageEdgeDp = 8.f, PageTitleGapDp = 16.f, PageBodyGapDp = 12.f, PageColDp = 460.f, PageBandGapDp = 8.f, PageMaxSideDp = 80.f, PageMaxEdgeDp = 32.f;
	// (an iPhone 16): the first-launch Graphics page in the same centred column. Its rows name a preset and
	// say what it does, so the column is wider
	constexpr float SetupColDp = 560.f;
	MenuLayout::FLayout PageLayout(int N, int BodyLines, float W, float H, float UnitsPerDp, const FSafe& Safe, float ColDp = PageColDp);
	// the one size for all of a page's rows: Pt, or smaller (never under MinPt) so the widest row (WidestAtPt at Pt) fits MaxW
	inline int SharedRowPt(int Pt, int MinPt, float WidestAtPt, float MaxW)
	{ return WidestAtPt <= MaxW || WidestAtPt <= 0.f ? Pt : std::max(MinPt, static_cast<int>(std::floor(static_cast<float>(Pt) * MaxW / WidestAtPt))); }
}
