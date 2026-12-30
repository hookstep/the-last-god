// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// what a foe thinks (LGCore/LGFoeBrain.h).
#include "LGCore/LGFoeBrain.h"

#include <algorithm>
#include <cstring>

namespace LGCore::FoeBrain
{
	namespace
	{
		constexpr float Pi = 3.14159265f;
		float Wrap(float Deg) { Deg = std::fmod(Deg, 360.f); return Deg > 180.f ? Deg - 360.f : Deg < -180.f ? Deg + 360.f : Deg; }
		float Smooth(float U) { return U <= 0.f ? 0.f : U >= 1.f ? 1.f : U * U * (3.f - 2.f * U); }
		const char* const Names[static_cast<int>(EBlow::Count)] = { "strike", "lunge", "heavy", "smash", "bash", "grab", "spray", "knife", "fire", "bolt_shot", "thorns", "slam", "sweep", "wave", "gale", "still", "bolt", "leap", "rush" };
	}

	EBlow BlowOf(const char* KindAttack, bool bLunge, bool bHeavy)
	{
		if (KindAttack && *KindAttack && std::strcmp(KindAttack, "None") != 0)
			for (int I = 0; I < static_cast<int>(EBlow::Count); ++I)
				if (!std::strcmp(KindAttack, Names[I])) return static_cast<EBlow>(I);
		return bHeavy ? EBlow::Heavy : bLunge ? EBlow::Lunge : EBlow::Strike;
	}
	const char* NameOf(EBlow B) { return B < EBlow::Count ? Names[static_cast<int>(B)] : "?"; }

	// ---- 2 ----
	bool IsRed(EBlow B, bool bBoss)
	{
		switch (B)
		{
		case EBlow::Heavy: case EBlow::Smash: case EBlow::Bash: case EBlow::Grab: case EBlow::Thorns: case EBlow::Slam: case EBlow::Wave: case EBlow::Gale: case EBlow::Bolt: case EBlow::Leap: case EBlow::RushBlow: return true;
		default: (void)bBoss; return false;
		}
	}
	ETell TellKind(EBlow B, bool bBoss, bool bString) { return IsRed(B, bBoss) ? ETell::Red : bString ? ETell::String : ETell::First; }
	float TellFloor(EMode M, ETell T)
	{
		return T == ETell::Red ? Pick(M, 0.95f, 0.85f, 0.75f) : T == ETell::String ? Pick(M, 0.60f, 0.55f, 0.50f) : Pick(M, 0.80f, 0.70f, 0.60f);
	}
	float Tell(EMode M, ETell T, float Old, float Clock, float Help)
	{
		const float C = Clock > 0.01f ? Clock : 1.f, H = Help > 1.f ? Help : 1.f;
		return std::max(Old, TellFloor(M, T) * C) * H;
	}
	float ContactAfter(EBlow B, float DistM)
	{
		switch (B)
		{
		case EBlow::Strike: case EBlow::Heavy: return 0.06f;
		case EBlow::Lunge: return 0.18f;
		case EBlow::Grab: case EBlow::Bash: return 0.24f;
		case EBlow::Fire: return 0.08f + LobFlight;
		case EBlow::WickBolt: return DistM / 26.f;
		default: return 0.08f;
		}
	}
	float Glow(float Elapsed, float TellS, float Contact)
	{
		const float F = std::max(0.f, FlashAt(TellS, Contact));
		if (Elapsed < F) return 0.4f + 0.3f * (F > 0.01f ? std::max(0.f, Elapsed) / F : 1.f);
		return Elapsed < F + FlashLasts ? 1.f : 0.7f;
	}
	float ClipSeconds(float Authored, float Tail, float Contact, float TellS)
	{
		const float Share = (Authored + Contact) / std::max(0.1f, Authored + Tail);
		return (TellS + Contact) / std::max(0.1f, Share);
	}

