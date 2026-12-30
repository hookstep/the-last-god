// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGCore/LGYield.h"

#include <algorithm>
#include <cmath>

namespace LGCore
{
namespace Yield
{
	namespace
	{
		struct FYieldNumber { const char* Name; float FNumbers::* At; };
		constexpr FYieldNumber YieldNumbers[] = {
			{ "standS", &FNumbers::StandS }, { "backMs", &FNumbers::BackMs }, { "backMostS", &FNumbers::BackMostS },
			{ "clearM", &FNumbers::ClearM }, { "seenM", &FNumbers::SeenM }, { "apartM", &FNumbers::ApartM }, { "edgeM", &FNumbers::EdgeM }, { "keepM", &FNumbers::KeepM },
			{ "pictureMost", &FNumbers::PictureMost }, { "pictureM", &FNumbers::PictureM }, { "leaveMs", &FNumbers::LeaveMs }, { "leaveMostS", &FNumbers::LeaveMostS },
			{ "drinkS", &FNumbers::DrinkS }, { "drinkM", &FNumbers::DrinkM }, { "drinkMostS", &FNumbers::DrinkMostS },
			{ "strikers", &FNumbers::Strikers }, { "gapStoryS", &FNumbers::GapStoryS }, { "gapWarriorS", &FNumbers::GapWarriorS }, { "gapGodslayerS", &FNumbers::GapGodslayerS },
			{ "potAwayM", &FNumbers::PotAwayM }, { "potWaitS", &FNumbers::PotWaitS }, { "potSeeM", &FNumbers::PotSeeM }, { "potReachM", &FNumbers::PotReachM }, { "potMs", &FNumbers::PotMs },
			{ "potWindS", &FNumbers::PotWindS }, { "potEveryS", &FNumbers::PotEveryS }, { "potHurtS", &FNumbers::PotHurtS }, { "potAgainS", &FNumbers::PotAgainS }, { "stepEveryS", &FNumbers::StepEveryS },
			{ "lostMs", &FNumbers::LostMs }, { "lostReachM", &FNumbers::LostReachM }, { "lostWindS", &FNumbers::LostWindS }, { "lostAgainS", &FNumbers::LostAgainS },
			{ "wildM", &FNumbers::WildM }, { "wildHurts", &FNumbers::WildHurts }, { "wildStaggerS", &FNumbers::WildStaggerS },
			{ "crustHeavies", &FNumbers::CrustHeavies }, { "crustSlow", &FNumbers::CrustSlow }, { "crustStickS", &FNumbers::CrustStickS },
			{ "fearM", &FNumbers::FearM },
		};
		float YieldDist(FPoint A, FPoint B) { return std::hypot(A.X - B.X, A.Z - B.Z); }
		// from P to the stretch between A and B
		float YieldToStretch(FPoint P, FPoint A, FPoint B)
		{
			const float X = B.X - A.X, Z = B.Z - A.Z, L = X * X + Z * Z;
			const float T = L <= 0.f ? 0.f : std::min(1.f, std::max(0.f, ((P.X - A.X) * X + (P.Z - A.Z) * Z) / L));
			return YieldDist(P, { A.X + X * T, A.Z + Z * T });
		}
	}

	bool SetNumber(FNumbers& N, const std::string& Name, float Value)
	{
		for (const FYieldNumber& Y : YieldNumbers) if (Name == Y.Name) { N.*Y.At = Value; return true; }
		return false;
	}
	std::vector<std::string> NumberNames()
	{
		std::vector<std::string> Out;
		for (const FYieldNumber& Y : YieldNumbers) Out.push_back(Y.Name);
		return Out;
	}
	float NumberOf(const FNumbers& N, const std::string& Name)
	{
		for (const FYieldNumber& Y : YieldNumbers) if (Name == Y.Name) return N.*Y.At;
		return -1.f;
	}
	float GapOf(const FNumbers& N, int Mode) { return Mode <= 0 ? N.GapStoryS : Mode == 1 ? N.GapWarriorS : N.GapGodslayerS; }

	// ---------------- giving up ----------------
	const char* StepName(EStep S)
	{
		static const char* Names[] = { "fights", "stands", "backs", "drinks", "crouches", "leaves", "gone" };
		return Names[static_cast<int>(S)];
	}

	bool FMan::GiveUp(int InOrder, bool bInDrink)
	{
		if (HasYielded()) return false;
		Nth = InOrder;
		bDrink = bInDrink;
		Go(EStep::Stands);
		return true;
	}

	void FMan::Tick(float Dt, const FNumbers& N, bool bOnFeet, bool bThere)
	{
		if (Dt <= 0.f) return;
		switch (Step)
		{
		case EStep::Stands:
			// (thrown or knocked down by that blow: his moment begins when he is up again)
			if (!bOnFeet) { Clock = 0.f; return; }
			if ((Clock += Dt) >= N.StandS) Go(EStep::Backs);
			return;
		case EStep::Backs:
			Clock += Dt;
			if (!bThere && Clock < (bDrink ? N.DrinkMostS : N.BackMostS)) return;
			Go(bDrink && bThere ? EStep::Drinks : EStep::Crouches);
			return;
		case EStep::Drinks:
			if ((Clock += Dt) >= N.DrinkS) Go(EStep::Crouches);
			return;
		case EStep::Leaves:
			if ((Clock += Dt) >= N.LeaveMostS || bThere) Go(EStep::Gone);
			return;
		case EStep::Crouches: Clock += Dt; return;
		default: return;
		}
	}

	void FMan::Settle() { if (Step == EStep::Stands || Step == EStep::Backs || Step == EStep::Drinks) Go(EStep::Crouches); }
	void FMan::Leave() { if (HasYielded() && Step != EStep::Leaves && Step != EStep::Gone) Go(EStep::Leaves); }

