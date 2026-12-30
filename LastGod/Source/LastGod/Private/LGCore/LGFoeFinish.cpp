// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGCore/LGFoeFinish.h"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace LGCore::FoeFinish
{
	namespace
	{
		float Clamp01(float X) { return X < 0.f ? 0.f : X > 1.f ? 1.f : X; }
		float EaseIn(float X) { X = Clamp01(X); return X * X; }
		float EaseOut(float X) { X = Clamp01(X); return 1.f - (1.f - X) * (1.f - X); }
		// 0..1 over [A, B] of U
		float Span(float U, float A, float B) { return Clamp01((U - A) / (B - A)); }

		// the effects every fight already draws (the blow's snow kick, the heavy moves' crack and shockwave, Ash Fury's fire),
		// so a death never asks the GPU for a pipeline the fight has not made; the steam and ice are the Drowned's own
		constexpr const char* Sparks = "/Game/NiagaraExamples/FX_Sparks/NS_Spark_Burst.NS_Spark_Burst";
		// (the game's own point-source flame, drawn by the village's fires: the examples pack's NS_Fire samples a static mesh's surface
		// and, attached to a body, found the raider's axe and drew nothing)
		constexpr const char* Fire = "/Game/VFX/NS_Fire.NS_Fire";
		constexpr const char* Grit = "/Game/NiagaraExamples/FX_Weapons/Impacts/NS_Impact_Concrete.NS_Impact_Concrete";
		constexpr const char* Snow = "/Game/VFX/NS_SnowKick.NS_SnowKick";
		constexpr const char* Steam = "/Game/VFX/NS_Steam.NS_Steam";
		constexpr const char* Ice = "/Game/VFX/NS_IceBurst.NS_IceBurst";
		constexpr const char* Hollow = "/Game/VFX/NS_HollowFlame.NS_HollowFlame";
	}

	EStyle StyleOf(const std::string& KindOrLook)
	{
		// the base name: "Raider0_gen" -> "Raider", "Mardun_v05" -> "Mardun"
		std::string B = KindOrLook.substr(0, KindOrLook.find('_'));
		while (!B.empty() && std::isdigit(static_cast<unsigned char>(B.back()))) B.pop_back();
		if (B == "Raider" || B == "Warden" || B == "Shieldbearer") return EStyle::Ash;
		if (B == "Drowned") return EStyle::Drown;
		if (B == "Hunter" || B == "Wickeye") return EStyle::Snuff;
		if (B == "Thornling") return EStyle::Wither;
		if (B == "Mardun") return EStyle::BossFrost;
		if (B == "Thornwarden") return EStyle::BossThorn;
		if (B == "Veyr") return EStyle::BossFlame; // the drake's rider burns out with its fire
		return EStyle::None;
	}

	const char* StyleName(EStyle S)
	{
		switch (S)
		{
		case EStyle::Ash: return "ash";
		case EStyle::Drown: return "drown";
		case EStyle::Snuff: return "snuff";
		case EStyle::Wither: return "wither";
		case EStyle::BossFrost: return "boss-frost";
		case EStyle::BossThorn: return "boss-thorn";
		case EStyle::BossFlame: return "boss-flame";
		case EStyle::BossStorm: return "boss-storm";
		case EStyle::BossAsh: return "boss-ash";
		case EStyle::BossShadow: return "boss-shadow";
		case EStyle::BossLight: return "boss-light";
		default: return "none";
		}
	}

	float StartAt(bool bBoss, float Settle)
	{
		return bBoss ? std::min(Settle + BossHold, BossLatest) : std::min(Settle + FoeHold, FoeLatest);
	}

	float Progress(bool bBoss, float Settle, float DeathT)
	{
		return Clamp01((DeathT - StartAt(bBoss, Settle)) / Duration(bBoss));
	}

	Shape ShapeAt(EStyle S, float U)
	{
		Shape O;
		U = Clamp01(U);
		switch (S)
		{
		case EStyle::Ash:
		case EStyle::BossAsh:
			// chars and glows over the first 40%, then crumbles down onto its feet, spreading a little as it falls apart
			O.Burn = 1.4f * EaseOut(Span(U, 0.f, 0.4f));
			O.ScaleZ = 1.f - EaseIn(Span(U, 0.25f, 1.f));
			O.ScaleXY = 1.f + 0.12f * Span(U, 0.25f, 1.f);
			O.SinkCm = 15.f * Span(U, 0.6f, 1.f);
			break;
		case EStyle::Drown:
			// wet and cold at once, then slumps fast and spreads over the ground like water
			O.Frost = EaseOut(Span(U, 0.f, 0.25f));
			O.ScaleZ = 1.f - EaseOut(Span(U, 0.1f, 0.85f));
			O.ScaleXY = 1.f + 0.35f * EaseOut(Span(U, 0.1f, 0.85f));
			O.SinkCm = 25.f * Span(U, 0.5f, 1.f);
			break;
		case EStyle::Snuff:
		case EStyle::BossLight:
			// a flare, then the whole body shrinks to a point and lifts a little, like a flame pinched out
			O.Flash = 1.f - Span(U, 0.f, 0.35f);
			O.ScaleXY = O.ScaleZ = 1.f - EaseIn(Span(U, 0.15f, 1.f));
			O.SinkCm = -40.f * Span(U, 0.15f, 1.f);
			break;
		case EStyle::Wither:
		case EStyle::BossThorn:
			// the briars catch, then the body draws in on itself and down into the ground
			O.Burn = 1.4f * EaseOut(Span(U, 0.f, 0.3f));
			O.ScaleXY = 1.f - 0.7f * EaseIn(Span(U, 0.2f, 1.f));
			O.ScaleZ = 1.f - 0.85f * EaseIn(Span(U, 0.2f, 1.f));
			O.SinkCm = 60.f * EaseIn(Span(U, 0.3f, 1.f));
			break;
		case EStyle::BossFrost:
			// frost over him, then he breaks and slumps into steam
			O.Frost = EaseOut(Span(U, 0.f, 0.3f));
			O.Flash = 0.6f * (1.f - Span(U, 0.3f, 0.5f)) * Span(U, 0.25f, 0.3f);
			O.ScaleZ = 1.f - EaseIn(Span(U, 0.35f, 1.f));
			O.ScaleXY = 1.f + 0.25f * Span(U, 0.35f, 1.f);
			O.SinkCm = 40.f * Span(U, 0.6f, 1.f);
			break;
		case EStyle::BossFlame:
			// his fire flares over him, then burns him down from the top
			O.Burn = 1.4f * EaseOut(Span(U, 0.f, 0.3f));
			O.Flash = 0.8f * (1.f - Span(U, 0.f, 0.3f));
			O.ScaleZ = 1.f - EaseIn(Span(U, 0.3f, 1.f));
			O.ScaleXY = 1.f - 0.3f * Span(U, 0.5f, 1.f);
			break;
		case EStyle::BossStorm:
			// lit by her own storm, then torn apart sideways and gone up
			O.Flash = 0.5f + 0.5f * std::sin(U * 40.f) * (1.f - U);
			O.ScaleXY = 1.f + 0.4f * EaseIn(Span(U, 0.4f, 1.f));
			O.ScaleZ = 1.f - EaseIn(Span(U, 0.3f, 1.f));
			O.SinkCm = -60.f * Span(U, 0.3f, 1.f);
			break;
		case EStyle::BossShadow:
			// he folds down into the dark without a light
			O.ScaleXY = 1.f - 0.5f * EaseIn(Span(U, 0.f, 1.f));
			O.ScaleZ = 1.f - EaseIn(Span(U, 0.f, 1.f));
			O.SinkCm = 80.f * EaseIn(Span(U, 0.2f, 1.f));
			break;
		default:
			O.ScaleZ = 1.f - U;
			break;
		}
		O.ScaleXY = std::max(O.ScaleXY, 0.02f);
		O.ScaleZ = std::max(O.ScaleZ, 0.02f);
		return O;
	}

	std::vector<Burst> Bursts(EStyle S)
	{
		// system, scale, up cm, at, low end, attached }. The first low-end entry is what a LowEnd tier shows: the most
		// legible one
		switch (S)
		{
		case EStyle::Ash: return {
			{ Fire, 0.55f, 50.f, 0.f, true, true },     // the body burns down to ash
			{ Sparks, 1.2f, 90.f, 0.25f, false, false }, // embers fly off it
			{ Grit, 1.0f, 0.f, 0.75f, false, false } };  // and its ash scatters on the ground
		case EStyle::Drown: return {
			{ Steam, 1.3f, 50.f, 0.f, true, false },    // the cold water boils off in steam
			{ Snow, 1.8f, 0.f, 0.3f, false, false } };  // and slaps the ground
		case EStyle::Snuff: return {
			{ Fire, 0.4f, 90.f, 0.f, true, true },      // the wick's flame flares over the body...
			{ Steam, 0.6f, 110.f, 0.6f, false, false } }; // ...and is pinched out in a puff of smoke
		case EStyle::Wither: return {
			{ Fire, 0.45f, 40.f, 0.f, true, true },     // the briars catch
			{ Grit, 1.1f, 0.f, 0.4f, false, false } };  // and break up into the ground
		case EStyle::BossFrost: return {
			{ Ice, 2.2f, 120.f, 0.3f, true, false },
			{ Steam, 1.8f, 80.f, 0.35f, true, false },
			{ Snow, 3.0f, 0.f, 0.6f, false, false } };
		case EStyle::BossThorn: return {
			{ Fire, 1.0f, 60.f, 0.f, true, true },
			{ Grit, 2.4f, 0.f, 0.3f, true, false },
			{ Sparks, 2.2f, 150.f, 0.5f, false, false } };
		case EStyle::BossFlame: return {
			{ Hollow, 1.4f, 0.f, 0.f, true, true },
			{ Sparks, 2.4f, 150.f, 0.1f, true, false },
			{ Grit, 2.0f, 0.f, 0.8f, false, false } };
		case EStyle::BossStorm: return {
			{ Sparks, 2.6f, 150.f, 0.f, true, false },
			{ Snow, 3.0f, 0.f, 0.3f, true, false },
			{ Sparks, 2.0f, 250.f, 0.6f, false, false } };
		case EStyle::BossAsh: return {
			{ Fire, 1.0f, 60.f, 0.f, true, true },
			{ Sparks, 2.0f, 150.f, 0.2f, true, false },
			{ Grit, 2.2f, 0.f, 0.7f, false, false } };
		case EStyle::BossShadow: return {
			{ Steam, 1.6f, 40.f, 0.f, true, false },
			{ Grit, 1.8f, 0.f, 0.6f, false, false } };
		case EStyle::BossLight: return {
			{ Sparks, 3.0f, 180.f, 0.f, true, false },
			{ Sparks, 1.8f, 120.f, 0.5f, true, false },
			{ Steam, 0.8f, 150.f, 0.85f, false, false } };
		default: return {};
		}
	}

	float ArmRestBelowDeg(float ShoulderOverSnowCm, float ArmCm)
	{
		if (!(ArmCm > 1.f)) return 0.f;
		const float MaxSin = std::sin(ArmMaxBelowDeg * 3.14159265f / 180.f);
		const float S = std::fmin(std::fmax((ShoulderOverSnowCm - ArmRestOverSnow) / ArmCm, 0.f), MaxSin);
		return std::asin(S) * 180.f / 3.14159265f;
	}

	float ArmFallShare(float T)
	{
		const float U = Clamp01(T / ArmFall);
		return U * U;
	}

	std::vector<int> DueBursts(EStyle S, float U, int& Next, bool bBoss, bool bLowFx, bool bQuiet)
	{
		std::vector<int> Out;
		const std::vector<Burst> All = Bursts(S);
		int LowLeft = bBoss ? 2 : LowEndMaxBursts;
		for (int I = 0; I < static_cast<int>(All.size()); ++I)
		{
			const Burst& B = All[static_cast<size_t>(I)];
			const bool bWanted = (!bLowFx || (B.bLowEnd && LowLeft-- > 0)) && !(bQuiet && B.bAttach);
			if (I < Next || U < B.At) continue;
			Next = I + 1;
			if (bWanted) Out.push_back(I);
		}
		return Out;
	}
}
