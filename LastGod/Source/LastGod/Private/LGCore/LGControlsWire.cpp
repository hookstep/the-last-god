// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGCore/LGControlsWire.h"
#include <algorithm>
#include <sstream>

namespace LGCore
{
namespace Wire
{
	using Guides::EMove;
	using Guides::EHint;

	Controls::Custom LayoutOf(const std::string& Text)
	{
		Controls::Custom C;
		if (!Controls::LoadLayout(Text, C)) C = Controls::Custom();
		return C;
	}

	SettingsOut Migrate(const SettingsIn& In)
	{
		SettingsOut Out;
		Out.Scheme = In.Scheme == static_cast<int>(EScheme::Classic) ? In.Scheme : static_cast<int>(EScheme::Simple);
		if (In.LayoutVersion >= 2)
		{
			Controls::Custom C;
			if (Controls::LoadLayout(In.LayoutText, C)) Out.LayoutText = In.LayoutText;
			else { Out.LayoutText = Controls::SaveLayout(Controls::Custom()); Out.bChanged = true; }
			Out.bChanged = Out.bChanged || Out.Scheme != In.Scheme;
			return Out;
		}
		// a 1.0.30 file (or a new install): the old IA_* offsets name buttons that no longer exist, so the layout is the new
		// default; only the global size carries over
		Controls::Custom C;
		C.Scale = std::min(Controls::ScaleMax, std::max(Controls::ScaleMin, In.ButtonScale == In.ButtonScale ? In.ButtonScale : 1.f));
		Out.LayoutText = Controls::SaveLayout(C);
		Out.bShowCard = (In.bTutorialDone || In.bHasSave) && !In.bCardSeen;
		Out.bChanged = true;
		return Out;
	}

	int MoveOfNote(const std::string& N)
	{
		if (N == "roll" || N == "sidestep" || N == "slip") return static_cast<int>(EMove::Dodge);
		if (N == "block" || N == "parry" || N == "guard" || N == "power_EM" || N == "power_ER") return static_cast<int>(EMove::Block);
		if (N == "pull") return static_cast<int>(EMove::Pull);
		if (N == "jump" || N == "glide") return static_cast<int>(EMove::Jump);
		if (N == "surge" || N == "power_EP") return static_cast<int>(EMove::Fire);
		if (N == "fury_r" || N == "fury_shiftq") return static_cast<int>(EMove::Fury);
		return -1;
	}

	int MoveOfInput(const std::string& Input)
	{
		if (Input == "hold L") return static_cast<int>(EMove::Fire);   // Ember Cyclone: FIRE held on the phone
		if (Input == "hold H") return static_cast<int>(EMove::Heavy);  // Updraft
		if (Input.rfind("hold Q", 0) == 0) return static_cast<int>(EMove::Block);
		std::istringstream S(Input);
		std::string W, Last;
		while (S >> W)
			if (W == "L" || W == "H" || W == "E" || W == "F") Last = W;
		if (Last == "L") return static_cast<int>(EMove::Attack);
		if (Last == "H") return static_cast<int>(EMove::Heavy);
		if (Last == "E") return static_cast<int>(EMove::Pull);
		if (Last == "F") return static_cast<int>(EMove::Fire);
		return -1;
	}