	// ---- 3 ----
	float RestFloor(EMode M, EFoe F, EBlow B, bool bString, bool bMissed)
	{
		if (F == EFoe::Boss) return bString || IsRed(B, true) ? Pick(M, 1.6f, 1.5f, 1.0f) : Pick(M, 1.0f, 1.0f, 0.8f);
		float R = Pick(M, 1.0f, 0.85f, 0.70f);
		if (B == EBlow::Thorns || B == EBlow::WickBolt) R = std::max(R, 1.3f);
		if (B == EBlow::Fire) R = std::max(R, 1.0f);
		if (F == EFoe::Rimeshell) R = std::max(R, 1.5f);
		if (bMissed)
		{
			if (B == EBlow::Lunge) R = std::max(R, 1.2f);
			if (B == EBlow::Bash || B == EBlow::Smash) R = std::max(R, 1.4f);
			if (B == EBlow::Grab) R = std::max(R, 1.5f);
		}
		return R;
	}
	float Rest(EMode M, EFoe F, EBlow B, bool bString, bool bMissed, bool bPerfect, float Old, float Clock, float Help)
	{
		const float C = Clock > 0.01f ? Clock : 1.f, H = Help > 1.f ? Help : 1.f;
		return (std::max(Old, RestFloor(M, F, B, bString, bMissed) * C) + (bPerfect ? PerfectRest * C : 0.f)) * H;
	}

	// ---- 1 ----
	float ClearGap(EMode M, int Alive, int Shooters)
	{
		// (two who shoot from out of reach leave him no opening of their own: the gap is longer by a quarter second)
		const float G = Pick(M, 1.25f, 1.05f, 0.90f) + (Shooters >= 2 ? 0.25f : 0.f);
		return Alive >= 6 && G > 1.f ? 1.f : G;
	}
	int GroupCap(EMode M, int Chapter, int HelpStep, int Alive)
	{
		// (Book Two, part 11 on, opens as Chapter III does: two)
		int C = Chapter <= 1 ? 1 : (Chapter == 8 || Chapter == 9 || Chapter == 10) && M != EMode::Story && Alive >= 5 ? 3 : 2;
		C -= HelpStep;
		return C < 1 ? 1 : C;
	}
	int StringBlows(EMode M, int Alive, int Old)
	{
		if (Alive >= 4) return 0;
		if (Alive == 3) return M == EMode::Story ? 0 : std::min(Old, 1);
		return Old;
	}
	bool StrikeBook::Fits(const Entry& X, float Clear, int Cap, bool bOverYounger) const
	{
		int Group = 1, Shooters = X.bShooter ? 1 : 0;
		float Lo = X.At, Hi = X.At;
		for (int I = 0; I < N; ++I)
		{
			const Entry& O = E[I];
			if (bOverYounger && !O.bStarted && O.Asked > X.Asked) continue;
			const float D = std::fabs(O.At - X.At);
			if (D > Pair) { if (D < (O.Foe == X.Foe ? Floor : Clear) - 1e-3f) return false; continue; }
			if (O.Foe == X.Foe || !O.bSeen || !X.bSeen || Turn(O.YawDeg, X.YawDeg) > PairArcDeg) return false;
			++Group;
			Shooters += O.bShooter ? 1 : 0;
			Lo = std::min(Lo, O.At);
			Hi = std::max(Hi, O.At);
		}
		return Hi - Lo <= Pair + 1e-3f && Group <= (Cap >= 3 && Shooters != 1 ? 2 : Cap);
	}
	float StrikeBook::Reserve(Entry X, float Clear, int Cap)
	{
		if (N >= Most) return -1.f;
		for (const float Last = X.At + LookAheadS; X.At <= Last; X.At += 0.05f)
		{
			if (!Fits(X, Clear, Cap, true)) continue;
			E[N++] = X;
			// the younger bookings it now stands too close to
			for (int I = 0; I < N; ++I)
			{
				if (E[I].bStarted || E[I].Asked <= X.Asked) continue;
				const Entry O = E[I];
				E[I] = E[--N];
				if (Fits(O, Clear, Cap)) { E[N++] = E[I]; E[I] = O; }
				else --I;
			}
			return X.At;
		}
		return -1.f;
	}
	void StrikeBook::Drop(int Foe) { int K = 0; for (int I = 0; I < N; ++I) if (E[I].Foe != Foe) E[K++] = E[I]; N = K; }
	void StrikeBook::DropWaiting(int Foe) { int K = 0; for (int I = 0; I < N; ++I) if (E[I].Foe != Foe || E[I].bStarted) E[K++] = E[I]; N = K; }
	void StrikeBook::Prune(float Now) { int K = 0; for (int I = 0; I < N; ++I) if (E[I].At > Now - 1.5f) E[K++] = E[I]; N = K; }
	void StrikeBook::Breathe(float S) { for (int I = 0; I < N; ++I) if (!E[I].bStarted) E[I].At += S; }
	int StrikeBook::Find(int Foe) const { for (int I = 0; I < N; ++I) if (E[I].Foe == Foe && !E[I].bStarted) return I; return -1; }
	void StrikeBook::Slide(int Foe, float At) { for (int I = 0; I < N; ++I) if (E[I].Foe == Foe && E[I].bStarted && E[I].At < At) E[I].At = At; }
	bool StrikeBook::Ask(const Entry& Me, float Now, float Lead, float ClearS, int Cap, float& WaitS)
	{
		int I = Find(Me.Foe);
		if (I >= 0)
		{
			// it stood still, or its tell grew: a moment it can no longer reach is let go
			const float Start = E[I].At - Lead;
			if (Start < Now - Late) { DropWaiting(Me.Foe); I = -1; }
			else if (Start > Now)
			{
				// the place in front may have come free (a foe that fell, or was struck out of its blow): move up
				Entry X = Me;
				X.At = Now + Lead;
				Entry Mine = E[I];
				E[I] = E[--N];
				if (Fits(X, ClearS, Cap)) { X.bStarted = true; E[N++] = X; WaitS = 0.f; return true; }
				Mine.YawDeg = Me.YawDeg;
				Mine.bSeen = Me.bSeen;
				if (Fits(Mine, ClearS, Cap)) { E[N++] = Mine; WaitS = Start - Now; return false; }
				I = -1; // it moved out of the pair it was booked for
			}
			else
			{
				Entry X = Me;
				X.At = std::max(E[I].At, Now + Lead);
				Entry Mine = E[I];
				E[I] = E[--N];
				(void)Mine;
				if (Fits(X, ClearS, Cap)) { X.bStarted = true; E[N++] = X; WaitS = 0.f; return true; }
				I = -1;
			}
		}
		Entry X = Me;
		X.At = Now + Lead;
		X.bStarted = false;
		const float At = Reserve(X, ClearS, Cap);
		if (At < 0.f) { WaitS = LookAheadS; return false; }
		WaitS = std::max(0.f, At - Lead - Now);
		if (WaitS <= 1e-3f) { if (const int Mine = Find(Me.Foe); Mine >= 0) E[Mine].bStarted = true; WaitS = 0.f; return true; }
		return false;
	}

