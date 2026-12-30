// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGCore/LGMandir.h"

#include <algorithm>
#include <cmath>

namespace LGCore
{
	namespace Mandir
	{
		namespace
		{
			// metres on the ground from where he stands to a spot
			double Away(double X, double Z, const FSpot& S) { return std::hypot(X - S.X, Z - S.Z); }
			float Fill(float Held, float Needed) { return Held <= 0.f ? 0.f : Held >= Needed ? 1.f : Held / Needed; }
			// he stands downhill of the line f (uphill is -z). In z, against the line's own z: standing exactly where ConfineZ
			// holds him he is on the line, not past it
			bool Downhill(double Z, double F) { return Z > Plan::ZOf(F); }
			// the porch's button: on the porch floor (f PorchFrontF or more) within the bell's reach. The bell is rung
			// from here, and once the doors stand open the blades are laid from anywhere in it
			bool OnThePorch(double X, double Z) { return Away(X, Z, Plan::BellAt) <= Plan::BellReachM && !Downhill(Z, Plan::PorchFrontF); }
		}

		const char* EventName(EEvent E)
		{
			switch (E)
			{
			case EEvent::None: return "none";
			case EEvent::FireTaken: return "mandir_fire";
			case EEvent::FireOut: return "mandir_fire_out";
			case EEvent::LampCaught: return "mandir_lamp";
			case EEvent::Dropped: return "mandir_dropped";
			case EEvent::BellRung: return "mandir_bell";
			case EEvent::DoorsStarted: return "mandir_doors_start";
			case EEvent::DoorsOpen: return "mandir_doors_open";
			case EEvent::BladesLaid: return "mandir_blades_laid";
			case EEvent::BowBegun: return "mandir_bow";
			case EEvent::BowDone: return "mandir_bow_done";
			case EEvent::VoiceBegun: return "mandir_voice";
			case EEvent::Skipped: return "mandir_skip";
			case EEvent::RewardsGranted: return "mandir_rewards";
			case EEvent::BladesTaken: return "mandir_blades_taken";
			case EEvent::SthanBowBegun: return "sthan_bow";
			case EEvent::SthanBowDone: return "sthan_bow_done";
			case EEvent::SthanSkipped: return "sthan_skip";
			case EEvent::SthanRewardsGranted: return "sthan_rewards";
			case EEvent::SthanBellRung: return "sthan_bell";
			case EEvent::CowFeedBegun: return "sthan_cow_feed";
			case EEvent::CowFed: return "sthan_cow_fed";
			case EEvent::CowFeedDropped: return "sthan_cow_dropped";
			case EEvent::ChimeRung: return "mandir_chime";
			case EEvent::DiyaCaught: return "mandir_diya";
			case EEvent::ExitOpening: return "mandir_exit_open";
			case EEvent::ExitReached: return "mandir_exit";
			}
			return "?";
		}

		const char* StageName(EStage S)
		{
			switch (S)
			{
			case EStage::Idle: return "idle";
			case EStage::Carrying: return "carrying";
			case EStage::BellRung: return "bell_rung";
			case EStage::BladesLaid: return "blades_laid";
			case EStage::Complete: return "complete";
			case EStage::BladesTaken: return "blades_taken";
			}
			return "?";
		}

		void FEvents::Push(EEvent Kind, int Index)
		{
			if (Count == Capacity) { First = (First + 1) % Capacity; --Count; ++Lost; }
			FEvent& Slot = Q[(First + Count) % Capacity];
			Slot.Kind = Kind;
			Slot.Index = Index;
			++Count;
		}

		bool FEvents::Pop(FEvent& Out)
		{
			if (Count == 0) return false;
			Out = Q[First];
			First = (First + 1) % Capacity;
			--Count;
			return true;
		}

		bool LensPoints(ELens L, FLens& Out, double SthanGroundY)
		{
			switch (L)
			{
			case ELens::A1: Out = Plan::LensA1; return true;
			case ELens::V: Out = Plan::LensV; return true;
			case ELens::Pranam: Out = Plan::LensLay; return true;
			case ELens::Sthan:
				// (for a man on the bow spot; the game asks Sthan::BowLens with where he stands)
				Out = Sthan::BowLens({ Plan::SthanBowAt.X, Plan::SthanBowAt.Z, SthanGroundY }, SthanGroundY);
				return true;
			default: return false;
			}
		}

