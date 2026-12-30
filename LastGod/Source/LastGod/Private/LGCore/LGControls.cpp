// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGCore/LGControls.h"
#include "LGCore/LGRuleWord.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <sstream>

namespace LGCore
{
namespace Controls
{
	bool DiscShowsAction(ETouch B, const char* Action, bool bHeavyDisc, bool bBlockDisc)
	{
		if (!Action) return false;
		// (in any spelling: the action's name comes from the game, LGCore/LGRuleWord.h)
		const auto Is = [Action](const char* W) { return SameWord(Action, W); };
		switch (B)
		{
		case ETouch::Attack: return Is("IA_Light") || (Is("IA_Heavy") && !bHeavyDisc);
		case ETouch::Heavy: return bHeavyDisc && Is("IA_Heavy");
		case ETouch::Dodge: return Is("IA_Roll") || (Is("IA_Guard") && !bBlockDisc);
		case ETouch::Block: return bBlockDisc && Is("IA_Guard");
		case ETouch::Fire: return Is("IA_Surge");
		case ETouch::Context: return Is("IA_Pull") || Is("IA_Use") || Is("IA_Jump");
		case ETouch::Fury: return Is("IA_Fury");
		case ETouch::Jump: return Is("IA_Jump");
		case ETouch::Pull: return Is("IA_Tether") || Is("IA_Pull") || Is("IA_Use"); // the one interact button
		case ETouch::Use: return Is("IA_Use");
		case ETouch::Look: return Is("IA_FreeLook");
		case ETouch::Weapon: return Is("IA_Swap");
		default: return false;
		}
	}

	const char* ButtonName(ETouch B)
	{
		switch (B)
		{
		case ETouch::Attack: return "ATTACK";
		case ETouch::Dodge: return "DODGE";
		case ETouch::Fire: return "FIRE";
		case ETouch::Context: return "CONTEXT";
		case ETouch::Fury: return "FURY";
		case ETouch::Pause: return "PAUSE";
		case ETouch::Heavy: return "HEAVY";
		case ETouch::Block: return "BLOCK";
		case ETouch::Jump: return "JUMP";
		case ETouch::Pull: return "PULL";
		case ETouch::Use: return "USE";
		case ETouch::Look: return "EYE";
		case ETouch::Weapon: return "HAMMER";
		default: return "?";
		}
	}

	const std::vector<ButtonDef>& Layout()
	{
		// the thumb rests on ATTACK; DODGE inward along the arc, FIRE above between them, PULL above at the edge (where the
		// old context button sat), USE inward of FIRE, JUMP inward of DODGE, FURY (the small one) just inward-above ATTACK. all seven
		// always drawn in these places (dimmed when idle); at 80-140%, on 16:9 to 21:9, mirrored or not, with or without
		// the extras: rims 40+ units apart, on screen, above the bottom band, clear of pause and out of the stick zone
		// (found by a search over exactly those rules; run-controls-tests.sh checks them)
		static const std::vector<ButtonDef> L = {
			{ ETouch::Attack, -230.f, -230.f, 200.f },
			{ ETouch::Dodge, -480.f, -205.f, 156.f },
			{ ETouch::Fire, -336.f, -497.f, 160.f },
			{ ETouch::Pull, -129.f, -620.f, 160.f },
			{ ETouch::Jump, -681.f, -198.f, 144.f },
			{ ETouch::Fury, -82.f, -412.f, 148.f },
			{ ETouch::Pause, -64.f, 64.f, 64.f },
			// EYE (free look) high on the camera side, above JUMP and left of the extras' places: the right thumb
			// reaches it from the drag without leaving the camera half (found by the same search, extras on and off)
			{ ETouch::Look, -720.f, -640.f, 146.f },
			// HAMMER (the Warden's hammer, once it is Arin's) between DODGE and FIRE, beside ATTACK
			{ ETouch::Weapon, -560.f, -420.f, 120.f },
			// off unless the player turns them on: HEAVY between FIRE and FURY, BLOCK beyond FURY
			{ ETouch::Heavy, -484.f, -641.f, 136.f },
			{ ETouch::Block, -960.f, -674.f, 136.f },
		};
		return L;
	}

	static float Clamp(float V, float A, float B) { return std::min(B, std::max(A, V)); }

	bool Taught(unsigned Mask, ETouch B) { return (Mask >> static_cast<int>(B)) & 1u; }

	bool IsCore(ETouch B)
	{
		return B == ETouch::Attack || B == ETouch::Dodge || B == ETouch::Fire || B == ETouch::Jump || B == ETouch::Pull || B == ETouch::Fury;
	}

	// Drawn = every disc kept on the screen (Place). Asked = none: where a disc would stand by its place and the player's move.
	// Judged (Fits) = a disc may ask to stand over an edge by as much as its own place does at this size (FURY below
	// 100%, EYE and PULL at a big size): it is judged where Place draws it. A move off the screen is still refused
	enum class EKeep { Asked, Judged, Drawn };

	// EYE's place on a narrow screen (EyeAbove). EyeTop: how near the top edge its rim may come there; EyeAsWas: its place in Layout()
	constexpr float EyeAboveX = -310.f, EyeAboveY = -750.f, EyeAsWas = -1.f;
	static float EyeTopOf(const Custom& C, float W, float H);