	void HintTracker::Tick(const Frame& F, unsigned Used)
	{
		St.Learned |= Used;
		auto Has = [Used](EMove M) { return (Used & Bit(M)) != 0; };
		if (Has(EMove::Block)) { S.BlockableDeaths = 0; S.LowHealthNoDodge = 0.f; }
		if (Has(EMove::Dodge)) { S.UnblockableDeaths = 0; S.LowHealthNoDodge = 0.f; }
		if (Has(EMove::Pull)) S.FarFoeNoPull = 0.f;
		if (Has(EMove::Use)) S.StuckAtPrompt = 0.f;
		if (Has(EMove::Fury)) S.FuryFullUnused = 0.f;
		S.bHasFire = F.bHasFire;
		S.bHasTethers = F.bHasTethers;
		S.bBusy = F.bBusy;
		if (!F.bAlive) { bWasFight = false; return; }
		// a prompt standing unanswered
		S.StuckAtPrompt = F.bPromptUp && !Has(EMove::Use) ? S.StuckAtPrompt + F.Dt : 0.f;
		S.FuryFullUnused = F.bFuryFull ? S.FuryFullUnused + F.Dt : 0.f;
		if (F.bInFight)
		{
			if (!bWasFight) { bFightHeavy = bFightFire = false; }
			bFightHeavy = bFightHeavy || Has(EMove::Heavy);
			bFightFire = bFightFire || Has(EMove::Fire);
			S.LowHealthNoDodge = F.HealthFrac < 0.3f && !Has(EMove::Dodge) && !Has(EMove::Block) ? S.LowHealthNoDodge + F.Dt : 0.f;
			S.FarFoeNoPull = F.bFarMarkedFoe && !Has(EMove::Pull) ? S.FarFoeNoPull + F.Dt : S.FarFoeNoPull;
		}
		else
		{
			if (bWasFight)
			{
				// a fight won: the moves it never used
				S.FightsNoHeavy = bFightHeavy ? 0 : S.FightsNoHeavy + 1;
				if (F.bHasFire) S.FightsNoFire = bFightFire ? 0 : S.FightsNoFire + 1;
			}
			S.LowHealthNoDodge = 0.f;
			S.FarFoeNoPull = 0.f;
		}
		bWasFight = F.bInFight;
	}

	void HintTracker::OnDeath(Guides::EDeath Cause)
	{
		bWasFight = false; // a fight lost is not a fight won without a heavy
		if (Cause == Guides::EDeath::Blockable) ++S.BlockableDeaths;
		else if (Cause == Guides::EDeath::Unblockable) ++S.UnblockableDeaths;
	}

	EHint HintTracker::Poll(double Now)
	{
		const EHint H = Guides::Pick(S, St, Now);
		if (H == EHint::None) return H;
		Guides::MarkShown(St, H, Now);
		// the struggle that called for it starts counting again (the hint's own cooldown keeps it quiet meanwhile)
		switch (H)
		{
		case EHint::Block: S.BlockableDeaths = 0; break;
		case EHint::Dodge: S.UnblockableDeaths = 0; S.LowHealthNoDodge = 0.f; break;
		case EHint::Use: S.StuckAtPrompt = 0.f; break;
		case EHint::Pull: S.FarFoeNoPull = 0.f; break;
		case EHint::Fury: S.FuryFullUnused = 0.f; break;
		case EHint::Heavy: S.FightsNoHeavy = 0; break;
		case EHint::Fire: S.FightsNoFire = 0; break;
		default: break;
		}
		return H;
	}

	std::string StepLine(Controls::EStep S, bool bHinglish, bool bRetry)
	{
		using Controls::EStep;
		const char* Line = "";
		switch (S)
		{
		case EStep::Move: Line = bHinglish ? "Left side drag karo, chalo" : "Drag left side to walk"; break;
		case EStep::Attack: Line = bHinglish ? "ATTACK tap karo" : "Tap ATTACK"; break;
		case EStep::Heavy: Line = bHinglish ? "ATTACK hold karo, zor se maaro" : "Hold ATTACK to smash"; break;
		case EStep::Dodge: Line = bHinglish ? "DODGE tap = roll" : "Tap DODGE to roll"; break;
		case EStep::Guard: Line = bHinglish ? "DODGE hold = block" : "Hold DODGE to block"; break;
		case EStep::Context: Line = bHinglish ? "PULL dabao, kheench lo" : "Tap PULL to drag him in"; break;
		case EStep::Target: Line = bHinglish ? "Enemy pe tap karo, use chuno" : "Tap an enemy to pick him"; break;
		case EStep::Done: Line = bHinglish ? "Gaon bachao!" : "Defend the village!"; break;
		}
		if (!bRetry || S == EStep::Done) return Line;
		return std::string(bHinglish ? "Aise: " : "Like this: ") + Line;
	}