		FPoint FlameAt(int Index)
		{
			if (Index < 0 || Index >= NumLamps) return FPoint();
			return { Plan::LampAt[Index].X, Plan::LampAt[Index].Z, Plan::CourtFloorY + Plan::FlameUp };
		}

		ELineAt FLinePlace::Step(float Dt, const FSeen& S)
		{
			ClearFor = S.bTopHis ? 0.f : ClearFor + (Dt > 0.f ? Dt : 0.f);
			const bool bUse = S.bUse && !S.bUseHis, bLow = !S.bLowTaken && !S.bLowHis;
			if (!S.bTopHis && (At == ELineAt::Top || At == ELineAt::Nowhere || ClearFor >= BackSeconds || (!bUse && !bLow))) At = ELineAt::Top;
			else At = bUse ? ELineAt::OverUse : bLow ? ELineAt::Low : ELineAt::Nowhere;
			return At;
		}

		FPoint PromptAnchor(EOffer O, int Index)
		{
			switch (O)
			{
			case EOffer::Fire: return { Plan::EmberAt.X, Plan::EmberAt.Z, Plan::CourtFloorY };
			case EOffer::Lamp:
				if (Index < 0 || Index >= NumLamps) return FPoint();
				return { Plan::LampAt[Index].X, Plan::LampAt[Index].Z, Plan::CourtFloorY + Plan::BowlRimUp };
			case EOffer::Bell: return { Plan::BellAt.X, Plan::BellAt.Z, Plan::HallFloorY + Plan::PullRingUp };
			case EOffer::Blades: return { Plan::BladesAt.X, Plan::BladesAt.Z, Plan::HallFloorY };
			// (the bow stone's own floor, 4.4 m short of the murti: nothing is ever drawn on it)
			case EOffer::Bow: return { Plan::BowAt.X, Plan::BowAt.Z, Plan::HallFloorY };
			default: return FPoint();
			}
		}

		bool Calm(const FWorld& W)
		{
			// (a foe within 30 m: never; at exactly 30 m it is still too near, as the darshan's rule)
			return W.bVeyrDead && !W.bHeld && W.NearestFoeM > Plan::NoFoeWithinM;
		}

		bool FScene::CanTakeFire(const FWorld& W) const
		{
			// (with all seven lit there is nothing left to light: the fire is not offered again, and the bell needs none)
			return Stage == EStage::Idle && !BellMarked() && Calm(W) && Away(W.X, W.Z, Plan::EmberAt) <= Plan::FireReachM;
		}

		bool FScene::TakeFire(const FWorld& W)
		{
			if (!CanTakeFire(W)) return false;
			Stage = EStage::Carrying;
			Events.Push(EEvent::FireTaken);
			return true;
		}

		bool FScene::CanTapLamp(int Index, const FWorld& W) const
		{
			if (Index < 0 || Index >= NumLamps || !CarriesFire() || Act != EAct::None || LampLit(Index) || !Calm(W)) return false;
			return Away(W.X, W.Z, Plan::LampAt[Index]) <= Plan::LampReachM;
		}

		bool FScene::TapLamp(int Index, const FWorld& W)
		{
			if (!CanTapLamp(Index, W)) return false;
			Act = EAct::LampReach;
			T = 0.f;
			Reaching = Index;
			return true;
		}

		bool FScene::CanTapBell(const FWorld& W) const
		{
			// (from the porch floor: the bell's 2.0 m alone would take in courtyard floor three steps below the ring)
			// (any stage once the seven are lit: the wind may have taken the flame before he rang it, and the bell needs no fire)
			// (and only until its first strike lands, as its mark: 1.0.49, the porch fault. Up to the doors standing
			// fully open, 3.1 s on, the button still struck it again, with no mark on it and "The doors open" on the screen: E
			// pressed at the threshold turned him round to the bell behind him. From the first strike the porch's button is
			// the blades', once the doors stand open, and never the bell's)
			return BellMarked() && !BellStruck() && Act == EAct::None && Calm(W) && OnThePorch(W.X, W.Z);
		}

		bool FScene::TapBell(const FWorld& W)
		{
			if (!CanTapBell(W)) return false;
			Act = EAct::BellReach;
			T = 0.f;
			bStruck = false;
			return true;
		}

		bool FScene::CanLayBlades(const FWorld& W) const
		{
			// (at the threshold, or anywhere on the porch the bell was rung from)
			return Stage == EStage::BellRung && DoorsFullyOpen() && Act == EAct::None && Calm(W) && (Away(W.X, W.Z, Plan::BladesAt) <= Plan::BladesReachM || OnThePorch(W.X, W.Z));
		}