	static std::vector<Placed> PlaceAsked(float W, float H, const Custom& C, const HudState& S, EKeep Keep, float EyeTop)
	{
		std::vector<Placed> Out;
		const float G = Clamp(C.Scale, ScaleMin, ScaleMax);
		for (const ButtonDef& D : Layout())
		{
			Placed P{ D.Id, 0, 0, D.Diameter, true };
			if (D.Id == ETouch::Pause) { P.X = W + D.OffsetX; P.Y = D.OffsetY; Out.push_back(P); continue; }
			if (!ExtraOn(C, D.Id)) continue;
			if (D.Id == ETouch::Weapon && !S.bHasHammer) continue;
			auto Sz = C.Size.find(D.Id);
			const float Own = Sz == C.Size.end() ? 1.f : Clamp(Sz->second, ScaleMin, ScaleMax);
			P.D = std::max(D.Diameter * G * Own, C.MinUnits); // (never under 48 dp)
			float X = W + D.OffsetX * G, Y = H + D.OffsetY * G;
			if (D.Id == ETouch::Look && EyeTop > EyeAsWas) { X = W + EyeAboveX * G; Y = std::max(H + EyeAboveY * G, EyeTop + P.D * 0.5f); }
			const float HomeX = C.bMirror ? W - X : X, HomeY = Y;
			auto Mv = C.Move.find(D.Id);
			if (Mv != C.Move.end()) { X += Mv->second.first; Y += Mv->second.second; }
			P.X = C.bMirror ? W - X : X;
			P.Y = Y;
			// a saved move or size can never push a button off the screen (a layout made on a wider phone, a
			// bad save): the whole disc stays inside, 8 units from the edge
			if (!std::isfinite(P.X) || !std::isfinite(P.Y) || !std::isfinite(P.D) || P.D <= 0.f)
			{
				P.D = D.Diameter;
				P.X = C.bMirror ? -D.OffsetX : W + D.OffsetX;
				P.Y = H + D.OffsetY;
			}
			if (Keep != EKeep::Asked)
			{
				const float R = std::min(P.D * 0.5f + 8.f, std::min(W, H) * 0.5f);
				const auto In = [R](float V, float Side) { return Clamp(V, R, std::max(R, Side - R)); };
				// (0.02: the save rounds a move to two decimals)
				const auto Kept = [&](float V, float Home, float Side) { return Keep == EKeep::Drawn || std::fabs(In(V, Side) - V) <= std::fabs(In(Home, Side) - Home) + 0.02f ? In(V, Side) : V; };
				P.X = Kept(P.X, HomeX, W);
				P.Y = Kept(P.Y, HomeY, H);
			}
			// nothing placed is ever hidden; what has nothing to do (or is not reached by the practice yet) is dim.
			// (PULL, USE and JUMP were the practice's one context button: they come with its CONTEXT step, and USE / PULL
			// are never dim while they are the way on: a prompt, a pull target)
			P.bVisible = true;
			const bool bCtxTaught = Taught(S.Taught, ETouch::Context);
			switch (D.Id)
			{
			case ETouch::Fire: P.bDim = !S.bHasFire; break;
			case ETouch::Fury: P.bDim = !S.bFuryFull; break;
			case ETouch::Heavy: P.bDim = !Taught(S.Taught, ETouch::Attack); break; // with the button it stands in for
			case ETouch::Block: P.bDim = !Taught(S.Taught, ETouch::Dodge); break;
			// PULL and USE are one interact button (reads USE or PULL by what is in reach), dim only when nothing is
			case ETouch::Pull: P.bDim = !S.bPullTarget && !S.bPrompt; break;
			case ETouch::Jump: P.bDim = !bCtxTaught; break;
			case ETouch::Weapon: P.bDim = false; break;
			case ETouch::Look: P.bDim = !bCtxTaught; break; // free look, lit with JUMP once the practice reaches it (it works dim too)
			default: P.bDim = !Taught(S.Taught, D.Id); break;
			}
			// a new player's screen holds only what he has been taught (S.Shown), and the interact button only
			// when there is something to use or pull. Nothing changes for the defaults (every bit set, the flag off)
			if (!Taught(S.Shown, D.Id)) P.bVisible = false;
			if (D.Id == ETouch::Pull && S.bUseInReachOnly && !S.bPrompt && !S.bPullTarget) P.bVisible = false;
			Out.push_back(P);
		}
		return Out;
	}

	std::vector<Placed> Place(float W, float H, const Custom& C, const HudState& S) { return PlaceAsked(W, H, C, S, EKeep::Drawn, EyeTopOf(C, W, H)); }

	float Gap(const std::vector<Placed>& P)
	{
		float Best = 1e9f;
		for (size_t I = 0; I < P.size(); ++I)
		{
			if (!P[I].bVisible || P[I].Id == ETouch::Pause) continue;
			for (size_t J = I + 1; J < P.size(); ++J)
			{
				if (!P[J].bVisible || P[J].Id == ETouch::Pause) continue;
				Best = std::min(Best, std::hypot(P[I].X - P[J].X, P[I].Y - P[J].Y) - (P[I].D + P[J].D) * 0.5f);
			}
		}
		return Best;
	}

	int Hit(const std::vector<Placed>& P, float X, float Y)
	{
		int Best = -1;
		float BestN = 1e9f;
		for (size_t I = 0; I < P.size(); ++I)
		{
			if (!P[I].bVisible) continue;
			const float R = P[I].D * 0.5f;
			const float N = std::hypot(X - P[I].X, Y - P[I].Y) / R;
			if (N <= 1.25f + 6.f / R && N < BestN) { BestN = N; Best = static_cast<int>(I); }
		}
		return Best;
	}

	bool InStickZone(float X, float Y, float W, float H, bool bMirror)
	{
		if (Y < H * 0.38f) return false;
		return bMirror ? X > W * (1.f - StickShare) : X < W * StickShare;
	}

	// every button that can ever show (FIRE awake, FURY full, all taught) must fit, so a later pop-up never overlaps
	static bool Fits(const Custom& C, float W, float H, float EyeTop)
	{
		HudState All;
		All.bHasFire = All.bFuryFull = All.bHasHammer = true;
		const std::vector<Placed> P = PlaceAsked(W, H, C, All, EKeep::Judged, EyeTop);
		for (const Placed& B : P)
		{
			if (B.Id == ETouch::Pause) continue;
			// (the same 8 units from the edge that Place keeps: a disc allowed to touch the edge was nudged in by
			// Place and could land on its neighbour, found by the Customize controls random walk)
			// (a hair for a disc that stands exactly on the line; FURY's place does at 100%)
			const float R = B.D * 0.5f, Line = 8.f - 0.005f;
			if (B.X - R < Line || B.X + R > W - Line || B.Y - R < Line || B.Y + R > H - BottomClear) return false;
		}
		return Gap(P) >= MinGap;
	}
	static bool Fits(const Custom& C, float W, float H) { return Fits(C, W, H, EyeTopOf(C, W, H)); }