	float StrikeBook::Claim(Entry X, float Clear, int Cap)
	{
		DropWaiting(X.Foe);
		if (N >= Most) { int K = 0; for (int I = 0; I < N; ++I) if (E[I].bStarted) E[K++] = E[I]; N = K; }
		X.bStarted = true;
		X.Asked = -1e9f; // (before everyone who only waits)
		return Reserve(X, Clear, Cap);
	}
	void StrikeBook::Landed(int Foe, float Now) { for (int I = 0; I < N; ++I) if (E[I].Foe == Foe && E[I].bStarted && E[I].At > Now) E[I].At = Now; }
	float ClearOfRoll(const StrikeBook::Entry& Me, StrikeBook Air)
	{
		if (Air.Fits(Me, StrikeBook::Floor, 2)) return Me.At;
		const float At = Air.Claim(Me, StrikeBook::Floor, 2);
		return At > Me.At ? At : Me.At;
	}

	Spot FlankSpot(int Index, int Side, float WaitedS)
	{
		// one at each side, one a little behind each, then nearer the front; one of them may stand at his back
		static constexpr float Off[6] = { 75.f, 95.f, 60.f, 100.f, 68.f, 85.f };
		const int I = Index < 0 ? 0 : Index;
		Spot S;
		// a slow prowl along the ring: he is never still. (Turned back at 60 and 100 degrees, not stopped there: cut off, the
		// second in the queue stood 1.2 s at a stretch and the third and fourth 1.6 s, which is the standing about)
		const float Saw = std::fmod(std::max(0.f, WaitedS), 3.2f) / 1.6f, Tri = Saw < 1.f ? Saw : 2.f - Saw;
		float Deg = Off[I % 6] + (Tri - 0.5f) * 40.f;
		if (Deg > 100.f) Deg = 200.f - Deg;
		if (Deg < 60.f) Deg = 120.f - Deg;
		S.YawDeg = (Side < 0 ? -1.f : 1.f) * Deg;
		S.RadiusM = FlankNear + (FlankFar - FlankNear) * static_cast<float>(I % 3) / 2.f;
		return S;
	}
	float FlankSpeed(float GapM) { return GapM > 2.5f ? 5.4f : GapM > 1.2f ? 3.6f : GapM > 0.4f ? 2.4f : ProwlMps; }
	float SlideApart(float DaRad, int FoeId, int OtherId)
	{
		const float D = std::fabs(DaRad);
		if (D >= SpreadRad) return 0.f;
		const float Away = DaRad > 0.f ? 1.f : DaRad < 0.f ? -1.f : FoeId < OtherId ? 1.f : -1.f;
		return Away * (SpreadRad - D) * SpreadGain;
	}
	Vec2 KeepApart(const Vec2& Me, const Vec2& Other)
	{
		const float X = Me.X - Other.X, Y = Me.Y - Other.Y, D = std::hypot(X, Y);
		if (D >= KeepFromM || D < 1e-3f) return {};
		const float M = KeepMostMps * std::min(1.f, (KeepFromM - D) / (KeepFromM - KeepBodyM)) / D;
		return { X * M, Y * M };
	}

