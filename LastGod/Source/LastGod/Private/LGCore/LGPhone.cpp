// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGCore/LGPhone.h"
#include "LGCore/LGGuides.h"
#include "LGCore/LGRules.h"
#include <algorithm>
#include <cctype>
#include <cmath>

namespace LGCore
{
	const std::vector<TouchButton>& TouchButtons()
	{
		// (players:  nine buttons close together, "the wrong one fires mid-fight"): five, bigger and
		// 40+ units apart, LIGHT under the thumb's rest and the rest in an arc above and left of it; all clear of the
		// bottom 100 units (the boss bar, the spoken lines, the prompt) and of the combo count at the right edge
		static const std::vector<TouchButton> B = {
			{ "IA_Light", "LIGHT", 1.f, 1.f, -205.f, -215.f, 180.f, false },
			{ "IA_Heavy", "HEAVY", 1.f, 1.f, -430.f, -175.f, 132.f, false },
			{ "IA_Roll", "DODGE", 1.f, 1.f, -215.f, -440.f, 132.f, false },
			{ "IA_Pull", "PULL", 1.f, 1.f, -440.f, -385.f, 120.f, false },
			// (FURY and HEAVY nearly touched: FIRE 50 units further left and 30 up)
			{ "IA_Surge", "FIRE", 1.f, 1.f, -690.f, -255.f, 120.f, false },
			{ "IA_Jump", "JUMP", 1.f, 1.f, -660.f, -430.f, 104.f, true },
			{ "IA_Pause", "", 1.f, 0.f, -64.f, 64.f, 64.f, false },
			// the hammer's own button (X on a keyboard, the Simple layout's HAMMER disc), above PULL: 72 units clear of it
			// at 100%, 50 at 70%, and left of the combo count and the move's name
			{ "IA_Swap", "HAMMER", 1.f, 1.f, -470.f, -575.f, 120.f, true, true },
		};
		return B;
	}

	static bool IsPause(const TouchButton& B) { return B.Action == "IA_Pause"; }

	float TouchDiameter(const TouchButton& B, float Scale)
	{
		return IsPause(B) ? B.Diameter : B.Diameter * std::min(1.4f, std::max(0.8f, Scale));
	}

	void TouchCentre(const TouchButton& B, float W, float H, float Scale, float& X, float& Y)
	{
		const float S = IsPause(B) ? 1.f : std::min(1.4f, std::max(0.8f, Scale));
		X = B.AnchorX * W + B.OffsetX * S;
		Y = B.AnchorY * H + B.OffsetY * S;
	}

	float TouchMinGap(float W, float H, float Scale)
	{
		const std::vector<TouchButton>& Bs = TouchButtons();
		float Best = 1e9f;
		for (size_t I = 0; I < Bs.size(); ++I)
		{
			if (IsPause(Bs[I]) || Bs[I].bOptional) continue;
			for (size_t J = I + 1; J < Bs.size(); ++J)
			{
				if (IsPause(Bs[J]) || Bs[J].bOptional) continue;
				float Xi, Yi, Xj, Yj;
				TouchCentre(Bs[I], W, H, Scale, Xi, Yi);
				TouchCentre(Bs[J], W, H, Scale, Xj, Yj);
				Best = std::min(Best, std::hypot(Xi - Xj, Yi - Yj) - (TouchDiameter(Bs[I], Scale) + TouchDiameter(Bs[J], Scale)) * 0.5f);
			}
		}
		return Best;
	}

	int TouchHit(float X, float Y, float W, float H, float Scale, bool bWithOptional)
	{
		const std::vector<TouchButton>& Bs = TouchButtons();
		int Hit = -1;
		float Best = 1e9f;
		for (size_t I = 0; I < Bs.size(); ++I)
		{
			if (Bs[I].bOptional && !bWithOptional) continue;
			float Cx, Cy;
			TouchCentre(Bs[I], W, H, Scale, Cx, Cy);
			const float R = TouchDiameter(Bs[I], Scale) * 0.5f;
			const float N = std::hypot(X - Cx, Y - Cy) / R;
			if (N <= 1.25f + 6.f / R && N < Best) { Best = N; Hit = static_cast<int>(I); }
		}
		return Hit;
	}