		bool FScene::LayBlades(const FWorld& W)
		{
			if (!CanLayBlades(W)) return false;
			Act = EAct::Laying;
			T = 0.f;
			return true;
		}

		bool FScene::BowOffered(const FWorld& W) const
		{
			return Stage == EStage::BladesLaid && Act == EAct::None && Calm(W) && Away(W.X, W.Z, Plan::BowAt) <= Plan::BowReachM;
		}

		FOffer FScene::Offer(const FWorld& W) const
		{
			FOffer O;
			if (CanTakeFire(W)) { O.Kind = EOffer::Fire; return O; }
			// (no two lamps' reaches overlap, and none overlaps the bell's or the blades': Tests/LGMandirTests.cpp)
			for (int I = 0; I < NumLamps; ++I)
				if (CanTapLamp(I, W)) { O.Kind = EOffer::Lamp; O.Index = I; return O; }
			// the bell and the blades' place are 1.2 m apart and both reaches hold him on the porch, but the two are never
			// offered together: the bell only before its first strike, the blades only once the doors stand fully open
			if (CanLayBlades(W)) { O.Kind = EOffer::Blades; return O; }
			if (CanTapBell(W)) { O.Kind = EOffer::Bell; return O; }
			if (BowOffered(W)) O.Kind = EOffer::Bow;
			return O;
		}

		bool FScene::Tap(const FWorld& W)
		{
			const FOffer O = Offer(W);
			switch (O.Kind)
			{
			case EOffer::Fire: return TakeFire(W);
			case EOffer::Lamp: return TapLamp(O.Index, W);
			case EOffer::Bell: return TapBell(W);
			case EOffer::Blades: return LayBlades(W);
			default: return false;
			}
		}

		void FScene::Hold(bool bDown)
		{
			// a press made inside the settle or the voice line may skip them; the bow's own hold, still down, never does
			if (bDown && !bHolding) bSkipPress = Act == EAct::BowSettle || Act == EAct::Voice;
			bHolding = bDown;
			if (!bDown) HoldT = 0.f;
		}

		void FScene::EndAct()
		{
			Act = EAct::None;
			T = 0.f;
			Reaching = -1;
			bStruck = false;
		}

		void FScene::AdvanceDoors(float Dt)
		{
			if (DoorT < 0.f || DoorT >= Plan::DoorsOpenAt) return;
			const float Before = DoorT;
			DoorT += Dt;
			if (Before < Plan::DoorsDelay && DoorT >= Plan::DoorsDelay) Events.Push(EEvent::DoorsStarted);
			if (DoorT >= Plan::DoorsOpenAt) { DoorT = Plan::DoorsOpenAt; Events.Push(EEvent::DoorsOpen); }
		}

		void FScene::Grant()
		{
			// once in a save, however the bow ended (its time, a skip, a foe)
			if (!bRewards) { bRewards = true; Events.Push(EEvent::RewardsGranted); }
			Stage = EStage::Complete;
			HoldT = 0.f;
			EndAct();
		}