	// asked of the screen and the layout alone, never of what the HUD shows now, so EYE cannot jump while he plays. First
	// under the task's words at the top left (left-handed, EYE stands on that side); at a big size up to the edge (Place's 8 units),
	// where that is beside the foe's name and bar at the top centre (LessonWords::Taken: 192 each side of the middle)
	static float EyeTopOf(const Custom& C, float W, float H)
	{
		if (W >= NarrowUnder) return EyeAsWas;
		for (const auto& M : C.Move) if (M.second.first != 0.f || M.second.second != 0.f) return EyeAsWas; // (0,0: a button that only has a size)
		if (Fits(C, W, H, 100.f)) return 100.f;
		if (!Fits(C, W, H, 8.f)) return EyeAsWas;
		for (const Placed& P : PlaceAsked(W, H, C, HudState(), EKeep::Judged, 8.f))
			if (P.Id == ETouch::Look && std::fabs(P.X - W * 0.5f) - P.D * 0.5f < 192.f) return EyeAsWas;
		return 8.f;
	}
	bool EyeAbove(const Custom& C, float W, float H) { return EyeTopOf(C, W, H) > EyeAsWas; }

	// a move as the save keeps it, two decimals: judged finer, a disc pushed right against its neighbour fitted here,
	// stood 39.999 units from it once it was read back, and the whole layout was thrown away
	static float AsSaved(float V) { return std::round(V * 100.f) / 100.f; }

	bool TryMove(Custom& C, ETouch B, float NewX, float NewY, float W, float H)
	{
		if (B == ETouch::Pause) return false;
		Custom T = C;
		T.Move.erase(B);
		HudState All;
		All.bHasFire = All.bFuryFull = All.bHasHammer = true;
		// (every move, EYE's too, is measured from the place in Layout())
		const std::vector<Placed> P = PlaceAsked(W, H, T, All, EKeep::Asked, EyeAsWas);
		const Placed* Def = nullptr;
		for (const Placed& Q : P) if (Q.Id == B) Def = &Q;
		if (!Def) return false;
		// the move is stored in the right-handed frame, so a mirrored player's move mirrors back if they switch hands
		const float Dx = C.bMirror ? -(NewX - Def->X) : NewX - Def->X;
		T.Move[B] = { AsSaved(Dx), AsSaved(NewY - Def->Y) };
		// the first button he moves on a narrow screen makes the layout his own: EYE is kept where he sees it
		if (const float Top = EyeTopOf(C, W, H); Top > EyeAsWas)
		{
			std::pair<float, float>& Eye = T.Move[ETouch::Look];
			if (B != ETouch::Look)
				for (const Placed& Q : PlaceAsked(W, H, C, All, EKeep::Drawn, Top))
					if (Q.Id == ETouch::Look)
						for (const Placed& O : P)
							if (O.Id == ETouch::Look) Eye = { AsSaved(C.bMirror ? O.X - Q.X : Q.X - O.X), AsSaved(Q.Y - O.Y) };
			if (Eye.first == 0.f && Eye.second == 0.f) Eye.second = -0.01f; // (put back on the old place to the hair: that is a move too)
		}
		if (!Fits(T, W, H)) return false;
		C = T;
		return true;
	}

	bool LayoutFits(const Custom& C, float W, float H) { return Fits(C, W, H); }

	float SliderValue(float T, float Min, float Max)
	{
		const float V = Min + Clamp(std::isfinite(T) ? T : 0.f, 0.f, 1.f) * (Max - Min);
		return Clamp(std::round(V / SliderStep) * SliderStep, Min, Max);
	}

	float SliderT(float V, float Min, float Max) { return Max > Min ? Clamp((V - Min) / (Max - Min), 0.f, 1.f) : 0.f; }

	// one button's own size (it stops where EYE would have to leave its place above FIRE; only the global size may move it)
	static bool SizeFits(const Custom& Before, const Custom& After, float W, float H) { return Fits(After, W, H) && (EyeAbove(After, W, H) || !EyeAbove(Before, W, H)); }

	float FitSize(const Custom& C, ETouch B, float Want, float W, float H)
	{
		auto It = C.Size.find(B);
		const float Now = It == C.Size.end() ? 1.f : It->second;
		Want = Clamp(std::isfinite(Want) ? Want : Now, ScaleMin, ScaleMax);
		const float Dir = Want > Now ? -SliderStep : SliderStep;
		for (float S = Want; Dir < 0.f ? S >= Now - 1e-4f : S <= Now + 1e-4f; S += Dir)
		{
			Custom T = C;
			T.Size[B] = S;
			if (SizeFits(C, T, W, H)) return S;
		}
		return Now;
	}

	float FitScale(const Custom& C, float Want, float W, float H)
	{
		const float Now = C.Scale;
		Want = Clamp(std::isfinite(Want) ? Want : Now, ScaleMin, ScaleMax);
		const float Dir = Want > Now ? -SliderStep : SliderStep;
		for (float S = Want; Dir < 0.f ? S >= Now - 1e-4f : S <= Now + 1e-4f; S += Dir)
		{
			Custom T = C;
			T.Scale = S;
			if (Fits(T, W, H)) return S;
		}
		return Now;
	}

	bool TryScale(Custom& C, float Scale, float W, float H)
	{
		if (!std::isfinite(Scale) || Scale < ScaleMin - 1e-4f || Scale > ScaleMax + 1e-4f) return false;
		Custom T = C;
		T.Scale = Scale;
		if (!Fits(T, W, H)) return false;
		C = T;
		return true;
	}

	float AlphaOf(const Custom& C, ETouch B, float Global)
	{
		auto It = C.Alpha.find(B);
		return Clamp(It == C.Alpha.end() ? Global : It->second, AlphaMin, AlphaMax);
	}

	float StickAlphaOf(const Custom& C, float Global) { return Clamp(C.StickAlpha < 0.f ? Global : C.StickAlpha, AlphaMin, AlphaMax); }

	float StickDiameter(const Custom& C, float BaseDiameter) { return std::max(BaseDiameter * Clamp(C.StickScale, ScaleMin, ScaleMax), C.MinUnits); }