	bool TouchSpare(const TouchButton& B, float W, float H, float Scale, const std::vector<TouchDisc>& Others, float& X, float& Y)
	{
		// (the layer's own sizes, 70 to 160%: TouchCentre and TouchDiameter keep 1.0.30's narrower band)
		const float D = B.Diameter * Scale, R = D * 0.5f;
		const float OwnX = B.AnchorX * W + B.OffsetX * Scale, OwnY = B.AnchorY * H + B.OffsetY * Scale;
		const auto Clear = [&](float Px, float Py)
		{
			float Best = 1e9f;
			for (const TouchDisc& O : Others) Best = std::min(Best, std::hypot(Px - O.X, Py - O.Y) - R - O.D * 0.5f);
			return Best;
		};
		X = OwnX;
		Y = OwnY;
		if (Clear(X, Y) >= TouchClear) return true;
		// the thumb's half of the screen, clear of its edges, of pause's corner and of the bottom band
		const float X0 = W * 0.5f + R, X1 = W - R - 8.f, Y0 = 110.f + R, Y1 = H - 100.f - R;
		float Near = 1e9f, Gap = -1e9f;
		for (float Py = Y0; Py <= Y1; Py += 10.f)
			for (float Px = X0; Px <= X1; Px += 10.f)
			{
				const float G = std::min(TouchClear, Clear(Px, Py)), Off = std::hypot(Px - OwnX, Py - OwnY);
				if (G > Gap + 0.01f || (G > Gap - 0.01f && Off < Near)) { Gap = G; Near = Off; X = Px; Y = Py; }
			}
		return false;
	}

	bool SafeKeeper::Ask(double Now)
	{
		if (Born < 0.0) Born = Now;
		if (Now < Next) return false;
		Next = Now + (Now - Born < Early ? Soon : Late);
		return true;
	}

	bool SafeKeeper::Tell(const SafeEdges& Phone, const SafeEdges& Engine)
	{
		const auto Same = [](const SafeEdges& A, const SafeEdges& B)
		{ return std::fabs(A.L - B.L) <= SlackPx && std::fabs(A.T - B.T) <= SlackPx && std::fabs(A.R - B.R) <= SlackPx && std::fabs(A.B - B.B) <= SlackPx; };
		const bool bTwice = bAny && Same(Phone, Last);
		if (!bTwice) Told = 0;
		Last = Phone;
		bAny = true;
		if (Same(Phone, Engine)) { Told = 0; return false; }
		if (!bTwice && !Same(Engine, SafeEdges())) return false;
		if (Told >= MaxTold) return false;
		++Told;
		return true;
	}

	std::string PhoneButtonForE(const std::string& L)
	{
		for (const char* W : { "knock", "enter", "light the", "put the", "touch", "speak", "talk to", "burned stone", "open the", "read", "reach your", "bow ", "ring the bell", "take the fire", "lay your blades" })
			if (L.find(W) != std::string::npos) return "USE";
		return "PULL";
	}

	namespace
	{
		bool EndsWith(const std::string& S, const std::string& T) { return S.size() >= T.size() && S.compare(S.size() - T.size(), T.size(), T) == 0; }
		void ReplaceAll(std::string& S, const std::string& From, const std::string& To)
		{
			if (From.empty()) return;
			for (size_t At = S.find(From); At != std::string::npos; At = S.find(From, At + To.size())) S.replace(At, From.size(), To);
		}
	}

	std::string PhoneWords(const std::string& In, const std::string& PullWord)
	{
		if (In.empty()) return In;
		std::string Lower = In;
		for (char& C : Lower) if (C >= 'A' && C <= 'Z') C = static_cast<char>(C - 'A' + 'a');
		std::string E = PhoneButtonForE(Lower);
		if (E == "PULL" && !PullWord.empty()) E = PullWord;
		std::string Out = In;
		if (EndsWith(Out, " hold E")) Out = Out.substr(0, Out.size() - 1) + E;
		ReplaceAll(Out, "(E)", "(" + E + ")");
		ReplaceAll(Out, "(F)", "(FIRE)");
		ReplaceAll(Out, "(Q)", "(hold DODGE)");
		// "· E" / "· F" at the end of the line, before a bracket or before a space
		const std::string Dot = "\xC2\xB7 ";
		for (const char* Tail : { "", ")", " " })
		{
			const std::string KE = Dot + "E" + Tail, KF = Dot + "F" + Tail;
			if (*Tail == 0)
			{
				if (EndsWith(Out, KE)) Out = Out.substr(0, Out.size() - 1) + E;
				if (EndsWith(Out, KF)) Out = Out.substr(0, Out.size() - 1) + "FIRE";
			}
			else
			{
				ReplaceAll(Out, KE, Dot + E + Tail);
				ReplaceAll(Out, KF, Dot + "FIRE" + Tail);
			}
		}
		// a button named twice: the verb is the button
		for (const std::string& B : { E, std::string("FIRE") }) ReplaceAll(Out, B + " (" + B + ")", B);
		return Out;
	}

