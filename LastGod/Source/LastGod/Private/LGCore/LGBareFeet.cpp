// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// Bare feet on holy ground, the rule (LGCore/LGBareFeet.h). Every number is in its Plan.
#include "LGCore/LGBareFeet.h"

#include <cmath>

namespace LGCore
{
	namespace BareFeet
	{
		namespace { float Smooth(float U) { U = U < 0.f ? 0.f : U > 1.f ? 1.f : U; return U * U * (3.f - 2.f * U); } }

		EBoots BootsAt(bool bAltar, const Mandir::FScene& Temple, bool bShiva, const Shiva::FDarshan& Court, const Shiva::FWorld& W)
		{
			if (!bAltar) return EBoots::On;
			// from the laying's first picture until he takes them up: beside his blades
			if (Temple.LaidDown()) return EBoots::Threshold;
			if (!bShiva || !W.bOpen || Temple.Stage != Mandir::EStage::BladesTaken || Court.Act == Shiva::EAct::Done) return EBoots::On;
			if (Shiva::InCourt(W.X, W.Z)) return EBoots::Gate;
			// before the gate while its lens has him, and on his way out until the screen is black. (By where he stands too: a man
			// set down somewhere else since that lens's last step has left holy ground)
			const bool bFore = Shiva::OnTheWay(W.X, W.Z) && Shiva::Plan::FOf(W.Z) >= Shiva::Plan::ForeOutF;
			return bFore && Court.bAxis ? EBoots::Gate : EBoots::On;
		}

		bool PairShows(EBoots Where, const Shiva::FDarshan& Court)
		{
			return Where == EBoots::Threshold || (Where == EBoots::Gate && !Court.OnCrane());
		}

		FLain LainAt(ELain What)
		{
			const double Side = What == ELain::RightBlade ? 1.0 : -1.0, Back = Plan::BackDeg * 3.14159265358979323846 / 180.0;
			const bool bHammer = What == ELain::Hammer;
			FLain L;
			if (What == ELain::CourtHammer)
			{
				L.Near = { Shiva::Plan::BowAt.X - Plan::CourtHammerX, Shiva::Plan::BowAt.Z - Plan::CourtHammerAhead };
				L.Out = { 0.0, 1.0 };
				L.Edge = { -1.0, 0.0 };
				return L;
			}
			L.Near = { Side * (bHammer ? Plan::HammerX : Plan::BladeX), Mandir::Plan::ZOf(bHammer ? Plan::HammerF : Plan::BladeF) };
			L.Out = { Side * std::cos(Back), std::sin(Back) };
			L.Edge = { -Side * std::sin(Back), std::cos(Back) };
			return L;
		}

		bool FChange::Step(float Dt, EBoots Want, const FSeen& S)
		{
			constexpr float In = Plan::InSeconds, Dark = In + Plan::BlackSeconds, End = Dark + Plan::OutSeconds;
			const bool bHid = S.bBlack || S.bCard, bNew = !bAny || S.bCut || bHid || std::hypot(S.X - X, S.Z - Z) > Plan::JumpM;
			bAny = true;
			X = S.X;
			Z = S.Z;
			Dt = Dt > 0.f ? Dt : 0.f;
			// (a save that stands inside is bare behind the loading screen already. Should that go before his feet are built, its time being up: his boots until they are)
			if (S.bReady) bOwed = false;
			else if (bOwed && !S.bCard)
			{
				bOwed = false;
				Now = EBoots::On;
				return true;
			}
			if (Now == EBoots::On && !S.bReady && !S.bCard) Want = EBoots::On;
			// (another has the screen now: its fade goes on, ours is over)
			if (S.bOther || bHid) T = -1.f;
			if (T >= 0.f)
			{
				// it is not to be after all, or is to be once more: round, from as dark as it is
				if (Want == Now && T < In) T = Dark + Plan::OutSeconds * (1.f - T / In);
				else if (Want != Now && T > Dark) T = In * (1.f - (T - Dark) / Plan::OutSeconds);
				// (it stops in the black for a picture at least, however long the last one took)
				const bool bIn = T < In;
				T += Dt;
				if (bIn && T > In) T = In;
				if (T >= End) T = -1.f;
			}
			if (Want == Now) { WaitT = 0.f; return false; }
			if (bNew || (T >= In && T <= Dark))
			{
				Now = Want;
				bOwed = Now != EBoots::On && !S.bReady;
				WaitT = 0.f;
				if (T >= 0.f && T < In) T = Dark + Plan::OutSeconds * (1.f - T / In);
				return true;
			}
			if (S.bOther && (WaitT += Dt) < Plan::WaitMost) return false;
			if (T < 0.f) T = 0.f;
			return false;
		}

		float FChange::Black() const
		{
			if (T < 0.f) return 0.f;
			if (T < Plan::InSeconds) return Smooth(T / Plan::InSeconds);
			return 1.f - Smooth((T - Plan::InSeconds - Plan::BlackSeconds) / Plan::OutSeconds);
		}
	}
}