	// ---- 4 ----
	EBoss BossOf(const char* Name)
	{
		static const struct { const char* N; EBoss W; } T[] = { { "Thornwarden", EBoss::Thornwarden } };
		if (Name) for (const auto& R : T) if (std::strstr(Name, R.N)) return R.W;
		return EBoss::None;
	}
	float BossReach(EBoss W, EBlow B)
	{
		switch (B)
		{
		case EBlow::Slam: return 4.6f;
		case EBlow::Sweep: return 5.2f;
		case EBlow::Wave: return 9.f;
		case EBlow::Gale: return 10.f;
		case EBlow::Thorns: return 10.f;
		case EBlow::Bolt: case EBlow::Still: return FarM;
		case EBlow::Leap: return 10.f;
		default: (void)W; return 2.8f;
		}
	}
	MoveList BossMovesAt(EBoss W, float D)
	{
		MoveList L;
		auto Add = [&](EBlow B) { if (L.N < 3 && D <= BossReach(W, B)) L.B[L.N++] = B; };
		const int Band = D < NearM ? 0 : D < MiddleM ? 1 : 2;
		if (D > FarM) return L;
		switch (W)
		{
		case EBoss::Thornwarden:
			if (Band == 0) { Add(EBlow::Slam); Add(EBlow::Sweep); } else Add(EBlow::Thorns);
			break;
		default: break;
		}
		return L;
	}
	void BossPicker::Tick(float Dt, float DistM)
	{
		Clock += Dt;
		SinceRanged += Dt;
		FarFor = DistM > NearM ? FarFor + Dt : 0.f;
	}
	bool BossPicker::MayReachOut(float DistM) const { return DistM > NearM && DistM <= FarM && FarFor >= FarAfter && SinceRanged >= RangedEvery; }
	bool BossPicker::Choose(EBoss W, float DistM, float Roll, float Roll2, EBlow& Out)
	{
		const MoveList L = BossMovesAt(W, DistM);
		if (L.N == 0) return false;
		EBlow Can[3];
		int N = 0;
		for (int I = 0; I < L.N; ++I) if (L.N == 1 || !(L.B[I] == Last && Row >= 2)) Can[N++] = L.B[I];
		int Best = 0;
		for (int I = 1; I < N; ++I) if (Used[static_cast<int>(Can[I])] < Used[static_cast<int>(Can[Best])]) Best = I;
		if (N > 1 && Roll < OtherChance) Best = (Best + 1 + static_cast<int>(Roll2 * static_cast<float>(N - 1))) % N;
		Out = Can[Best];
		Clock += 1e-3f;
		Used[static_cast<int>(Out)] = Clock;
		Row = Out == Last ? Row + 1 : 1;
		Last = Out;
		if (DistM > NearM) SinceRanged = 0.f;
		return true;
	}