	bool TrySize(Custom& C, ETouch B, float Size, float W, float H)
	{
		if (B == ETouch::Pause || Size < ScaleMin - 1e-4f || Size > ScaleMax + 1e-4f) return false;
		Custom T = C;
		T.Size[B] = Size;
		if (!SizeFits(C, T, W, H)) return false;
		C = T;
		return true;
	}

	Custom Reset(bool bKeepMirror)
	{
		Custom C;
		C.bMirror = bKeepMirror;
		return C;
	}

	// the player's own layout at his size or up to MaxSteps slider steps nearer 100%, the first that fits. bPullIn: his
	// moved discs that stand off this screen or in the bottom band come in to the edge. bEyeAside: EYE may leave its place too
	static bool Nearest(Custom& C, float W, float H, int MaxSteps, bool bPullIn, bool bEyeAside)
	{
		HudState All;
		All.bHasFire = All.bFuryFull = All.bHasHammer = true;
		const float Now = Clamp(std::isfinite(C.Scale) ? C.Scale : 1.f, ScaleMin, ScaleMax);
		const int ToFull = static_cast<int>(std::ceil(std::fabs(Now - 1.f) / SliderStep - 0.01f)); // (the steps from his size to 100%)
		for (int I = 0; I <= std::min(MaxSteps, ToFull); ++I)
		{
			Custom T = C;
			T.Scale = I ? 1.f + std::copysign(static_cast<float>(ToFull - I) * SliderStep, Now - 1.f) : Now;
			if (bPullIn)
				for (const Placed& P : PlaceAsked(W, H, T, All, EKeep::Judged, EyeTopOf(T, W, H)))
				{
					auto Mv = T.Move.find(P.Id);
					if (Mv == T.Move.end() || (Mv->second.first == 0.f && Mv->second.second == 0.f)) continue; // (0,0: a button that only has a size)
					const float R = P.D * 0.5f, X = Clamp(P.X, 8.f + R, W - 8.f - R), Y = Clamp(P.Y, 8.f + R, H - BottomClear - 0.01f - R);
					Mv->second = { AsSaved(Mv->second.first + (T.bMirror ? P.X - X : X - P.X)), AsSaved(Mv->second.second + Y - P.Y) };
				}
			if (bEyeAside ? !FitLook(T, W, H) : !Fits(T, W, H)) continue;
			C = T;
			return true;
		}
		return false;
	}

	bool RepairLayout(Custom& C, float W, float H)
	{
		Custom Main = C;
		Main.bExtraHeavy = Main.bExtraBlock = false; // the extras have FitExtras
		if (Fits(Main, W, H)) return false;
		// the player's own layout stays, changed as little as this screen allows (it was thrown away, and saved over):
		// first every move as he made it, at the nearest size that fits: a tap of Button size that is too much goes back and
		// costs him nothing (a tap is two steps, three from a size between two taps; a big size is not given up further than
		// that for one button that stands outside; below 100% it goes all the way, the Classic slider jumps to 70% at once)
		if (Nearest(Main, W, H, Main.Scale < 1.f ? 99 : 3, false, false)
			// then his size, with what stands off this screen pulled in (a layout from a wider or taller one: 1.0.49's on an
			// iPhone with an island had the whole screen)
			|| Nearest(Main, W, H, 0, true, false)
			// then EYE steps aside too (a layout from before EYE, with a moved button where EYE now sits), and smaller
			|| Nearest(Main, W, H, 99, true, true))
		{
			C.Scale = Main.Scale;
			C.Move = Main.Move;
			C.Size = Main.Size;
			return true;
		}
		Custom R = Reset(C.bMirror);
		R.Scale = Clamp(std::isfinite(C.Scale) ? C.Scale : 1.f, ScaleMin, ScaleMax);
		R.bExtraHeavy = C.bExtraHeavy;
		R.bExtraBlock = C.bExtraBlock;
		// (opacities and the stick do not change the fit: kept)
		R.Alpha = C.Alpha;
		R.StickScale = C.StickScale;
		R.StickAlpha = C.StickAlpha;
		R.MinUnits = C.MinUnits;
		Custom RMain = R;
		RMain.bExtraHeavy = RMain.bExtraBlock = false;
		if (!Fits(RMain, W, H)) R.Scale = 1.f; // (too big for this screen at that size: the default size)
		if (SaveLayout(R) == SaveLayout(C) && R.Scale == C.Scale) return false;
		C = R;
		return true;
	}

	bool FitExtras(Custom& C, float W, float H)
	{
		if (Fits(C, W, H)) return true;
		// the extras' spare places (offsets from the bottom-right corner at 100%, scaled like the rest); the extras' own
		// moves are tried first dropped, then every pair of spare places
		static const std::pair<float, float> Spare[] = { { -484.f, -641.f }, { -960.f, -674.f }, { -150.f, -790.f }, { -930.f, -470.f }, { -880.f, -820.f } };
		const float G = Clamp(C.Scale, ScaleMin, ScaleMax);
		auto Def = [](ETouch B) { for (const ButtonDef& D : Layout()) if (D.Id == B) return D; return Layout()[0]; };
		Custom T = C;
		T.Move.erase(ETouch::Heavy);
		T.Move.erase(ETouch::Block);
		if (Fits(T, W, H)) { C = T; return true; }
		const int N = static_cast<int>(sizeof(Spare) / sizeof(Spare[0]));
		for (int I = -1; I < N; ++I)
			for (int J = -1; J < N; ++J)
			{
				if (I >= 0 && I == J) continue;
				Custom U = T;
				if (C.bExtraHeavy && I >= 0) U.Move[ETouch::Heavy] = { (Spare[I].first - Def(ETouch::Heavy).OffsetX) * G, (Spare[I].second - Def(ETouch::Heavy).OffsetY) * G };
				if (C.bExtraBlock && J >= 0) U.Move[ETouch::Block] = { (Spare[J].first - Def(ETouch::Block).OffsetX) * G, (Spare[J].second - Def(ETouch::Block).OffsetY) * G };
				if (Fits(U, W, H)) { C = U; return true; }
			}
		return false;
	}