	int StepButton(Controls::EStep S)
	{
		using Controls::EStep;
		using Controls::ETouch;
		switch (S)
		{
		case EStep::Move: return -1;
		case EStep::Attack: case EStep::Heavy: return static_cast<int>(ETouch::Attack);
		case EStep::Dodge: case EStep::Guard: return static_cast<int>(ETouch::Dodge);
		case EStep::Context: return static_cast<int>(ETouch::Pull); // (the practice's chain step rings PULL, its own button now)
		default: return -2;
		}
	}

	std::string FuryEffect(double DamageMul, double TakenMul, double Seconds, bool bHinglish, bool bShort)
	{
		const int Up = static_cast<int>((DamageMul - 1.0) * 100.0 + 0.5), Less = static_cast<int>((1.0 - TakenMul) * 100.0 + 0.5), Secs = static_cast<int>(Seconds + 0.5);
		return bHinglish ? "+" + std::to_string(Up) + "% damage, " + std::to_string(Less) + "% kam chot, " + std::to_string(Secs) + " s"
			: "+" + std::to_string(Up) + "% damage, " + std::to_string(Less) + (bShort ? "% less taken, " : "% less damage taken, ") + std::to_string(Secs) + " s";
	}

	std::string FuryToast(double Seconds)
	{
		return "FURY: " + FuryEffect(FuryDamageMul, FuryTakenMul, Seconds, false, false);
	}

	std::string CardLine(ECard C, bool bHinglish)
	{
		switch (C)
		{
		case ECard::Use: return bHinglish ? "USE dabao: kholo, jalao, baat karo" : "Tap USE to open, light or speak";
		case ECard::Jump: return bHinglish ? "JUMP dabao. Hawa mein hold = glide" : "Tap JUMP. Hold it in the air to glide";
		case ECard::Fire: return bHinglish ? "Aag jaag gayi: FIRE tap karo, jala do" : "The ember is awake: tap FIRE to burn";
		case ECard::Fury: return std::string(bHinglish ? "FURY taiyaar hai: tap karo. " : "FURY full: tap it. ") + FuryEffect(FuryDamageMul, FuryTakenMul, FuryMaxSeconds, bHinglish, true);
		case ECard::AutoRun: return bHinglish ? "Stick ko upar tak dabake rakho: auto-run" : "Hold the stick all the way up: auto-run";
		case ECard::AutoAttack: return bHinglish ? "ATTACK pe swipe up: auto-attack. Rokne ko tap" : "Swipe up on ATTACK: auto-attack. Tap to stop";
		case ECard::Powers: return bHinglish ? "Block karo, phir angootha FIRE pe rakho" : "Block, then rest your thumb on FIRE";
		case ECard::Look: return bHinglish ? "EYE dabake rakho aur ghumao: charon taraf dekho" : "Hold EYE and drag to look all around";
		default: return std::string();
		}
	}

	int HudLessonsAtLoad(int Saved, bool bHasSave, bool bTutorialDone, bool bPracticeDone, int CardsSeen)
	{
		if (Saved == HudNewPlayer || Saved == HudEverything) return Saved;
		return bHasSave || bTutorialDone || bPracticeDone || CardsSeen != 0 ? HudEverything : HudNewPlayer;
	}

	ECard CardOf(Controls::ETouch B)
	{
		switch (B)
		{
		case Controls::ETouch::Jump: return ECard::Jump;
		case Controls::ETouch::Fire: return ECard::Fire;
		case Controls::ETouch::Fury: return ECard::Fury;
		case Controls::ETouch::Look: return ECard::Look;
		default: return ECard::Count;
		}
	}

	unsigned HudShown(int HudLessons, int CardsSeen, bool bAutomatedRun)
	{
		if (HudLessons != HudNewPlayer || bAutomatedRun) return ~0u;
		unsigned M = ~0u;
		for (int B = 0; B < static_cast<int>(Controls::ETouch::Count); ++B)
		{
			const ECard C = CardOf(static_cast<Controls::ETouch>(B));
			if (C != ECard::Count && !CardSeen(CardsSeen, C)) M &= ~(1u << B);
		}
		return M;
	}

	bool HudRunShown(int HudLessons, int CardsSeen, bool bAutomatedRun)
	{
		return HudLessons != HudNewPlayer || bAutomatedRun || CardSeen(CardsSeen, ECard::AutoRun);
	}