		void FScene::Step(float Dt, const FWorld& W)
		{
			if (Dt < 0.f) return;
			// held (a menu, the world paused, the app in the background): nothing moves, and the hold is let go (its release
			// may never come: the menu takes the key, the phone drops the finger)
			if (W.bHeld) { bHolding = false; HoldT = 0.f; return; }
			const bool bOutside = Downhill(W.Z, Plan::GateInsideF);
			// he does not leave his blades behind. ConfineZ holds him inside the gate while they lie on the threshold; found
			// outside it all the same (a save restored with him out there, a level that let him through) they are his again
			// that frame, to be laid once more. (In the laying and in the bow the acts below see to it; complete, he takes
			// them as he leaves)
			if (Stage == EStage::BladesLaid && Act != EAct::BowSettle && Act != EAct::Voice && bOutside)
			{
				Stage = EStage::BellRung;
				HoldT = 0.f;
				Events.Push(EEvent::Dropped);
			}
			// the wind takes the flame, carried this far below the ember. Before the bell he is where he began, every lamp
			// he lit still lit, and takes the fire again; after it the doors are open and he goes on without the diya
			if (CarriesFire() && Downhill(W.Z, Plan::FireOutF))
			{
				if (Stage == EStage::Carrying)
				{
					// (every reach ends well above this line: none can be playing, and it is dropped if one is)
					if (Act != EAct::None) { Events.Push(EEvent::Dropped, Reaching); EndAct(); }
					Stage = EStage::Idle;
				}
				else bFireOut = true;
				Events.Push(EEvent::FireOut);
			}
			for (int I = 0; I < NumLamps; ++I)
				if (LampLit(I) && LampT[I] < Plan::LampRiseSeconds) LampT[I] = std::fmin(LampT[I] + Dt, Plan::LampRiseSeconds);
			AdvanceDoors(Dt);
			switch (Act)
			{
			case EAct::LampReach:
				// he walked off before the flame caught: the lamp stays dark
				if (Away(W.X, W.Z, Plan::LampAt[Reaching]) > Plan::LampDropM) { Events.Push(EEvent::Dropped, Reaching); EndAct(); break; }
				T += Dt;
				if (T >= Plan::ReachSeconds)
				{
					Lit = static_cast<uint8_t>(Lit | (1u << Reaching));
					// (its level counts from the catch, not from this frame's end)
					LampT[Reaching] = std::fmin(T - Plan::ReachSeconds, Plan::LampRiseSeconds);
					Events.Push(EEvent::LampCaught, Reaching);
					EndAct();
				}
				break;
			case EAct::BellReach:
				if (!bStruck && Away(W.X, W.Z, Plan::BellAt) > Plan::BellDropM) { Events.Push(EEvent::Dropped); EndAct(); break; }
				T += Dt;
				if (!bStruck && T >= Plan::StrikeAt)
				{
					bStruck = true;
					Events.Push(EEvent::BellRung);
					// the first strike: the doors, their clock from the strike itself. Later strikes only ring
					if (DoorT < 0.f)
					{
						// (rung with the flame already lost to the wind: he goes on without the diya, as after the bell)
						if (Stage == EStage::Idle) { Stage = EStage::BellRung; bFireOut = true; }
						else if (Stage == EStage::Carrying) Stage = EStage::BellRung;
						DoorT = 0.f;
						AdvanceDoors(T - Plan::StrikeAt);
					}
				}
				if (T >= Plan::ReachSeconds) EndAct();
				break;
			case EAct::Laying:
				// a foe came near: he is not held kneeling with one about, and the blades are still his (nor are they laid
				// with him outside the gate)
				if (!Calm(W) || bOutside) { Events.Push(EEvent::Dropped); EndAct(); break; }
				T += Dt;
				if (T >= Plan::LaySeconds) { Stage = EStage::BladesLaid; Events.Push(EEvent::BladesLaid); EndAct(); }
				break;
			case EAct::BowSettle:
			case EAct::Voice:
			{
				// a foe came near (or he is found outside the gate): he is given back at once and the rewards with him (a bow
				// begun is never lost)
				const bool bFoe = !Calm(W) || bOutside;
				bool bSkip = false;
				if (!bFoe && bHolding && bSkipPress) { HoldT += Dt; bSkip = HoldT >= Plan::HoldToSkip; }
				if (bFoe || bSkip)
				{
					if (bSkip) Events.Push(EEvent::Skipped);
					if (Act == EAct::BowSettle) Events.Push(EEvent::BowDone);
					Grant();
					break;
				}
				T += Dt;
				if (Act == EAct::BowSettle && T >= Plan::BowSettleSeconds)
				{
					Events.Push(EEvent::BowDone);
					// (no line to say: straight to the rewards)
					if (VoiceSeconds <= 0.f) { Grant(); break; }
					T -= Plan::BowSettleSeconds;
					Act = EAct::Voice;
					Events.Push(EEvent::VoiceBegun);
				}
				if (Act == EAct::Voice && T >= VoiceSeconds) Grant();
				break;
			}
			default:
				break;
			}
			// the bow's hold: on the stone, unbroken (off the stone, a foe near or the button up, it starts again)
			if (Act == EAct::None && Stage == EStage::BladesLaid)
			{
				if (bHolding && BowOffered(W))
				{
					HoldT += Dt;
					if (HoldT >= Plan::BowHoldSeconds)
					{
						Act = EAct::BowSettle;
						T = HoldT - Plan::BowHoldSeconds;
						HoldT = 0.f;
						bSkipPress = false;
						Events.Push(EEvent::BowBegun);
					}
				}
				else HoldT = 0.f;
			}
			// on the way out, past the place they lie: his blades are his again (the diya stays where he set it). A bell
			// reach of his ends first, unless he is already outside the gate
			if (Stage == EStage::Complete && Downhill(W.Z, Plan::BladesF) && (Act == EAct::None || bOutside))
			{
				Stage = EStage::BladesTaken;
				Events.Push(EEvent::BladesTaken);
			}
		}