	std::vector<int> TooMany(const std::vector<FMan>& Men, int InPicture, int Most)
	{
		std::vector<int> Down;
		for (int I = 0; I < static_cast<int>(Men.size()); ++I)
			if (Men[I].At() == EStep::Crouches) Down.push_back(I);
		std::sort(Down.begin(), Down.end(), [&Men](int A, int B) { return Men[A].Order() < Men[B].Order(); });
		const int Over = std::max(0, InPicture - Most);
		if (static_cast<int>(Down.size()) > Over) Down.resize(Over);
		return Down;
	}

	// ---------------- where he crouches ----------------
	bool Inside(const std::vector<FPoint>& Shape, FPoint P)
	{
		bool bIn = false;
		for (size_t I = 0, J = Shape.size() - 1; I < Shape.size(); J = I++)
		{
			const FPoint &A = Shape[I], &B = Shape[J];
			if ((A.Z > P.Z) != (B.Z > P.Z) && P.X < (B.X - A.X) * (P.Z - A.Z) / (B.Z - A.Z) + A.X) bIn = !bIn;
		}
		return bIn;
	}

	float EdgeDist(const std::vector<FPoint>& Shape, FPoint P)
	{
		float Best = 1e9f;
		for (size_t I = 0, J = Shape.size() - 1; I < Shape.size(); J = I++) Best = std::min(Best, YieldToStretch(P, Shape[J], Shape[I]));
		return Best;
	}

	bool PlaceFor(const std::vector<FPoint>& Shape, FPoint Man, FPoint Arin, const std::vector<FKeep>& Keep, const FNumbers& N, FPoint& Out)
	{
		const float From = YieldDist(Man, Arin);
		float Best = 1e9f;
		for (int Ring = 0; Ring <= 6; ++Ring)
			for (int Way = 0; Way < (Ring ? 24 : 1); ++Way)
			{
				const float A = 6.2831853f * Way / 24.f, R = 1.2f * Ring;
				const FPoint P = { Man.X + std::cos(A) * R, Man.Z + std::sin(A) * R };
				const float ToArin = YieldDist(P, Arin);
				if (ToArin < N.ClearM || ToArin > N.SeenM) continue;
				if (!Shape.empty() && (!Inside(Shape, P) || EdgeDist(Shape, P) < N.EdgeM)) continue;
				// (never past Arin: no nearer to him on the way than he is now, or than the clear distance)
				if (YieldToStretch(Arin, Man, P) < std::min(From, N.ClearM) - 0.15f) continue;
				bool bClear = true;
				for (const FKeep& K : Keep) bClear = bClear && YieldDist(P, K.At) >= K.R;
				if (!bClear) continue;
				// a short way, and the edge rather than the middle
				const float Cost = R + (Shape.empty() ? 0.f : 0.6f * EdgeDist(Shape, P));
				if (Cost < Best - 1e-4f) { Best = Cost; Out = P; }
			}
		return Best < 1e9f;
	}

	// ---------------- a pot that stands alone ----------------
	EDid FPotJob::Tick(float Dt, const FNumbers& N, bool bPot, bool bStands, bool bReach, bool bFree, float EveryS)
	{
		if (Dt <= 0.f) return EDid::Nothing;
		Quiet = std::max(0.f, Quiet - Dt);
		if (Now == EAt::Waits)
		{
			// (the pot's own two seconds: they run while he is busy with something else, he only starts when he is free)
			Seen = bPot ? Seen + Dt : 0.f;
			if (!bFree || Quiet > 0.f || Seen < N.PotWaitS) return EDid::Nothing;
			Now = EAt::Goes;
			return EDid::Starts;
		}
		if (!bStands || !bFree) { Drop(); return EDid::GivesOver; }
		if (Now == EAt::Goes)
		{
			if (!bReach) return EDid::Nothing;
			Now = EAt::Winds;
			Clock = N.PotWindS;
			return EDid::Winds;
		}
		Clock -= Dt;
		if (Clock > 0.f) return EDid::Nothing;
		if (Now == EAt::Winds)
		{
			Now = EAt::Rests;
			Clock = std::max(0.05f, EveryS - N.PotWindS);
			return EDid::Strikes;
		}
		Now = EAt::Goes; // (he may have to follow it: another pot of the steps)
		return EDid::Nothing;
	}

	bool FPotJob::Struck(const FNumbers& N)
	{
		if (!Runs()) return false;
		Drop();
		Quiet = N.PotAgainS;
		return true;
	}
	void FPotJob::Drop() { Now = EAt::Waits; Clock = Seen = 0.f; }

	// ---------------- lost in steam ----------------
	EDid FLostJob::Tick(float Dt, const FNumbers& N, bool bLost, bool bReach, bool bFree)
	{
		if (Dt <= 0.f) return EDid::Nothing;
		if (Now == EAt::Waits)
		{
			if (!bLost) return EDid::Nothing;
			Now = EAt::Goes;
			return EDid::Starts;
		}
		// (a blow under way is struck to its end; he sees Arin again after it)
		if (!bLost && Now != EAt::Winds) { Now = EAt::Waits; return EDid::GivesOver; }
		if (!bFree) { Now = EAt::Goes; return EDid::Nothing; }
		if (Now == EAt::Goes)
		{
			if (!bReach) return EDid::Nothing;
			Now = EAt::Winds;
			Clock = N.LostWindS;
			return EDid::Winds;
		}
		if ((Clock -= Dt) > 0.f) return EDid::Nothing;
		if (Now == EAt::Winds)
		{
			Now = EAt::Rests;
			Clock = N.LostAgainS;
			return EDid::Strikes;
		}
		Now = EAt::Goes;
		return EDid::Nothing;
	}
}
}