	std::string LayoutWords(const std::string& In, bool bSimple)
	{
		std::string Out = In;
		if (bSimple)
		{
			if (Out.find("HEAVY") == std::string::npos) return Out;
			ReplaceAll(Out, "Hold HEAVY", "Hold ATTACK");
			ReplaceAll(Out, "hold HEAVY", "hold ATTACK");
			if (Out.compare(0, 5, "HEAVY") == 0) Out = "Hold ATTACK" + Out.substr(5);
			ReplaceAll(Out, "HEAVY", "hold ATTACK");
			return Out;
		}
		// (the tips of LGCore::Guides, English and Hinglish, written in the Simple layout's buttons)
		static const char* const Pairs[][2] = {
			{ "Hold FIRE to spin a ring of embers", "Hold LIGHT to spin a ring of embers" },
			{ "Hold ATTACK for a heavy blow: it breaks guards", "HEAVY is a heavy blow: it breaks guards" },
			{ "Tip: hold ATTACK for a heavy blow. It breaks guards", "Tip: HEAVY is a heavy blow. It breaks guards" },
			{ "Tip: ATTACK hold karo = heavy, guard tod do", "Tip: HEAVY dabao, guard tod do" },
			{ "Tap ATTACK in a rhythm for a longer combo", "Tap LIGHT in a rhythm for a longer combo" },
			// (part 2's goal at the lantern line, English and Hindi: Classic has no ATTACK, its heavy blow is HEAVY)
			{ "Break their lanterns: hold ATTACK", "Break their lanterns: HEAVY" },
			{ "उनकी लालटेनें तोड़ो: ATTACK दबाए रखो", "उनकी लालटेनें तोड़ो: HEAVY दबाओ" },
			// (Classic has no FURY button, no JUMP button unless it is asked for, and no tap that picks a foe: Fury is FIRE
			// held, a flick up on the right side jumps, a double tap locks on)
			{ "Tip: FURY is ready. Tap it", "Tip: Fury is ready. Hold FIRE" },
			{ "Tip: FURY taiyaar hai, tap karo", "Tip: Fury taiyaar hai, FIRE hold karo" },
			{ "When FURY shows, tap it: Arin can't be stopped for a while", "When the Fury bar is full, hold FIRE: Arin can't be stopped for a while" },
			{ "Save FURY for a boss's open moment", "Save Fury for a boss's open moment" },
			{ "Tap JUMP to jump, any time. Hold it in the air to glide", "Flick up on the right side to jump. Keep the finger down to glide" },
			{ "Tap JUMP. Hold it in the air to glide over gaps", "Flick up on the right side to jump. Keep the finger down to glide over gaps" },
			{ "Tap an enemy to pick him. Tap him again to let go", "Double tap an enemy to lock on. Again to let go" },
		};
		for (const auto& P : Pairs) if (Out == P[0]) return P[1];
		return Out;
	}

	std::string LayoutInput(const std::string& Input, bool bSimple)
	{
		const bool bCapital = Input.compare(0, 5, "Hold ") == 0;
		const std::string In = bCapital ? "h" + Input.substr(1) : Input;
		std::string Out = bSimple ? Guides::SimpleInput(In) : PhoneInput(In);
		if (bCapital && !Out.empty() && Out[0] == 'h') Out[0] = 'H';
		return Out;
	}

	const char* YardButton(bool bHurl, bool bPhone, bool bSimple)
	{
		if (bHurl) return bPhone && bSimple ? "HOLD ATTACK" : "HEAVY";
		return bPhone && !bSimple ? "LIGHT" : "ATTACK";
	}

	ELookGesture LookGesture(double AgeSeconds, float Dx, float Dy, bool bLocked)
	{
		if (AgeSeconds < 0.2 && -Dy > 80.f && std::fabs(Dx) < -Dy * 0.7f) return ELookGesture::Jump;
		if (bLocked && AgeSeconds < 0.22 && std::fabs(Dx) > 90.f && std::fabs(Dy) < std::fabs(Dx) * 0.6f) return ELookGesture::Switch;
		return ELookGesture::Drag;
	}