		int FScene::LitCount() const
		{
			int N = 0;
			for (int I = 0; I < NumLamps; ++I) if (LampLit(I)) ++N;
			return N;
		}

		float FScene::LampLevel(int Index) const
		{
			return LampLit(Index) ? Fill(LampT[Index], Plan::LampRiseSeconds) : 0.f;
		}

		float FScene::DoorsOpen() const
		{
			return DoorsFullyOpen() ? 1.f : Fill(DoorT - Plan::DoorsDelay, Plan::DoorsSeconds);
		}

		bool FScene::BladesOnFloor() const
		{
			return (Act == EAct::Laying && T >= Plan::PropsAt) || Stage == EStage::BladesLaid || Stage == EStage::Complete;
		}

		bool FScene::Kneels() const
		{
			return (Act == EAct::Laying && T >= Plan::KneelAt) || Act == EAct::BowSettle || Act == EAct::Voice;
		}

		ELens FScene::Lens() const
		{
			switch (Act)
			{
			case EAct::Laying: return ELens::Pranam;
			case EAct::BowSettle: return ELens::A1;
			case EAct::Voice: return ELens::V;
			default: return ELens::Play;
			}
		}

		float FScene::BowFill() const
		{
			return Act == EAct::None && Stage == EStage::BladesLaid ? Fill(HoldT, Plan::BowHoldSeconds) : 0.f;
		}

		float FScene::SkipFill() const
		{
			return Act == EAct::BowSettle || Act == EAct::Voice ? Fill(HoldT, Plan::HoldToSkip) : 0.f;
		}

		bool FScene::WeaponsAllowed(const FWorld& W) const
		{
			if (BladesOnFloor() || CarriesFire()) return false;
			return Stage == EStage::Idle || Stage == EStage::BladesTaken || Downhill(W.Z, Plan::FOf(Plan::EmberZ));
		}

		double FScene::FarthestF() const
		{
			return Stage == EStage::BladesLaid || Stage == EStage::Complete ? Plan::StopF : Plan::DoorF;
		}

		double FScene::ConfineZ(double Z) const
		{
			// (uphill is -z: the furthest he may stand is the smallest z, the gate's inside line the largest)
			const double Far = Plan::ZOf(FarthestF()), Gate = Plan::ZOf(Plan::GateInsideF);
			if (Z < Far) return Far;
			return KeptInsideGate() && Z > Gate ? Gate : Z;
		}

		FSaved FScene::Save() const
		{
			FSaved S;
			S.Stage = static_cast<uint8_t>(Stage);
			S.Lamps = Lit;
			S.bRewards = bRewards;
			return S;
		}

		bool PastItBefore(const FSaved& Saved, int MandirVersion, bool bDarshanSeen, bool bDarshanAttempted, int Reached)
		{
			const bool bUnmarked = MandirVersion < SaveVersionNow && Saved.Stage == 0 && Saved.Lamps == 0 && !Saved.bRewards;
			return bUnmarked && (bDarshanSeen || bDarshanAttempted || Reached >= ChapterAfter);
		}

		FSaved DoneBefore()
		{
			FSaved S;
			S.Stage = static_cast<uint8_t>(EStage::BladesTaken);
			S.Lamps = AllLamps;
			S.bRewards = true;
			return S;
		}

		bool KeepFoeOff(double X, double Z, bool bMandir, bool bSthan, double& OutX, double& OutZ)
		{
			OutX = X;
			OutZ = Z;
			const FRect* Places[] = { bMandir ? &Plan::KeepOff : nullptr, bSthan ? &Plan::SthanKeepOff : nullptr };
			for (const FRect* Place : Places)
			{
				if (!Place || !Place->Has(X, Z)) continue;
				const FRect& R = *Place;
				// the nearest of the four edges, and past it
				const double ToX0 = X - R.X0, ToX1 = R.X1 - X, ToZ0 = Z - R.Z0, ToZ1 = R.Z1 - Z;
				const double Least = std::min(std::min(ToX0, ToX1), std::min(ToZ0, ToZ1));
				if (Least == ToX0) OutX = R.X0 - KeepOffMarginM;
				else if (Least == ToX1) OutX = R.X1 + KeepOffMarginM;
				else if (Least == ToZ0) OutZ = R.Z0 - KeepOffMarginM;
				else OutZ = R.Z1 + KeepOffMarginM;
				return true;
			}
			return false;
		}