	bool HudUseInReachOnly(int HudLessons, bool bAutomatedRun) { return HudLessons == HudNewPlayer && !bAutomatedRun; }

	bool LookCardDue(int HudLessons, int CardsSeen, bool bFoeNear, bool bPrompt, bool bPracticeDone, double Now, double LastCardAt)
	{
		return HudLessons == HudNewPlayer && CardSeen(CardsSeen, ECard::Jump) && !CardSeen(CardsSeen, ECard::Look)
			&& !bFoeNear && !bPrompt && bPracticeDone && Now - LastCardAt >= CardGap;
	}

	std::string NewControlsCard()
	{
		return "New, simpler controls\n\n"
			"ATTACK   tap to strike, hold for a heavy blow\n"
			"DODGE    tap to roll, hold to block\n"
			"FIRE     tap to burn, hold to spin embers\n"
			"JUMP is its own button. One button reads USE or PULL by what is in reach\n"
			"FURY lights up when it is ready. Tap an enemy to pick him.\n\n"
			"Change it any time in Settings > Controls.";
	}

	std::string DefaultKey(const std::string& Action)
	{
		const KeyNames K;
		if (Action == "IA_Light") return K.Light;
		if (Action == "IA_Heavy") return K.Heavy;
		if (Action == "IA_Roll") return K.Roll;
		if (Action == "IA_Pull") return K.Pull;
		if (Action == "IA_Guard") return K.Guard;
		if (Action == "IA_Surge") return K.Surge;
		if (Action == "IA_Fury") return K.Fury;
		if (Action == "IA_Jump") return K.Jump;
		if (Action == "IA_Lock") return K.Lock;
		return std::string();
	}

	std::string PadButton(const std::string& Action)
	{
		if (Action == "IA_Light") return "X";
		if (Action == "IA_Heavy") return "Y";
		if (Action == "IA_Roll") return "B";
		if (Action == "IA_Pull") return "RT";
		if (Action == "IA_Guard") return "LT";
		if (Action == "IA_Surge") return "RB";
		if (Action == "IA_Fury") return "D-pad up";
		if (Action == "IA_Jump") return "A";
		if (Action == "IA_Lock") return "R3";
		return std::string();
	}

	KeyNames PadNames()
	{
		KeyNames K;
		K.Light = PadButton("IA_Light"); K.Heavy = PadButton("IA_Heavy"); K.Roll = PadButton("IA_Roll"); K.Pull = PadButton("IA_Pull");
		K.Guard = PadButton("IA_Guard"); K.Surge = PadButton("IA_Surge"); K.Fury = PadButton("IA_Fury"); K.Jump = PadButton("IA_Jump"); K.Lock = PadButton("IA_Lock");
		return K;
	}

	std::string PracticeLine(EPractice P, EInput In, const KeyNames& K)
	{
		const bool bTouch = In == EInput::Touch, bPad = In == EInput::Gamepad;
		switch (P)
		{
		case EPractice::Combo:
			if (bTouch) return "Practice 1/3 \xC2\xB7 Tap LIGHT three times in a row: a combo";
			// (the mouse button is named only while the key is the default: a rebound key is the player's own word)
			return "Practice 1/3 \xC2\xB7 Press " + K.Light + (bPad || K.Light != KeyNames().Light ? "" : " (or left mouse)") + " three times in a row: a combo";
		case EPractice::Pull:
			if (bTouch) return "Practice 2/3 \xC2\xB7 Step back from a raider, then tap PULL: the chain drags it to you";
			return "Practice 2/3 \xC2\xB7 Step back from a raider, then press " + K.Pull + ": the chain drags it to you";
		case EPractice::DodgeNow:
			if (bTouch) return "Now! Tap DODGE";
			return bPad ? "Now! Press " + K.Roll + " to dodge" : "Now! Press Shift (or " + K.Roll + ") to dodge";
		}
		return std::string();
	}

	std::string StoneKeysLine(EInput In, const KeyNames& K)
	{
		if (In == EInput::Gamepad) return "stick choose   " + K.Light + " buy   " + K.Pull + " leave";
		return "W / S choose   " + K.Light + " buy   " + K.Pull + " leave";
	}