	bool IsTap(double AgeSeconds, float Travel) { return AgeSeconds < 0.25 && Travel < 28.f; }
	bool IsDoubleTap(double GapSeconds, float Distance) { return GapSeconds >= 0.0 && GapSeconds < 0.35 && Distance < 140.f; }

	int NextLock(const std::vector<float>& Offsets, float Current, float Dir)
	{
		if (Dir == 0.f) return -1;
		const float Sign = Dir > 0.f ? 1.f : -1.f;
		int Best = -1;
		float BestTurn = 1e9f;
		for (size_t I = 0; I < Offsets.size(); ++I)
		{
			float Turn = (Offsets[I] - Current) * Sign;
			if (std::fabs(Offsets[I] - Current) < 0.01f) continue; // the locked one itself
			if (Turn <= 1.f) Turn += 360.f;
			if (Turn < BestTurn) { BestTurn = Turn; Best = static_cast<int>(I); }
		}
		return Best;
	}

	bool ShouldLift(float FeetZ, float SurfaceZ, float SunkSeconds)
	{
		return SurfaceZ - FeetZ > BuriedMinCm && SunkSeconds > BuriedSeconds;
	}

	HitFeel PhoneHit(float HitStop, float Weight, bool bKill)
	{
		const bool bHeavy = Weight >= 0.55f;
		HitFeel F;
		// (a Cyclone's per-tick stop under 0.04 s keeps its single frame)
		F.HitStop = HitStop < 0.04f ? HitStop : std::max(HitStop, bKill ? 0.13f : bHeavy ? 0.1f : 0.067f);
		F.Trauma = 0.04f + (bHeavy ? 0.1f : 0.f) + (bKill ? 0.12f : 0.f);
		F.BuzzMs = bKill ? 70 : bHeavy ? 42 : 20;
		F.BuzzStrength = bKill ? 1.f : bHeavy ? 0.8f : 0.45f;
		return F;
	}

	float ShakeScale(float Setting)
	{
		return std::min(1.f, std::max(0.f, Setting));
	}

	float AutoFrameTurn(float Off, double SinceManual, float Dt)
	{
		if (SinceManual < 1.5 || std::fabs(Off) <= 35.f || Dt <= 0.f) return 0.f;
		const float Excess = Off - (Off > 0.f ? 35.f : -35.f);
		const float K = 1.f - std::pow(2.f, -Dt / 0.5f);
		return Excess * K;
	}

	float LessonTimeout(ELesson L)
	{
		switch (L)
		{
		case ELesson::Combo: return 30.f;
		case ELesson::Pull: return 20.f;
		case ELesson::Dodge: return 35.f;
		default: return 1e9f;
		}
	}

	float ClampViewPitch(float Pitch)
	{
		return std::min(PitchMax, std::max(PitchMin, Pitch));
	}

	float PitchRecenter(float Pitch, double SinceManual, float Dt)
	{
		if (SinceManual < PitchRecenterAfter || !(Dt > 0.f)) return 0.f;
		const float Target = std::min(RestPitchMax, std::max(RestPitchMin, Pitch));
		const float Off = Target - Pitch;
		if (std::fabs(Off) < 0.05f) return 0.f;
		return Off * (1.f - static_cast<float>(std::exp(-static_cast<double>(Dt) * 0.693147 / PitchRecenterHalfLife)));
	}

	float ClampBossViewPitch(float Pitch)
	{
		return std::min(BossPitchMax, std::max(BossPitchMin, Pitch));
	}

	float ClampGiantViewPitch(float Pitch)
	{
		return std::min(GiantPitchMax, std::max(GiantPitchMin, Pitch));
	}

	float ClampScenePitch(float Pitch)
	{
		return std::min(ScenePitchMax, std::max(ScenePitchMin, Pitch));
	}

	float HeadroomTilt(float ScreenY, float TanHalfV)
	{
		if (!(TanHalfV > 0.f) || ScreenY >= HeadroomEyes - 0.04f) return 0.f;
		const float Deg = 57.29578f * (std::atan(HeadroomEyes * TanHalfV) - std::atan(ScreenY * TanHalfV));
		return std::min(HeadroomMaxTilt, std::max(0.f, Deg));
	}

	bool IsNearLensOccluder(float ExtentX, float ExtentY, float ExtentZ, float SphereRadius, float HitNormalZ)
	{
		if (SphereRadius > 450.f || HitNormalZ > 0.85f) return false;
		const bool bPost = std::max(ExtentX, ExtentY) < 80.f;
		const bool bRail = std::min(ExtentX, ExtentY) < 25.f && ExtentZ < 75.f;
		return bPost || bRail;
	}

