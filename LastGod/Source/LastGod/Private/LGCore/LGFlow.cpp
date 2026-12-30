// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGCore/LGFlow.h"
#include "LGCore/LGBook.h"
#include "LGCore/LGControlsWire.h"

namespace LGCore
{
	bool Flow::FirstPlay(bool bSwitch, bool bAutomated, bool bMenuBackdrop, int HudLessons, bool bTutorialDone, bool bRestartingFight)
	{
		return bSwitch && !bAutomated && !bMenuBackdrop && HudLessons == Wire::HudNewPlayer && !bTutorialDone && !bRestartingFight;
	}

	float Flow::FirstFightSeconds(float LoadSeconds, double StartZ, float SceneSeconds, float From)
	{
		const double Walk = StartZ - WellZ - UseReach;
		const float Opens = SceneFrom(From, SceneSeconds);
		return LoadSeconds + (Walk > 0.0 ? static_cast<float>(Walk) / JogSpeed : 0.f) + UseTapSeconds + (SceneSeconds - Opens) + HandOverSeconds;
	}

	float Flow::CardWaitLeft(float Elapsed, float Cap, int Left, int Built, bool bReads)
	{
		const float ToCap = Cap > Elapsed ? Cap - Elapsed : 0.f;
		if (bReads) return ToCap;
		if (Left <= 0) return 0.f;
		if (Built <= 0 || Elapsed <= 0.f) return ToCap;
		const float AtPace = static_cast<float>(Left) * Elapsed / static_cast<float>(Built);
		return AtPace < ToCap ? AtPace : ToCap;
	}

	float Flow::CardBar(float Was, float Elapsed, float Cap, int Left, int Most)
	{
		const float Built = Most > 0 ? 1.f - static_cast<float>(Left) / static_cast<float>(Most) : 0.f;
		const float Clock = Cap > 0.f ? Elapsed / Cap : 0.f;
		const float Now = Built > Clock ? Built : Clock;
		return Now <= Was ? Was : Now < 1.f ? Now : 1.f;
	}

	static std::string SceneKey(const char* What, const std::string& Sequence)
	{
		std::string S = Sequence.rfind("LS_", 0) == 0 ? Sequence.substr(3) : Sequence;
		if (S.empty()) return std::string();
		for (char& C : S) if (C >= 'A' && C <= 'Z') C = static_cast<char>(C - 'A' + 'a');
		return What + S;
	}

	std::string Flow::SkipKey(const std::string& Sequence) { return SceneKey("skip_", Sequence); }

	std::string Flow::SeenKey(int Part, const std::string& Sequence)
	{
		return Part >= 1 && Part <= LastSeenPart ? SceneKey("saw_", Sequence) : std::string();
	}

	const char* Flow::StageName(EStage S)
	{
		switch (S)
		{
		case EStage::Arrival: return "arrival";
		case EStage::Attack: return "attack";
		case EStage::Father: return FatherCheckpoint;
		case EStage::Awakening: return "awakening";
		case EStage::Trial: return "trial";
		case EStage::Gate: return "gate";
		case EStage::Ascent: return "ascent";
		case EStage::Boss: return "boss";
		case EStage::Altar: return AltarCheckpoint;
		case EStage::Complete: return "complete";
		}
		return "arrival";
	}

	Flow::EStage Flow::StageOfCheckpoint(const std::string& Checkpoint)
	{
		// (the stages a checkpoint is saved at, and lg.Start's words; the awakening and the ascent are never saved)
		for (EStage S : { EStage::Attack, EStage::Father, EStage::Trial, EStage::Gate, EStage::Boss, EStage::Altar })
			if (Checkpoint == StageName(S)) return S;
		return EStage::Arrival;
	}

	const char* Flow::CheckpointOfStage(EStage S)
	{
		switch (S)
		{
		case EStage::Trial: case EStage::Gate: case EStage::Boss: case EStage::Altar: return StageName(S);
		default: return StageName(EStage::Arrival);
		}
	}

	bool Flow::ShowsNextCard(bool bSwitch, bool bAutomated, int EndedPart, int NextPart, bool bCanPlayNext)
	{
		return bSwitch && !bAutomated && bCanPlayNext && EndedPart >= Book::FirstPart && NextPart > EndedPart && NextPart <= Book::LastPart;
	}

	std::string Flow::NextTitle(int NextPart)
	{
		const std::string Name = Book::PartName(NextPart);
		return Name.empty() ? std::string() : "Next \xC2\xB7 " + Name;
	}

	const char* Flow::NextHook(int NextPart)
	{
		// (each from the part's own opening lines: nothing the part does not say itself, no reveal it keeps for later)
		switch (NextPart)
		{
		case 2: return "Ashen Pass is still burning. At the well, only his father's hood.";
		case 3: return "The Cinderwood has not cooled in twenty-three years. Someone there has kept a fire for Arin.";
		default: return "";
		}
	}

	std::string Flow::NextBody(int NextPart)
	{
		const std::string Hook = NextHook(NextPart);
		return Hook.empty() ? std::string(NextKept) : Hook + "\n\n" + NextKept;
	}

	const char* Flow::NextArt(int NextPart)
	{
		switch (Book::ChapterOf(NextPart))
		{
		case 1: return "Ch1";
		case 2: return "Ch2";
		case 3: return "Ch3";
		case 4: return "Ep";
		default: return "";
		}
	}

	Flow::FBox Flow::NextArtBox(float ScreenW, float ScreenH, float Margin, float Drop, float PicW, float PicH)
	{
		const float Aspect = PicW > 1.f && PicH > 1.f ? PicW / PicH : 16.f / 9.f;
		FBox B;
		B.W = ScreenW * ArtShare;
		B.H = B.W / Aspect;
		if (B.H > ScreenH * ArtHighMax) { B.H = ScreenH * ArtHighMax; B.W = B.H * Aspect; }
		B.X = ScreenW * 0.5f - Margin - B.W;
		B.Y = -B.H * 0.5f + Drop;
		return B;
	}

	Flow::FBox Flow::CoverBox(float ScreenW, float ScreenH, float PicW, float PicH)
	{
		FBox B;
		B.W = ScreenW;
		B.H = ScreenH;
		if (PicW > 1.f && PicH > 1.f && ScreenW > 1.f && ScreenH > 1.f)
		{
			const float K = std::max(ScreenW / PicW, ScreenH / PicH);
			B.W = PicW * K;
			B.H = PicH * K;
		}
		B.X = (ScreenW - B.W) * 0.5f;
		B.Y = (ScreenH - B.H) * 0.5f;
		return B;
	}
}

int LGCore::Flow::CutLineAt(const float* At, const float* Seconds, int Count, float T)
{
	for (int I = Count - 1; I >= 0; --I)
		if (T >= At[I]) return T < At[I] + Seconds[I] ? I : -1;
	return -1;
}