	bool FitLook(Custom& C, float W, float H)
	{
		if (Fits(C, W, H)) return true;
		// EYE's spare places (offsets from the bottom-right corner at 100%, scaled like the rest): its own move dropped
		// first, then each place in turn
		static const std::pair<float, float> Spare[] = { { -310.f, -750.f }, { -780.f, -540.f }, { -680.f, -720.f }, { -650.f, -760.f } };
		const float G = Clamp(C.Scale, ScaleMin, ScaleMax);
		const ButtonDef* Def = nullptr;
		for (const ButtonDef& D : Layout()) if (D.Id == ETouch::Look) Def = &D;
		if (!Def) return false;
		Custom T = C;
		T.Move.erase(ETouch::Look);
		T.Size.erase(ETouch::Look);
		if (Fits(T, W, H)) { C = T; return true; }
		for (const auto& S : Spare)
		{
			Custom U = T;
			U.Move[ETouch::Look] = { (S.first - Def->OffsetX) * G, (S.second - Def->OffsetY) * G };
			if (Fits(U, W, H)) { C = U; return true; }
		}
		return false;
	}

	float PinchSize(float StartSize, float StartDist, float NowDist)
	{
		if (StartDist < 20.f || !std::isfinite(NowDist)) return Clamp(StartSize, ScaleMin, ScaleMax);
		const float Want = StartSize * NowDist / StartDist;
		return Clamp(std::round(Want * 20.f) / 20.f, ScaleMin, ScaleMax);
	}

	std::string SaveLayout(const Custom& C)
	{
		std::ostringstream S;
		char Buf[96];
		std::snprintf(Buf, sizeof Buf, "v4;m=%d;s=%.3f;st=%.3f,%.3f", C.bMirror ? 1 : 0, C.Scale, C.StickScale, C.StickAlpha);
		S << Buf;
		for (int I = 0; I < static_cast<int>(ETouch::Count); ++I)
		{
			const ETouch B = static_cast<ETouch>(I);
			if (B == ETouch::Pause) continue;
			auto Mv = C.Move.find(B);
			auto Sz = C.Size.find(B);
			auto Al = C.Alpha.find(B);
			if (Mv == C.Move.end() && Sz == C.Size.end() && Al == C.Alpha.end()) continue;
			std::snprintf(Buf, sizeof Buf, ";%s=%.2f,%.2f,%.3f,%.3f", ButtonName(B), Mv == C.Move.end() ? 0.f : Mv->second.first,
				Mv == C.Move.end() ? 0.f : Mv->second.second, Sz == C.Size.end() ? 1.f : Sz->second, Al == C.Alpha.end() ? -1.f : Al->second);
			S << Buf;
		}
		return S.str();
	}

	bool LoadLayout(const std::string& Text, Custom& Out)
	{
		Out = Custom();
		std::vector<std::string> Parts;
		std::stringstream In(Text);
		for (std::string P; std::getline(In, P, ';');) Parts.push_back(P);
		if (Parts.empty()) return false;
		if (Parts[0] == "v1") { Out.Version = 2; return true; } // the 1.0.30 offsets name buttons that no longer exist
		if (Parts[0] != "v2" && Parts[0] != "v3" && Parts[0] != "v4") return false; // (v3 = 1.0.35: + opacity per control, the stick; v4 = 1.0.37: JUMP, PULL, USE)
		Custom C;
		for (size_t I = 1; I < Parts.size(); ++I)
		{
			const size_t Eq = Parts[I].find('=');
			if (Eq == std::string::npos) return false;
			const std::string K = Parts[I].substr(0, Eq), V = Parts[I].substr(Eq + 1);
			if (K == "m") C.bMirror = V == "1";
			else if (K == "st")
			{
				float Sc = 1.f, Al = -1.f;
				if (std::sscanf(V.c_str(), "%f,%f", &Sc, &Al) != 2 || !std::isfinite(Sc) || !std::isfinite(Al)) return false;
				C.StickScale = Clamp(Sc, ScaleMin, ScaleMax);
				C.StickAlpha = Al < 0.f ? -1.f : Clamp(Al, AlphaMin, AlphaMax);
			}
			else if (K == "s") { char* E = nullptr; const float F = std::strtof(V.c_str(), &E); if (E == V.c_str() || !std::isfinite(F)) return false; C.Scale = Clamp(F, ScaleMin, ScaleMax); }
			else
			{
				int Found = -1;
				for (int B = 0; B < static_cast<int>(ETouch::Count); ++B) if (B != static_cast<int>(ETouch::Pause) && K == ButtonName(static_cast<ETouch>(B))) Found = B;
				if (Found < 0) continue; // a button from a later version: ignored, the rest still loads
				// 1.0.37: the shared context button's move, size and opacity go to PULL, which stands in its place
				if (Found == static_cast<int>(ETouch::Context)) Found = static_cast<int>(ETouch::Pull);
				float X = 0, Y = 0, Z = 1, A = -1.f;
				const int N = std::sscanf(V.c_str(), "%f,%f,%f,%f", &X, &Y, &Z, &A);
				if (N < 3 || !std::isfinite(X) || !std::isfinite(Y) || !std::isfinite(Z) || !std::isfinite(A)) return false;
				const ETouch B = static_cast<ETouch>(Found);
				C.Move[B] = { Clamp(X, -2600.f, 2600.f), Clamp(Y, -1080.f, 1080.f) };
				C.Size[B] = Clamp(Z, ScaleMin, ScaleMax);
				if (N == 4 && A >= 0.f) C.Alpha[B] = Clamp(A, AlphaMin, AlphaMax);
			}
		}
		Out = C;
		return true;
	}

	const char* ContextWord(EContext C) { return C == EContext::Use ? "USE" : C == EContext::Pull ? "PULL" : "JUMP"; }

	EContext ResolveContext(const ContextIn& In)
	{
		if (In.bPrompt && !In.bPrefersPull) return EContext::Use;
		if (In.bPullTarget || In.bPrompt) return EContext::Pull;
		return EContext::Jump;
	}

	EContext ContextLabel::Update(EContext Want, double T, bool bFingerDown)
	{
		if (!bFingerDown && Want != Current && T - ChangedAt >= MinShow) { Current = Want; ChangedAt = T; }
		return Current;
	}