		double BeforeTheScene(double Z) { return Z < Plan::KeepOff.Z1 ? Plan::KeepOff.Z1 : Z; }

		void FScene::Restore(const FSaved& S)
		{
			const float Voice = VoiceSeconds;
			*this = FScene();
			VoiceSeconds = Voice;
			Lit = static_cast<uint8_t>(S.Lamps & AllLamps);
			bRewards = S.bRewards;
			// (a stage this build does not know, from a later build's save: the lamps and the rewards say where he is)
			Stage = S.Stage < StageCount ? static_cast<EStage>(S.Stage) : EStage::Idle;
			// the rewards are the save's last word: given, the scene is done and never gives them again; not given, he has
			// not bowed, whatever the stage says, and bows for them
			if (bRewards && Stage < EStage::Complete) Stage = EStage::Complete;
			if (!bRewards && Stage >= EStage::Complete) Stage = EStage::BladesLaid;
			// the bell never rang with a lamp dark. (Lamps lit and the fire not in his hand is a save that can be: the wind
			// took the flame. And the diya is not saved: after the bell he has it again, the fire with it)
			if (Stage >= EStage::BellRung) Lit = AllLamps;
			for (int I = 0; I < NumLamps; ++I) if (LampLit(I)) LampT[I] = Plan::LampRiseSeconds;
			if (Stage >= EStage::BellRung) DoorT = Plan::DoorsOpenAt;
		}

		namespace Sthan
		{
			bool GivesCheckpoint(Flow::EStage Stage) { return Stage == Flow::EStage::Gate; }

			bool Calm(const FWorld& W)
			{
				return (W.Stage == Flow::EStage::Gate || W.Stage == Flow::EStage::Ascent) && !W.bHeld && W.NearestFoeM > Plan::NoFoeWithinM;
			}

			FPoint PromptAnchor(double GroundY)
			{
				return { Plan::SthanBowAt.X, Plan::SthanBowAt.Z, GroundY };
			}

			bool FBow::Offered(const FWorld& W) const
			{
				return !bDone && !bSettling && W.bBellRung && Calm(W) && Away(W.X, W.Z, Plan::SthanBowAt) <= Plan::SthanReachM;
			}

			void FBow::Hold(bool bDown)
			{
				if (bDown && !bHolding) bSkipPress = bSettling;
				bHolding = bDown;
				if (!bDown) HoldT = 0.f;
			}

			void FBow::Grant()
			{
				if (!bDone) { bDone = true; Events.Push(EEvent::SthanRewardsGranted); }
				bSettling = false;
				T = 0.f;
				HoldT = 0.f;
			}

			void FBow::Step(float Dt, const FWorld& W)
			{
				if (Dt < 0.f) return;
				if (W.bHeld) { bHolding = false; HoldT = 0.f; return; }
				if (bSettling)
				{
					// a foe came near (or the stage moved on): he is given back at once, the rewards with him
					const bool bCut = !Calm(W);
					bool bSkip = false;
					if (!bCut && bHolding && bSkipPress) { HoldT += Dt; bSkip = HoldT >= Plan::HoldToSkip; }
					T += Dt;
					if (!bCut && !bSkip && T < Plan::SthanSettleSeconds) return;
					if (bSkip) Events.Push(EEvent::SthanSkipped);
					Events.Push(EEvent::SthanBowDone);
					Grant();
					return;
				}
				if (bHolding && Offered(W))
				{
					HoldT += Dt;
					if (HoldT >= Plan::SthanHoldSeconds)
					{
						bSettling = true;
						T = HoldT - Plan::SthanHoldSeconds;
						HoldT = 0.f;
						bSkipPress = false;
						Events.Push(EEvent::SthanBowBegun);
					}
				}
				else HoldT = 0.f;
			}

			float FBow::BowFill() const
			{
				return bSettling || bDone ? 0.f : Fill(HoldT, Plan::SthanHoldSeconds);
			}

			float FBow::SkipFill() const
			{
				return bSettling ? Fill(HoldT, Plan::HoldToSkip) : 0.f;
			}

			void FBow::Restore(const FSaved& S)
			{
				*this = FBow();
				bDone = S.bDone;
			}
		}
	}
}