	std::string PowerKey(int Power, const KeyNames& K)
	{
		return K.Guard + "+" + (Power <= 0 ? K.Light : Power == 1 ? K.Heavy : K.Surge);
	}

	std::string ControlsPageKeys(const KeyNames& K)
	{
		return "W A S D  move   Shift  run / roll   " + K.Roll + "  roll   " + K.Jump + "  jump   Mouse  camera\n"
			+ K.Light + " / left mouse  light   " + K.Heavy + " / right mouse  heavy   " + K.Pull + "  Tether Pull / use\n"
			+ K.Guard + "  guard (with " + K.Light + " / " + K.Heavy + " / " + K.Surge + ": the ember powers)   " + K.Surge + "  Ember Surge   " + K.Fury + "  Ash Fury\n"
			+ K.Lock + " / middle mouse  lock on   hold Left Alt  look around   Esc  pause\n"
			"In the move list L is a light blow (" + K.Light + ") and H a heavy blow (" + K.Heavy + ").\n\n"
			"Dodge just before a blow lands: time slows and the foe is open.";
	}

	std::string ControlsPage(bool bTouch, bool bSimple)
	{
		if (!bTouch) return ControlsPageKeys(KeyNames());
		if (!bSimple)
			return "LIGHT     attack: tap in a rhythm for a combo, hold to charge\n"
				"HEAVY     a heavy blow: ends a combo, breaks guards\n"
				"DODGE     tap to roll (with the stick: that way)   hold to guard\n"
				"              guard + LIGHT / HEAVY / FIRE: the ember powers\n"
				"PULL      Tether Pull: hook a foe   (USE when a prompt shows)\n"
				"FIRE      Ember Surge   hold it when the Fury bar is full: Ash Fury\n\n"
				"Left side        move: push past the ring to run\n"
				"Right side       drag to turn the camera\n"
				"                     flick up to jump (keep the finger down to glide)\n"
				"                     double tap to lock on   flick sideways to switch target\n\n"
				"Dodge just before a blow lands: time slows and the foe is open.";
		return "ATTACK    tap: a blow, tap in a rhythm for a combo\n"
			"              hold: a heavy blow (keep holding: Updraft)\n"
			"DODGE     tap: roll (the stick picks the way)   hold: BLOCK\n"
			"              while blocking, rest your thumb on ATTACK or FIRE: the ember powers\n"
			"FIRE      tap: Ember Surge   hold: Ember Cyclone\n"
			"USE / PULL   one button: its word says what it does now\n"
			"JUMP      its own button (hold in the air to glide)\n"
			"FURY      the small button by ATTACK: lit when the Fury bar is full, a ring runs down while it burns\n"
			"EYE       hold and drag: look all around while Arin keeps his way; let go: the camera comes back\n\n"
			"Left side        move: push past the ring to run\n"
			"Right side       drag to look around, up and down too   tap an enemy to pick him (tap again: back to auto)\n"
			"                     flick sideways to switch target\n\n"
			"Block just as a blow lands to parry: the foe is open.";
	}

	int AimPick(const AimCand* C, int N, float ReachM, float ExtraM)
	{
		const float Far = ReachM + (ExtraM > 0.f ? ExtraM : 0.f);
		for (int I = 0; I < N; ++I) if (C[I].bLocked && C[I].DistM < Far) return I;
		for (int I = 0; I < N; ++I) if (C[I].bSoft && C[I].DistM < Far) return I;
		int Best = -1;
		for (int I = 0; I < N; ++I)
			if (C[I].DistM < ReachM && C[I].OffDeg < AimFrontDeg && (Best < 0 || C[I].Score < C[Best].Score)) Best = I;
		return Best;
	}

	float AimStepM(float DistM, float ReachM, float LungeM, float ExtraM)
	{
		if (LungeM > 0.f || ExtraM <= 0.f) return 0.f;
		const float Gap = DistM - (ReachM - 0.5f);
		return Gap <= 0.f ? 0.f : Gap < ExtraM ? Gap : ExtraM;
	}
}
}