	// ---- 5 ----
	RushPath RushPath::From(float DistM, float YawDeg, float FacingDeg, float Roll)
	{
		RushPath P;
		P.R0 = std::max(0.5f, DistM);
		const float Off = Wrap(YawDeg - FacingDeg), Side = Off >= 0.f ? 1.f : -1.f;
		// 90-100 degrees off his facing: at the edge of his sight, never behind his shoulders
		const float Goal = Side * (90.f + 8.f * std::min(1.f, std::max(0.f, Roll)));
		P.A0 = FacingDeg + Off;
		P.A1 = FacingDeg + Goal;
		// (measured along the way: long enough that he never runs faster than MostMps)
		float Pr = 0.f, Pa = 0.f, Peak = 0.f;
		P.Seconds = 1.f;
		P.At(0.f, Pr, Pa);
		for (int I = 1; I <= 40; ++I)
		{
			float R, A;
			P.At(I / 40.f, R, A);
			const float X = R * std::cos(A * Pi / 180.f) - Pr * std::cos(Pa * Pi / 180.f), Y = R * std::sin(A * Pi / 180.f) - Pr * std::sin(Pa * Pi / 180.f);
			const float Step = std::sqrt(X * X + Y * Y);
			Peak = std::max(Peak, Step * 40.f);
			Pr = R;
			Pa = A;
		}
		P.Seconds = std::max(ShortS, Peak / (MostMps * 0.98f));
		return P;
	}
	void RushPath::At(float T, float& DistM, float& YawDeg) const
	{
		const float U = std::min(1.f, std::max(0.f, T / std::max(0.01f, Seconds)));
		// in to the ring first, then round: a line that never crosses Arin
		const float S = 0.5f * U + 0.5f * Smooth(U);
		DistM = R0 + (R1 - R0) * S;
		YawDeg = A0 + (A1 - A0) * S;
	}

	// ---- 6 ----
	void HabitBook::Note(EAnswer A)
	{
		Ring[Head] = A;
		Head = (Head + 1) % Window;
		Count = std::min(Count + 1, Window);
		int G = 0, R = 0;
		for (int I = 0; I < Count; ++I) { G += Ring[I] == EAnswer::Guard ? 1 : 0; R += Ring[I] == EAnswer::Roll ? 1 : 0; }
		if (Now == EHabit::Guards && G < Off) Now = EHabit::None;
		if (Now == EHabit::Rolls && R < Off) Now = EHabit::None;
		if (Now == EHabit::None) Now = G >= On ? EHabit::Guards : R >= On ? EHabit::Rolls : EHabit::None;
	}
	void HabitBook::NoteString(int First3)
	{
		for (int I = 3; I > 0; --I) Strings[I] = Strings[I - 1];
		Strings[0] = First3;
		int Same = 0;
		for (int S : Strings) Same += S == First3 ? 1 : 0;
		bSame = Strings[3] >= 0 && Same >= 3;
	}
	void HabitBook::Tick(float Dt, float NearestM)
	{
		const int Was = static_cast<int>(FightS) % 7;
		FightS += Dt;
		SinceAnswer += Dt;
		SleepLeft = std::max(0.f, SleepLeft - Dt);
		const int Slot = static_cast<int>(FightS) % 7;
		if (Slot != Was) AwayFor[Slot] = 0.f;
		if (NearestM > 6.f) AwayFor[Slot] += Dt;
		float Away = 0.f;
		for (float A : AwayFor) Away += A;
		bRuns = Away >= 4.f - 1e-3f;
	}
	EHabit HabitBook::Ready(EMode M, bool bAllowed) const
	{
		if (!bAllowed || FightS < QuietStart || SleepLeft > 0.f || SinceAnswer < AnswerEvery(M)) return EHabit::None;
		// (never the same answer twice running: other blows come between, or twice the gap goes by)
		for (EHabit H : { bRuns ? EHabit::Runs : EHabit::None, Now, bSame ? EHabit::SameString : EHabit::None })
			if (H != EHabit::None && (H != LastAnswered || SinceAnswer >= 2.f * AnswerEvery(M))) return H;
		return EHabit::None;
	}
	void HabitBook::Answered(EHabit H) { LastAnswered = H; SinceAnswer = 0.f; }
	const char* HabitLine(EHabit H)
	{
		switch (H)
		{
		case EHabit::Guards: return "They have read your guard. Roll the red blow";
		case EHabit::Rolls: return "They have read your roll. Wait for the flash";
		case EHabit::Runs: return "They cut you off. Turn into the runner";
		case EHabit::SameString: return "They know that string. A heavy blow breaks the guard";
		default: return "";
		}
	}