	// ---- touch machine ----
	void TouchMachine::Emit(const std::string& A, bool bP, double T)
	{
		if (bP) ++Held[A];
		else
		{
			auto It = Held.find(A);
			if (It == Held.end() || It->second <= 0) return; // never a release without its press
			--It->second;
		}
		Out.push_back({ A, bP, T });
	}

	bool TouchMachine::AnyHeld() const
	{
		for (const auto& H : Held) if (H.second > 0) return true;
		return false;
	}

	std::vector<Event> TouchMachine::Drain()
	{
		std::vector<Event> E;
		E.swap(Out);
		return E;
	}

	void TouchMachine::Down(int Id, ETouch B, double T, bool bStick, bool bHasFire, EContext Ctx)
	{
		if (Live.count(Id)) Close(Id, T, true); // a finger id the system reused before its lift reached us: closed, no tap
		Finger F{ B, T };
		switch (B)
		{
		case ETouch::Attack: // decided on lift (light) or at K.Hold (heavy); with a foe held up it is the heavy at once (the hurl)
			if (bFoeSeized) { F.bHeavy = true; Emit("IA_Heavy", true, T); }
			break;
		case ETouch::Dodge:
			if (bStick) { Emit("IA_Roll", true, T); Emit("IA_Roll", false, T); }
			else { F.bGuard = true; Emit("IA_Guard", true, T); } // guard at touch-down: the parry window starts now
			break;
		case ETouch::Fire:
			if (!bHasFire) return; // hidden: a stray touch there is the camera's
			break;
		case ETouch::Context:
			// JUMP presses at once (hold = glide); PULL / USE wait for the lift, so a swipe up can still be a jump
			if (Ctx == EContext::Jump) { F.bJump = true; Emit("IA_Jump", true, T); }
			else F.bCtxPull = true;
			break;
		case ETouch::Fury: Emit("IA_Fury", true, T); Emit("IA_Fury", false, T); break;
		// the constant buttons. JUMP presses at once (held: the glide, released on the lift); PULL only pulls
		// (IA_Tether: a chain, a grab, a puzzle piece), USE only talks and uses (IA_Use: a prompt, a chest, a stone)
		case ETouch::Jump: F.bJump = true; Emit("IA_Jump", true, T); break;
		// PULL and USE are ONE button: at a prompt the phone calls USE it sends IA_Use, at a PULL prompt or a target a
		// chain takes IA_Tether, and with nothing in reach both (a piece the label missed still answers)
		case ETouch::Pull:
			// a bow is a hold (its press and its release both go to it, whatever the disc read a moment ago). Sent down and
			// up together like the taps below, its ring never filled: no thumb could bow, and Chapter One waits for Vishnu's bow
			if (bUseTakesHold) { HoldUse(F, T); break; }
			if (Ctx != EContext::Pull) { Emit("IA_Use", true, T); Emit("IA_Use", false, T); }
			if (Ctx != EContext::Use) { Emit("IA_Tether", true, T); Emit("IA_Tether", false, T); }
			break;
		case ETouch::Use: Emit("IA_Use", true, T); Emit("IA_Use", false, T); break;
		case ETouch::Weapon: Emit("IA_Swap", true, T); Emit("IA_Swap", false, T); break;
		case ETouch::Pause: Emit("IA_Pause", true, T); Emit("IA_Pause", false, T); break;
		// HEAVY is a heavy blow on the press (no hold); BLOCK raises the guard on a tap and drops it on the next
		// (held past K.Hold it is a plain hold: down while the finger is)
		case ETouch::Heavy: Emit("IA_Heavy", true, T); break;
		case ETouch::Block:
			if (bBlockLatched) { bBlockLatched = false; Emit("IA_Guard", false, T); }
			else { F.bBlockBtn = true; Emit("IA_Guard", true, T); }
			break;
		default: return;
		}
		F.bDecided = (B != ETouch::Attack || F.bHeavy) && B != ETouch::Fire;
		Live[Id] = F;
	}

	void TouchMachine::DecideSlide(Finger& F, double T, bool bLift)
	{
		if (F.Slide < 0 || F.bSlideDecided) return;
		const double Dwell = T - F.SlideAt;
		if (F.Slide == static_cast<int>(ETouch::Fire))
		{
			if (Dwell >= K.SlideDwell || bLift) { F.bSlideDecided = F.bSlid = true; Emit("IA_Surge", true, T); Emit("IA_Surge", false, T); } // Pyreshard
			return;
		}
		if (F.Slide != static_cast<int>(ETouch::Attack)) return;
		if (Dwell >= K.Hold) { F.bSlideDecided = F.bSlideHeavy = F.bSlid = true; Emit("IA_Heavy", true, T); } // Rift Brand
		else if (bLift) { F.bSlideDecided = F.bSlid = true; Emit("IA_Light", true, T); Emit("IA_Light", false, T); } // Maelstrom
	}

	void TouchMachine::Over(int Id, int Button, double T)
	{
		auto It = Live.find(Id);
		if (It == Live.end()) return;
		if (Button >= 0 && Button != static_cast<int>(ETouch::Pull)) { LetGoUse(It->second, T); It->second.bOffUse = true; } // (off USE onto another button)
		if (!It->second.bGuard) return;
		Finger& F = It->second;
		if (Button == F.Slide) return;
		// leaving a slide target: a stay of SlideDwell or more counts as a tap there; a drift across it counts for nothing
		if (F.Slide == static_cast<int>(ETouch::Attack) && !F.bSlideDecided && T - F.SlideAt >= K.SlideDwell) DecideSlide(F, T, true);
		if (F.bSlideHeavy) { Emit("IA_Heavy", false, T); F.bSlideHeavy = false; }
		F.Slide = Button;
		F.SlideAt = T;
		F.bSlideDecided = false;
	}

	void TouchMachine::UseTakesHold(bool bTakes, double T)
	{
		bUseTakesHold = bTakes;
		for (auto& P : Live)
		{
			if (!bTakes) LetGoUse(P.second, T);
			else if (P.second.B == ETouch::Pull && !P.second.bOffUse) HoldUse(P.second, T);
		}
	}