	ELesson NextLesson(ELesson L, const LessonState& S)
	{
		if (L != ELesson::None && L != ELesson::Walk && L != ELesson::Wait && L != ELesson::Done && S.FoesAlive == 0) return ELesson::Done;
		switch (L)
		{
		case ELesson::Wait: return S.Time > 0.8f && S.FoesAlive > 0 ? ELesson::Combo : L;
		case ELesson::Combo: return S.ComboCount >= 3 ? ELesson::Pull : L;
		case ELesson::Pull: return S.PullsLanded > S.PullsAt ? ELesson::Dodge : L;
		case ELesson::Dodge: return S.Slips > S.SlipsAt || (S.bSlowed && S.Rolls > S.RollsAt) ? ELesson::Done : L;
		default: return L;
		}
	}

	bool SubtitlesHindi(const std::string& Setting, int Choice, const std::string& DeviceLanguage)
	{
		std::string S;
		for (char C : Setting) S += static_cast<char>(std::tolower(static_cast<unsigned char>(C)));
		if (S == "hi") return true;
		if (S == "en") return false;
		if (Choice == static_cast<int>(ESubtitleChoice::Hindi)) return true;
		if (Choice == static_cast<int>(ESubtitleChoice::English)) return false;
		if (DeviceLanguage.size() < 2) return false;
		const char A = static_cast<char>(std::tolower(static_cast<unsigned char>(DeviceLanguage[0])));
		const char B = static_cast<char>(std::tolower(static_cast<unsigned char>(DeviceLanguage[1])));
		return A == 'h' && B == 'i' && (DeviceLanguage.size() == 2 || DeviceLanguage[2] == '-' || DeviceLanguage[2] == '_');
	}

	std::string SubtitlesRow(bool bOn, bool bHindi)
	{
		return std::string("Subtitles   < ") + (!bOn ? "Off" : bHindi ? "Hindi" : "English") + " >";
	}

	FSubtitles SubtitlesNext(bool bOn, bool bHindi, int Choice, int Dir)
	{
		const int At = (((!bOn ? 2 : bHindi ? 1 : 0) + (Dir < 0 ? -1 : 1)) + 3) % 3;
		if (At == 2) return { false, Choice };
		return { true, static_cast<int>(At == 1 ? ESubtitleChoice::Hindi : ESubtitleChoice::English) };
	}

	std::string RegionOf(const std::string& Tag)
	{
		std::size_t I = 0;
		bool bFirst = true;
		while (I < Tag.size())
		{
			std::size_t E = I;
			while (E < Tag.size() && std::isalnum(static_cast<unsigned char>(Tag[E]))) ++E;
			// (the first part is the language: "in" is the old name of Indonesian; four letters are a script)
			if (!bFirst && E - I == 2 && std::isalpha(static_cast<unsigned char>(Tag[I])) && std::isalpha(static_cast<unsigned char>(Tag[I + 1])))
				return { static_cast<char>(std::toupper(static_cast<unsigned char>(Tag[I]))), static_cast<char>(std::toupper(static_cast<unsigned char>(Tag[I + 1]))) };
			if (E < Tag.size() && Tag[E] != '-' && Tag[E] != '_') break; // (".UTF-8", "@calendar=...")
			bFirst = false;
			I = E + 1;
		}
		return std::string();
	}

	bool InIndia(const std::string& Language, const std::string& Locale, int MinutesBeforeUtc)
	{
		const std::string A = RegionOf(Language), B = RegionOf(Locale);
		if (A == "IN" || B == "IN") return true;
		return MinutesBeforeUtc == IndiaClockMinutes && A != "LK" && B != "LK";
	}

	bool OffersHindi(int Switch, bool bPhone, int Choice, bool bSeen, bool bSubtitles, bool bHindiNow, const std::string& Language, const std::string& Locale, int MinutesBeforeUtc)
	{
		if (Switch <= 0 || bSeen || Choice != static_cast<int>(ESubtitleChoice::NotYet) || !bSubtitles || bHindiNow) return false;
		return Switch >= 2 || (bPhone && InIndia(Language, Locale, MinutesBeforeUtc));
	}

	std::string SubtitleLine(const std::string& Speaker, const std::string& Words)
	{
		return Speaker.empty() ? Words : Speaker + ":  " + Words;
	}
}