	// ---- 7 ----
	float GaitMps(EFoe F, float D)
	{
		switch (F)
		{
		case EFoe::Drowned: return 2.6f;
		case EFoe::Shieldbearer: return D > 5.f ? 3.0f : 1.8f;
		case EFoe::Thornling: return 4.6f;
		case EFoe::Rimeshell: return D > 6.f ? 4.2f : 3.1f;
		default: return D > 4.5f ? 5.4f : 4.2f;
		}
	}
	float AttackFrom(EFoe F, EBlow B)
	{
		if (F == EFoe::Drowned && B == EBlow::Grab) return 3.8f; // (his burst covers 1.7 m before the hands close at 2.2 m)
		if (F == EFoe::Shieldbearer && B == EBlow::Bash) return 3.5f;
		if (B == EBlow::Lunge) return 4.1f;
		return 2.15f;
	}
	float TurnDegS(EFoe F) { return F == EFoe::Shieldbearer ? 120.f : 258.f; }

	bool ShelterAt(EFoe F, const Vec2& Arin, const Vec2& Shield, const Vec2& Me, Vec2& Out)
	{
		const float Dx = Shield.X - Arin.X, Dy = Shield.Y - Arin.Y, D = std::sqrt(Dx * Dx + Dy * Dy);
		if (D < 1.f) return false;
		const float Ux = Dx / D, Uy = Dy / D;
		// (the line from the place to Arin narrows towards him: wide enough where it passes the bearer)
		const float Side = ((Me.X - Arin.X) * -Uy + (Me.Y - Arin.Y) * Ux) >= 0.f ? 1.f : -1.f, W = Side * BesideShieldM * (D + BehindShieldM) / D;
		const float From = std::sqrt((D + BehindShieldM) * (D + BehindShieldM) + W * W);
		if (From < ShelterLeastM(F) || From > ShelterMostM) return false;
		Out = { Arin.X + Ux * (D + BehindShieldM) - Uy * W, Arin.Y + Uy * (D + BehindShieldM) + Ux * W };
		return true;
	}
	int InWay(const Vec2& A, const Vec2& B, const Vec2& P)
	{
		const float Dx = B.X - A.X, Dy = B.Y - A.Y, L = std::sqrt(Dx * Dx + Dy * Dy);
		if (L < 0.1f) return 0;
		const float Along = ((P.X - A.X) * Dx + (P.Y - A.Y) * Dy) / L, Off = ((P.Y - A.Y) * Dx - (P.X - A.X) * Dy) / L;
		if (Along < 0.f || Along > L || std::fabs(Off) >= BoltClearM) return 0;
		return Off >= 0.f ? 1 : -1;
	}
	int WillBeInWay(const Vec2& A, const Vec2& B, const Vec2& P, const Vec2& V)
	{
		for (float T : { 0.f, 0.25f, 0.5f, 0.75f }) if (const int S = InWay(A, B, { P.X + V.X * T, P.Y + V.Y * T })) return S;
		return 0;
	}