	void TouchMachine::HoldUse(Finger& F, double T)
	{
		for (const auto& P : Live) if (P.second.bUse) return; // (one thumb holds it)
		F.bUse = true;
		Emit("IA_Use", true, T);
	}

	void TouchMachine::LetGoUse(Finger& F, double T)
	{
		if (!F.bUse) return;
		F.bUse = false;
		Emit("IA_Use", false, T);
	}

	void TouchMachine::Blocked(double)
	{
		for (auto& P : Live) if (P.second.bGuard) P.second.bBlocked = true;
	}

	void TouchMachine::SwipeUp(int Id, double T)
	{
		auto It = Live.find(Id);
		if (It == Live.end() || It->second.B != ETouch::Context || It->second.bJump) return;
		It->second.bCtxPull = false;
		It->second.bJump = true;
		Emit("IA_Jump", true, T);
	}

	void TouchMachine::StickPushed(double T)
	{
		for (auto& P : Live)
		{
			Finger& F = P.second;
			if (!F.bGuard || F.Slide >= 0) continue;
			Emit("IA_Guard", false, T);
			F.bGuard = false;
			Emit("IA_Roll", true, T);
			Emit("IA_Roll", false, T);
		}
	}

	void TouchMachine::Tick(double T)
	{
		for (auto& P : Live)
		{
			Finger& F = P.second;
			if (!F.bDecided && T - F.Down >= K.Hold)
			{
				F.bDecided = true;
				if (F.B == ETouch::Attack) { F.bHeavy = true; Emit("IA_Heavy", true, T); }
				else if (F.B == ETouch::Fire) { F.bCyclone = true; Emit("IA_Light", true, T); } // held light: Ember Cyclone
			}
			if (F.bGuard) DecideSlide(F, T, false);
		}
	}

	void TouchMachine::Up(int Id, double T) { Close(Id, T, false); }

	void TouchMachine::Close(int Id, double T, bool bCancel)
	{
		auto It = Live.find(Id);
		if (It == Live.end()) return;
		if (!bCancel) Tick(T); // a lift exactly at the threshold is a hold
		Finger& F = It->second;
		if (F.B == ETouch::Attack)
		{
			if (F.bHeavy) Emit("IA_Heavy", false, T);
			else if (!bCancel) { Emit("IA_Light", true, T); Emit("IA_Light", false, T); }
		}
		else if (F.B == ETouch::Fire)
		{
			if (F.bCyclone) Emit("IA_Light", false, T);
			else if (!bCancel) { Emit("IA_Surge", true, T); Emit("IA_Surge", false, T); }
		}
		else if (F.B == ETouch::Dodge)
		{
			if (!bCancel) DecideSlide(F, T, true);
			if (F.bSlideHeavy) Emit("IA_Heavy", false, T);
			if (F.bGuard)
			{
				Emit("IA_Guard", false, T);
				if (!bCancel && !F.bSlid && F.Slide < 0 && !F.bBlocked && T - F.Down < K.TapRoll) { Emit("IA_Roll", true, T); Emit("IA_Roll", false, T); }
			}
		}
		else if (F.B == ETouch::Heavy) Emit("IA_Heavy", false, T);
		else if (F.B == ETouch::Block && F.bBlockBtn)
		{
			if (bCancel || T - F.Down >= K.Hold) Emit("IA_Guard", false, T);
			else bBlockLatched = true;
		}
		else if (F.B == ETouch::Jump) Emit("IA_Jump", false, T);
		else if (F.B == ETouch::Pull) LetGoUse(F, T);
		else if (F.B == ETouch::Context)
		{
			if (F.bJump) Emit("IA_Jump", false, T);
			if (F.bCtxPull && !bCancel) { Emit("IA_Pull", true, T); Emit("IA_Pull", false, T); }
		}
		Live.erase(It);
	}

	void TouchMachine::Cancel(double T)
	{
		// nothing new fires: an undecided ATTACK or FIRE is dropped, not turned into a tap
		for (auto& H : Held)
			while (H.second > 0) Emit(H.first, false, T);
		Live.clear();
		bBlockLatched = false;
	}

	// ---- the hammer drawn for him ----
	void HammerDraw::Glanced(double T, double BlowAt)
	{
		if (BlowAt <= LastAt || T - LastAt < Apart) return;
		++Glances;
		LastAt = T;
	}

	bool HammerDraw::Tick(double T, bool bOwned, bool bOut, bool bShellStands, bool bFree)
	{
		if (!bOwned || bOut || !bShellStands) { Glances = 0; return false; }
		return Glances >= DrawAfter && bFree && T - LastAt >= SeenFor;
	}

	// ---- auto-target ----
	static const Foe* Find(const std::vector<Foe>& Foes, int Id)
	{
		for (const Foe& F : Foes) if (F.Id == Id) return &F;
		return nullptr;
	}
	static bool Eligible(const Foe& F) { return F.bAlive && F.Dist <= TargetRange && std::fabs(F.AngleDeg) <= TargetCone; }
	static float Score(const Foe& F) { return F.Dist + std::fabs(F.AngleDeg) / 15.f; }

	static float Biased(const Foe& F, float StickDeg)
	{
		// the stick points at a foe: he is wanted (a direction the player is pushing towards scores 0.7x)
		return StickDeg < 900.f && std::fabs(F.AngleDeg - StickDeg) <= 35.f ? Score(F) * 0.7f : Score(F);
	}

	int PickSoft(const std::vector<Foe>& Foes, bool bAttacking, float StickDeg)
	{
		int Best = -1, BestThreat = -1;
		float S = 1e9f, ST = 1e9f;
		for (const Foe& F : Foes)
		{
			if (!Eligible(F)) continue;
			const float V = Biased(F, StickDeg);
			if (V < S) { S = V; Best = F.Id; }
			if (F.bThreat && V < ST) { ST = V; BestThreat = F.Id; }
		}
		return !bAttacking && BestThreat >= 0 ? BestThreat : Best;
	}

	bool Targeting::Tap(const std::vector<Foe>& Foes, float X, float Y)
	{
		int Pick = -1;
		float Best = 1e9f;
		for (const Foe& F : Foes)
		{
			if (!F.bAlive) continue;
			const float D = std::hypot(X - F.ScreenX, Y - F.ScreenY);
			if (D <= F.ScreenR + TapSlop && D < Best) { Best = D; Pick = F.Id; }
		}
		if (Pick < 0) return false; // a tap on nothing changes nothing
		Hard = Pick == Hard ? -1 : Pick;
		return true;
	}