	// ---- 8 ----
	Step SeekStep(float BlindS, int Seed)
	{
		// legs of 3, 6, 9 ... s, one way and then the other
		int Leg = 0;
		float T = std::max(0.f, BlindS);
		while (T >= 3.f * static_cast<float>(Leg + 1) && Leg < 40) { T -= 3.f * static_cast<float>(Leg + 1); ++Leg; }
		const float Way = (Leg + Seed) % 2 ? -1.f : 1.f;
		return BlindS < SeekInAfter ? Step{ Way * 0.9f, 0.44f } : Step{ Way * 0.6f, 0.8f };
	}
	EMarkWork MarkState::Need(const MarkPlace& P)
	{
		const bool bTurns = P.bLine || P.ArcDeg < 179.f; // (a full ring looks the same from every side)
		auto Moved = [&P](const MarkPlace& O) { return std::sqrt((P.X - O.X) * (P.X - O.X) + (P.Y - O.Y) * (P.Y - O.Y)); };
		auto Turned = [&](const MarkPlace& O) { return bTurns ? std::fabs(Wrap(P.Yaw - O.Yaw)) : 0.f; };
		if (!bUp || P.bLine != At.bLine || P.ArcDeg != At.ArcDeg || std::fabs(P.SizeM - At.SizeM) > 0.01f || Moved(Traced) > TraceM || Turned(Traced) > TraceDeg)
		{
			bUp = true;
			At = Traced = P;
			return EMarkWork::Trace;
		}
		if (Moved(At) <= SlideM && Turned(At) <= SlideDeg) return EMarkWork::Glow;
		At = P;
		return EMarkWork::Slide;
	}
	Vec2 LobAt(const Vec2& Arin, const Vec2& Speed, int Lob)
	{
		const float V = std::sqrt(Speed.X * Speed.X + Speed.Y * Speed.Y);
		if (V < 0.5f) return Arin;
		const float Lead = std::min(MostLead, V * LobFlight + (IsCutOff(Lob) ? CutOffM : 0.f));
		return { Arin.X + Speed.X / V * Lead, Arin.Y + Speed.Y / V * Lead };
	}

	// ---- 9 ----
	bool HurtsFriends(EBlow B)
	{
		switch (B)
		{
		case EBlow::Bash: case EBlow::Smash: case EBlow::Slam: case EBlow::Sweep: case EBlow::Wave: case EBlow::Gale: case EBlow::Fire: case EBlow::WickBolt: return true;
		default: return false;
		}
	}
	bool FriendInBlow(EBlow B, float D, float Off)
	{
		switch (B)
		{
		case EBlow::Bash: return D < 1.9f && Off < 60.f;
		case EBlow::Smash: return D < SmashReachM && Off < 60.f;
		case EBlow::Slam: return D < 4.6f;
		case EBlow::Sweep: return D < 5.2f && Off < 70.f;
		case EBlow::Wave: return D < 9.f && Off < LaneHalfDeg;
		case EBlow::Gale: return D < 10.f && Off < LaneHalfDeg;
		case EBlow::Fire: return D < LobBlastM;      // (from where it lands)
		case EBlow::WickBolt: return D < 0.75f;
		default: return false;
		}
	}

	// ---- 11 ----
	HelpStep HelpFor(EMode M, int Deaths)
	{
		HelpStep H;
		if (M == EMode::Godslayer || Deaths < 3) return H;
		const bool bStory = M == EMode::Story;
		H.bNoHabits = true;
		H.Tells = bStory ? 1.15f : 1.07f;
		H.Rests = bStory ? 1.2f : 1.1f;
		if (Deaths >= 4) { H.ExtraOrbs = 1; H.FewerInGroup = bStory ? 1 : 0; }
		if (Deaths >= 5) { H.Tells = bStory ? 1.25f : 1.12f; H.FoeHealth = bStory ? 0.9f : 0.95f; }
		return H;
	}
	void HelpBook::Died(int Chapter, int Beat)
	{
		for (int I = 0; I < N; ++I) if (E[I].Chapter == Chapter && E[I].Beat == Beat) { ++E[I].Deaths; return; }
		if (N == Most) { for (int I = 1; I < N; ++I) E[I - 1] = E[I]; --N; }
		E[N++] = { Chapter, Beat, 1 };
	}
	bool HelpBook::Reached(int Chapter, int Beat)
	{
		int K = 0;
		for (int I = 0; I < N; ++I) if (E[I].Chapter == Chapter && E[I].Beat >= Beat) E[K++] = E[I];
		const bool b = K != N;
		N = K;
		return b;
	}
}