	void Targeting::Tick(const std::vector<Foe>& Foes, double T, bool bAttacking, float StickDeg)
	{
		if (Hard >= 0)
		{
			const Foe* H = Find(Foes, Hard);
			if (!H || !H->bAlive || H->Dist > DropRange) Hard = -1;
		}
		const int Want = PickSoft(Foes, bAttacking, StickDeg);
		const Foe* Cur = Find(Foes, Soft);
		if (!Cur || !Eligible(*Cur)) { if (Want != Soft) SwitchedAt = T; Soft = Want; return; }
		if (Want < 0 || Want == Soft || bAttacking || T - SwitchedAt < 0.4) return; // never mid-string, no flicker
		const Foe* W = Find(Foes, Want);
		if ((W->bThreat && !Cur->bThreat) || Biased(*W, StickDeg) < Biased(*Cur, StickDeg) * 0.8f) { Soft = Want; SwitchedAt = T; }
	}

	// ---- the practice ----
	bool PracticeHolds(EStep S, float StepTime, bool bRetried, bool bShort)
	{
		if (S == EStep::Move || S == EStep::Guard || S == EStep::Done) return false;
		if (S == EStep::Context) return !bShort || (!bRetried && StepTime < PullGrace);
		// (no grace for the foes): only the first button's prompt is read in peace
		return S == EStep::Attack && StepTime < PracticeGrace;
	}

	LessonTurns PracticeTurns(EStep S, bool bGodslayer)
	{
		LessonTurns T;
		if (bGodslayer || S == EStep::Move) return T;
		if (S == EStep::Context || S == EStep::Done) { T.Strikers = 2; T.Gap = 0.9f; return T; }
		T.Strikers = 1;
		T.Gap = 1.8f;
		if (S == EStep::Dodge) T.Hold = 1.f;
		return T;
	}

	bool SwingsWait(EStep S, int Lights, float StepTime) { return S == EStep::Attack && Lights >= 1 && StepTime < 6.f; }

	bool LastRaiderStays(EStep S, bool bRetried, bool bShort)
	{
		if (S == EStep::Move || S == EStep::Done) return false;
		return !bShort || ((S == EStep::Dodge || S == EStep::Context) && !bRetried);
	}

	bool FatherWaits(EStep S, bool bRetried, bool bShort)
	{
		return LastRaiderStays(S, bRetried, bShort) || S == EStep::Attack || S == EStep::Dodge;
	}

	const char* LateKey(EStep S)
	{
		switch (S)
		{
		case EStep::Attack: return "tut_attack_late";
		case EStep::Dodge: return "tut_dodge_late";
		case EStep::Context: return "tut_pull_late";
		default: return nullptr;
		}
	}

	float StepTimeout(EStep S, bool bShort)
	{
		if (bShort)
		{
			if (S == EStep::Attack) return 10.f;
			if (S == EStep::Dodge || S == EStep::Context) return 8.f;
		}
		switch (S)
		{
		case EStep::Move: return 25.f;
		case EStep::Attack: return 20.f;
		case EStep::Heavy: return 15.f;
		case EStep::Dodge: return 15.f;
		case EStep::Guard: return 15.f;
		case EStep::Context: return 20.f;
		case EStep::Target: return 12.f;
		default: return 0.f;
		}
	}

	EStep AfterStep(EStep S)
	{
		// (the first boss sooner): the practice teaches walk, ATTACK, DODGE and PULL. HEAVY, GUARD
		// and the pick are taught where they are first useful (LGCore::Guides: a move never used gets its hint in a fight)
		switch (S)
		{
		case EStep::Move: return EStep::Attack;
		case EStep::Attack: return EStep::Dodge;
		case EStep::Heavy: return EStep::Dodge;
		case EStep::Dodge: return EStep::Context;
		case EStep::Guard: return EStep::Context;
		case EStep::Context: return EStep::Done;
		case EStep::Target: return EStep::Done;
		default: return EStep::Done;
		}
	}

	EStep NextStep(EStep S, const StepIn& In)
	{
		if (S == EStep::Done) return S;
		if (S != EStep::Move && In.Foes <= 0) return EStep::Done;
		const EStep Next = AfterStep(S);
		const bool bOut = In.Time >= StepTimeout(S, In.bShort);
		// (with one raider left DODGE is not shown a second time but PULL comes: he would fall before it, and PULL is
		// the button that opens the mountain gate)
		if (In.bShort && S == EStep::Dodge && In.Foes == 1 && (bOut || In.bRetried)) return Next;
		if (bOut) return In.bRetried ? Next : S;
		switch (S)
		{
		case EStep::Move: return In.Moved >= 3.f ? Next : S;
		case EStep::Attack: return In.Lights >= 3 ? Next : S;
		case EStep::Heavy: return In.Heavies >= 1 ? Next : S;
		case EStep::Dodge: return In.Rolls >= 1 ? Next : S;
		case EStep::Guard: return In.Guards >= 1 ? Next : S;
		case EStep::Context: return In.Pulls >= 1 ? Next : S;
		case EStep::Target: return In.Picks >= 1 || In.Foes < 2 ? Next : S;
		default: return S;
		}
	}

	unsigned TaughtMask(EStep R)
	{
		auto Bit = [](ETouch B) { return 1u << static_cast<int>(B); };
		unsigned M = Bit(ETouch::Pause) | Bit(ETouch::Fire) | Bit(ETouch::Fury); // gated by the story, not the practice
		const int I = static_cast<int>(R);
		if (I >= static_cast<int>(EStep::Attack)) M |= Bit(ETouch::Attack);
		if (I >= static_cast<int>(EStep::Dodge)) M |= Bit(ETouch::Dodge);
		if (I >= static_cast<int>(EStep::Context)) M |= Bit(ETouch::Context) | Bit(ETouch::Jump) | Bit(ETouch::Pull) | Bit(ETouch::Use); // (the context button's three)
		return M;
	}
}
}
