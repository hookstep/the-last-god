// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// the wiring of
// LGCore/LGFoeBrain.h into ALGEnemy. The rules and every number are there, tested without the engine; here a foe only looks
// (where Arin stands, whether he is seen, whose turn it is) and does what the rule says. Each rule has its own switch and
// lg.FoeRules masks them all: 0 plays as 1.0.49.
#include "LGEnemy.h"
#include "LGAttackTokenSubsystem.h"
#include "LGAudio.h"
#include "LGAnim.h"
#include "LGCharacter.h"
#include "LGComboComponent.h"
#include "LGLaterOpen.h"
#include "LGFX.h"
#include "LGGameMode.h"
#include "LGSave.h"
#include "LGCore/LGDifficulty.h"
#include "LGCore/LGRules.h"
#include "LGChapter.h"
#include "LGFoes.h"
#include "LGGameplay.h"
#include "LGHealthComponent.h"
#include "LastGod.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace FB = LGCore::FoeBrain;

namespace
{
	TAutoConsoleVariable<int32> CVarFoeRules(TEXT("lg.FoeRules"), 2047, TEXT("1.0.50: how the foes think, a mask of LGCore/LGFoeBrain.h's rules (1 turns, 2 tells, 4 openings, 8 distance, 16 rush, 32 habits, 64 gaits, 128 aim, 256 own blows, 512 howl, 1024 help); 0 plays as 1.0.49"));
	struct FFoeRuleSwitch { FB::ERule Rule; TAutoConsoleVariable<int32> On; FFoeRuleSwitch(FB::ERule R, const TCHAR* Name, const TCHAR* Help) : Rule(R), On(Name, 1, Help) {} };
	FFoeRuleSwitch GFoeRuleSwitches[] = {
		{ FB::Turns, TEXT("lg.FoeTurns"), TEXT("1.0.50 rule 1: foes take turns to land their blows and wait on Arin's flanks (0: 1.0.49)") },
		{ FB::Tells, TEXT("lg.FoeTells"), TEXT("1.0.50 rule 2: the shortest tells, amber and red glows, the flash 0.45 s before a blow lands (0: 1.0.49)") },
		{ FB::Openings, TEXT("lg.FoeOpenings"), TEXT("1.0.50 rule 3: every attack ends in an opening (0: 1.0.49)") },
		{ FB::Distance, TEXT("lg.FoeDistance"), TEXT("1.0.50 rule 4: bosses pick their blow by distance (0: 1.0.49)") },
		{ FB::Rush, TEXT("lg.FoeRush"), TEXT("1.0.50 rule 5: no boss vanishes, he rushes round Arin in sight (0: 1.0.49)") },
		{ FB::Habits, TEXT("lg.FoeHabits"), TEXT("1.0.50 rule 6: foes answer a habit (0: 1.0.49)") },
		{ FB::Gaits, TEXT("lg.FoeGaits"), TEXT("1.0.50 rule 7: each kind moves its own way (0: 1.0.49)") },
		{ FB::Aim, TEXT("lg.FoeAim"), TEXT("1.0.50 rule 8: shooters need sight, lead a runner, cut off the way out (0: 1.0.49)") },
		{ FB::OwnBlows, TEXT("lg.FoeOwnBlows"), TEXT("1.0.50 rule 9: a foe's big blow staggers the foes it meets (0: 1.0.49)") },
		{ FB::Howl, TEXT("lg.FoeHowl"), TEXT("1.0.50 rule 10: Veyr's howl is choked by striking his chest (0: 1.0.49)") },
		{ FB::Help, TEXT("lg.FoeHelp"), TEXT("1.0.50 rule 11: after three deaths on a beat, a little more time (0: 1.0.49)") },
	};
	TAutoConsoleVariable<int32> CVarFoeSpread(TEXT("lg.FoeSpread"), 1, TEXT("1.0.50: foes near Arin slide away from one another, and those who wait on his flank step apart (0: 1.0.41 to 1.0.49, where the slide's sign was turned round and drew them together). Off with lg.FoeRules 0"));
	const FLinearColor MindAmber(1.f, 0.55f, 0.08f), MindRed(1.f, 0.06f, 0.03f); // (the flash keeps them: white washes out)
	FB::EBoss MindBossOf(ELGFoeKind K)
	{
		switch (K)
		{
		case ELGFoeKind::Thornwarden: return FB::EBoss::Thornwarden;
		default: return FB::EBoss::None;
		}
	}
	// a blow by its name, in small letters as the rules write it. (A packaged game gives a name back in the first spelling anybody gave it:
	// "Thorns" and "Wave" for ours, measured. Letter by letter a Thornling's thorns and Mardun's wave were plain strikes there)
	FB::EBlow BlowNamed(const FName& N, bool bLunge = false, bool bHeavy = false) { return FB::BlowOf(N.IsNone() ? "" : TCHAR_TO_UTF8(*N.ToString().ToLower()), bLunge, bHeavy); }
	// is he between the picture's left and right edge?
	bool InLens(const AActor* Who)
	{
		const APlayerController* PC = Who->GetWorld()->GetFirstPlayerController();
		if (!PC || !PC->PlayerCameraManager) return true;
		const FVector To = Who->GetActorLocation() - PC->PlayerCameraManager->GetCameraLocation();
		return FMath::Abs(FMath::FindDeltaAngleDegrees(PC->PlayerCameraManager->GetCameraRotation().Yaw, To.Rotation().Yaw)) < PC->PlayerCameraManager->GetFOVAngle() * 0.5f;
	}
}

#if !UE_BUILD_SHIPPING
namespace
{
	uint64 ThinkFrom = 0, ThinkSum = 0, ThinkWorst = 0, ThinkFrame = 0, ThinkOf = 0;
	int32 ThinkDepth = 0, ThinkFrames = 0;
	double ThinkSaid = 0.0;
}
ALGEnemy::FThink::FThink() { if (ThinkDepth++ == 0) ThinkFrom = FPlatformTime::Cycles64(); }
ALGEnemy::FThink::~FThink()
{
	if (--ThinkDepth > 0) return;
	const uint64 Took = FPlatformTime::Cycles64() - ThinkFrom;
	if (ThinkOf != GFrameCounter) { ThinkOf = GFrameCounter; ++ThinkFrames; ThinkFrame = 0; }
	ThinkSum += Took;
	ThinkFrame += Took;
	ThinkWorst = FMath::Max(ThinkWorst, ThinkFrame);
	const double Now = FPlatformTime::Seconds();
	if (Now - ThinkSaid < 10.0) return;
	if (ThinkSaid > 0.0) UE_LOG(LogLastGod, Log, TEXT("FoeThink: %.3f ms a frame, the worst %.3f ms, over %d frames"), FPlatformTime::ToMilliseconds64(ThinkSum) / FMath::Max(1, ThinkFrames), FPlatformTime::ToMilliseconds64(ThinkWorst), ThinkFrames);
	ThinkSaid = Now;
	ThinkSum = ThinkWorst = 0;
	ThinkFrames = 0;
}
#endif

int32 ALGEnemy::FoeRules()
{
	// (read once a frame: eight foes ask it many times)
	static uint64 Frame = 0;
	static int32 Rules = 0;
	if (Frame != GFrameCounter)
	{
		Frame = GFrameCounter;
		static const int32 Cmd = [] { int32 V = -1; FParse::Value(LGLaunch::Line(), TEXT("devFoeRules="), V); return V; }();
		Rules = Unleashed() ? (Cmd >= 0 ? Cmd : CVarFoeRules.GetValueOnGameThread()) & FB::All : 0;
		for (const FFoeRuleSwitch& S : GFoeRuleSwitches) if (S.On.GetValueOnGameThread() == 0) Rules &= ~static_cast<int32>(S.Rule);
		// (one help after a defeat at a time: where the quiet help of lg.QuietHelp is in the game and on, rule 11 stands back. Asked for
		// by its name, so that a build without it knows none)
		static const IConsoleVariable* const QuietHelp = IConsoleManager::Get().FindConsoleVariable(TEXT("lg.QuietHelp"), false);
		if (QuietHelp && QuietHelp->GetInt() != 0) Rules &= ~static_cast<int32>(FB::Help);
	}
	return Rules;
}

bool ALGEnemy::InPacedFight() const
{
	if (PacedFrame != GFrameCounter)
	{
		PacedFrame = GFrameCounter;
		const ULGAttackTokenSubsystem* Tokens = GetWorld() ? GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>() : nullptr;
		const bool bWas = bPacedFight;
		bPacedFight = Tokens && Tokens->Paced();
		if (bPacedFight && !bWas) bYardFight = static_cast<bool>(TActorIterator<ALGDrumback>(GetWorld())); // (whose pace it is, asked once: the beast sets its own)
	}
	return bPacedFight;
}

// (none of them in the drum yard, which has rules of its own. In any other fight that sets its own pace, ULGAttackTokenSubsystem::SetPace,
// the pace gives the turns, and only rule 1 stands back)
bool ALGEnemy::Rule(FB::ERule R) const { return !bDummy && !GuardMount.IsValid() && FB::Has(FoeRules(), R) && (!InPacedFight() || (R != FB::Turns && !bYardFight)); }

// (the drum yard has its own drift, LGCore::WaitDrift, and its guards their line)
bool ALGEnemy::SpreadOn() const { return CVarFoeSpread.GetValueOnGameThread() != 0 && FoeRules() != 0 && !GuardMount.IsValid() && !InPacedFight(); }

FB::EFoe ALGEnemy::BrainKind() const
{
	if (IsBoss()) return FB::EFoe::Boss;
	switch (Kind)
	{
	case ELGFoeKind::Hunter: return IsWickeye() ? FB::EFoe::Wickeye : FB::EFoe::Raider;
	case ELGFoeKind::Shieldbearer: return FB::EFoe::Shieldbearer;
	case ELGFoeKind::Warden: return FB::EFoe::Warden;
	case ELGFoeKind::Drowned: return FB::EFoe::Drowned;
	case ELGFoeKind::Thornling: return FB::EFoe::Thornling;
	default: return Shell.Intact() ? FB::EFoe::Rimeshell : FB::EFoe::Raider;
	}
}

FB::EBlow ALGEnemy::PresentBlow() const
{
	if (KindAttack == TEXT("aim")) return FB::EBlow::WickBolt;
	if (Kind == ELGFoeKind::Veyr && KindAttack.IsNone() && VeyrPhased())
	{
		const LGCore::VeyrFight::EAttack A = static_cast<LGCore::VeyrFight::EAttack>(VeyrAttack);
		return A == LGCore::VeyrFight::EAttack::Sweep ? FB::EBlow::Sweep : A == LGCore::VeyrFight::EAttack::Howl || bHeavy ? FB::EBlow::Heavy : bLunge ? FB::EBlow::Lunge : FB::EBlow::Strike;
	}
	return BlowNamed(KindAttack, bLunge, bHeavy);
}

bool ALGEnemy::IsRedBlow() const
{
	const FB::EBlow B = PresentBlow();
	return FB::IsRed(B, IsBoss()) || (Kind == ELGFoeKind::Veyr && B == FB::EBlow::Sweep) || KindAttack == TEXT("burst");
}

// what the mode and the pace make of a wind-up (as SetState does)
float ALGEnemy::ModeWindup(float Duration) const
{
	if (Kind == ELGFoeKind::Mardun && MardunFightOn()) return Duration;
	Duration = LGCore::Difficulty::UnleashedWindup(ULGSaveSubsystem::Difficulty(this), Duration, ThinPace());
	return Kind == ELGFoeKind::Thornwarden ? FMath::Max(Duration, LGCore::ThornFight::MinTell) : Duration;
}

// the blow it means to start from here, and its own wind-up before the mode
void ALGEnemy::MindBlow(bool bRanged, float DistM, FB::EBlow& B, float& Base) const
{
	B = FB::EBlow::Strike;
	Base = 0.85f;
	if (bRanged) { B = IsWickeye() ? FB::EBlow::WickBolt : FB::EBlow::Fire; Base = IsWickeye() ? LGCore::Wickeye::Draw : 0.85f; return; }
	if (!NextKind.IsNone())
	{
		B = BlowNamed(NextKind);
		Base = B == FB::EBlow::Grab ? 1.05f : B == FB::EBlow::Spray ? 0.7f : B == FB::EBlow::Smash ? 0.85f : B == FB::EBlow::Thorns ? 1.1f : B == FB::EBlow::Slam || B == FB::EBlow::Bolt || B == FB::EBlow::Still ? 1.15f : 0.95f;
		return;
	}
	if (IsBoss())
	{
		if (Kind == ELGFoeKind::Veyr && VeyrPhased())
		{
			using VF = LGCore::VeyrFight;
			const VF::EAttack A = VF::Pick(VeyrState.Phase, VeyrState.Swings, DistM > 2.1f * BossReachScale(), VeyrFair(this));
			Base = VF::TellFor(A, LGCore::VeyrTuningFor(FMath::Min(VeyrState.Phase, 2), true).Windup).Windup;
			B = A == VF::EAttack::Sweep ? FB::EBlow::Sweep : A == VF::EAttack::Howl ? FB::EBlow::Heavy : FB::EBlow::Strike;
			return;
		}
		Base = 0.95f;
		B = FB::EBlow::Slam;
		return;
	}
	if (Kind == ELGFoeKind::Thornling && Cooldown <= 0.f && DistM > 3.5f) { B = FB::EBlow::Thorns; Base = 0.95f; return; }
	if (Kind == ELGFoeKind::Shieldbearer && bShield) { B = FB::EBlow::Bash; Base = 0.75f; return; }
	if (Plan == ELGFoePlan::Lunge || DistM > 2.15f) { B = FB::EBlow::Lunge; Base = 0.8f; }
	if (Shell.Intact()) Base *= 1.35f;
	Base *= LGCoastFoe::Slow(this);
}

// ---------------- 1. turns ----------------
bool ALGEnemy::AskTurn(bool bRanged) const
{
	[[maybe_unused]] const FThink Think;
	if (!Rule(FB::Turns) || State != ELGFoeState::Chase) return true;
	if (AskFrame == GFrameCounter) return bAskSays;
	ULGAttackTokenSubsystem* Tokens = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>();
	const ALGCharacter* A = Arin();
	if (!Tokens || !A) return true;
	const double Now = Tokens->GetGameTime();
	if (AskedAt < 0.0 || !StillAsks()) AskedAt = Now;
	AskFrame = GFrameCounter;
	const FVector Off = GetActorLocation() - A->GetActorLocation();
	const float DistM = Off.Size2D() / 100.f, C = MindClock();
	FB::EBlow B;
	float Base;
	bAskSays = false;
	AskWait = 0.f;
	if (Kind == ELGFoeKind::Veyr && VeyrPhased() && !WantsVeyrAttack(DistM)) return false; // (he does not mean to: no place taken)
	if (IsBoss() && DistM > FMath::Max(2.1f * BossReachScale() + 1.5f, MindReachOut(DistM)) && !(Kind == ELGFoeKind::Veyr && VeyrPhased())) return false;
	MindBlow(bRanged, DistM, B, Base);
	if (B == FB::EBlow::Thorns && !IsBoss() && DistM > 10.f) return false;
	if (!bRanged && !IsBoss() && B != FB::EBlow::Thorns && DistM > FB::AttackFrom(BrainKind(), B) + 0.05f) return false; // (its blow cannot reach yet)
	if (!bRanged && LedgeHolds()) return false;
	FB::StrikeBook::Entry X;
	X.Foe = GetFoeId();
	X.YawDeg = Off.Rotation().Yaw;
	X.bShooter = bRanged;
	X.Asked = static_cast<float>(AskedAt);
	X.bSeen = InLens(this);
	const LGCore::Difficulty::EMode M = ULGSaveSubsystem::Difficulty(this);
	const bool bRed = FB::IsRed(B, IsBoss()) || (Kind == ELGFoeKind::Veyr && B == FB::EBlow::Sweep);
	float Lead = B == FB::EBlow::WickBolt ? Base : ModeWindup(Base);
	if (Rule(FB::Tells) && B != FB::EBlow::WickBolt) Lead = FB::Tell(M, bRed ? FB::ETell::Red : FB::ETell::First, Lead, C, Tokens->Help().Tells);
	Lead = Lead / C + HoldS + FB::ContactAfter(B, DistM);
	bAskSays = Tokens->Book.Ask(X, static_cast<float>(Now), Lead, Tokens->ClearGap(), Tokens->GroupCap(), AskWait);
	return bAskSays;
}

// a wind-up starts: its real length, when it lands, what it is (rules 1 and 2)
float ALGEnemy::MindWindup(float Authored, float Old, bool bString)
{
	AuthoredWindup = Authored;
	LastBlow = PresentBlow();
	bRedBlow = IsRedBlow();
	bStringBlow = bString;
	bBlowLanded = bFlashed = bAnswerNoted = false;
	const float Hold = HoldS;
	HoldS = 0.f;
	NextKind = NAME_None;
	LandAt = -1.0;
	ULGAttackTokenSubsystem* Tokens = GetWorld() ? GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>() : nullptr;
	const ALGCharacter* A = Arin();
	if (!Tokens || !A || (!Rule(FB::Turns) && !Rule(FB::Tells))) return Old;
	const double Now = Tokens->GetGameTime();
	const float DistM = FVector::Dist2D(A->GetActorLocation(), GetActorLocation()) / 100.f, C = MindClock();
	const LGCore::Difficulty::EMode M = ULGSaveSubsystem::Difficulty(this);
	BlowContact = LastBlow == FB::EBlow::Fire ? 0.08f : FB::ContactAfter(LastBlow, DistM);
	const float Way = FB::ContactAfter(LastBlow, DistM);
	const bool bDraw = LastBlow == FB::EBlow::WickBolt; // (its draw is its own clock, 1.3 s: LGCore::Wickeye)
	float T = bDraw ? LGCore::Wickeye::Draw * C : Old;
	if (!bDraw)
	{
		if (Rule(FB::Tells)) T = FB::Tell(M, IsRedBlow() ? FB::ETell::Red : bString ? FB::ETell::String : FB::ETell::First, T, C, Tokens->Help().Tells);
		T += Hold * C;
		// it lands when it was booked to, never sooner
		if (Rule(FB::Turns) && !bString)
			for (int32 I = 0; I < Tokens->Book.N; ++I)
				if (const FB::StrikeBook::Entry& E = Tokens->Book.E[I]; E.Foe == GetFoeId() && E.bStarted && E.At > Now) T = FMath::Max(T, (E.At - static_cast<float>(Now) - Way) * C);
	}
	LandAt = Now + T / C + Way;
	if (Rule(FB::Turns))
	{
		// (a blow that did not ask, a boss's out of his rush: written in, so nobody else lands beside it)
		bool bIn = false;
		for (int32 I = 0; I < Tokens->Book.N; ++I) bIn |= Tokens->Book.E[I].Foe == GetFoeId() && Tokens->Book.E[I].bStarted && Tokens->Book.E[I].At > Now;
		if (!bIn)
		{
			FB::StrikeBook::Entry X;
			X.Foe = GetFoeId();
			X.At = static_cast<float>(LandAt);
			X.YawDeg = (GetActorLocation() - A->GetActorLocation()).Rotation().Yaw;
			// (others are in the air already: its tell is longer, and it lands clear of them)
			if (const float At = Tokens->Book.Claim(X, Tokens->ClearGap(), Tokens->GroupCap()); At > X.At + 0.01f && !bDraw)
			{
				T += (At - X.At) * C;
				LandAt = Now + T / C + Way;
			}
		}
		Tokens->Book.Slide(GetFoeId(), static_cast<float>(LandAt));
	}
	// (where the pace gives the turns: its tell is longer where it would land in the tail of the roll from another's blow)
	else if (InPacedFight() && !IsBoss() && !bDraw)
	{
		FB::StrikeBook Air;
		const auto Entry = [A](const ALGEnemy* E, double At)
		{
			FB::StrikeBook::Entry X;
			X.Foe = E->GetFoeId();
			X.At = static_cast<float>(At);
			X.YawDeg = (E->GetActorLocation() - A->GetActorLocation()).Rotation().Yaw;
			X.bSeen = InLens(E);
			X.bStarted = true;
			return X;
		};
		for (const ALGEnemy* E : Tokens->GetAlive())
			if (E != this && E->LandAt > Now && Air.N < FB::StrikeBook::Most - 1 && (E->IsPressing() || ((E->LastBlow == FB::EBlow::Fire || E->LastBlow == FB::EBlow::WickBolt) && E->LandAt - Now < FB::LobFlight)))
				Air.E[Air.N++] = Entry(E, E->LandAt);
		if (const float Later = FB::ClearOfRoll(Entry(this, LandAt), Air) - static_cast<float>(LandAt); Later > 0.01f)
		{
			T += Later * C;
			LandAt += Later;
		}
	}
	UE_LOG(LogLastGod, Log, TEXT("FoeBlow: %s %s tell %.2f s lands %.2f red %d string %d waited %.1f (at %.2f s, %.1f m)"), *GetName(), UTF8_TO_TCHAR(FB::NameOf(LastBlow)), T / C, LandAt, IsRedBlow() ? 1 : 0, bString ? 1 : 0,
		AskedAt >= 0.0 ? static_cast<float>(Now - AskedAt) : 0.f, Now, DistM);
	AskedAt = -1.0;
	if (bDraw) return Old;
	WindupDuration = T;
	return T;
}

// (Mardun's slam out of the ice: he raises it before its wind-up has begun)
float ALGEnemy::RedTellS(float Authored) const
{
	const ULGAttackTokenSubsystem* Tokens = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>();
	return Rule(FB::Tells) ? FB::Tell(ULGSaveSubsystem::Difficulty(this), FB::ETell::Red, Authored, MindClock(), Tokens ? Tokens->Help().Tells : 1.f) : Authored;
}

// ---------------- 3. openings ----------------
float ALGEnemy::MindRest(float Authored, float Old)
{
	const bool bPerfect = bPerfectRest;
	bPerfectRest = false;
	return RestOf(Authored, Old, bPerfect);
}
float ALGEnemy::RestOf(float Authored, float Old, bool bPerfect) const
{
	if (!Rule(FB::Openings)) return Old;
	// (puts a perfect dodge's 0.45 s on before the mode and the pace cut it: here it is added whole)
	if (bPerfect && !IsBoss() && Authored > FB::PerfectRest + 0.1f) Old *= (Authored - FB::PerfectRest) / Authored;
	const ULGAttackTokenSubsystem* Tokens = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>();
	return FB::Rest(ULGSaveSubsystem::Difficulty(this), BrainKind(), LastBlow, bStringBlow, !bBlowLanded, bPerfect, Old, MindClock(), Tokens ? Tokens->Help().Rests : 1.f);
}

// a boss's leap, grab and rush keep no turn of their own: from here on they stand in the book, and wait (their tell grows)
// while two blows of others are in the air
float ALGEnemy::MindClaim(float LeadS)
{
	ULGAttackTokenSubsystem* Tokens = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>();
	const ALGCharacter* A = Arin();
	if (!Rule(FB::Turns) || !Tokens || !A) return 0.f;
	FB::StrikeBook::Entry X;
	X.Foe = GetFoeId();
	X.At = static_cast<float>(Tokens->GetGameTime()) + LeadS;
	X.YawDeg = (GetActorLocation() - A->GetActorLocation()).Rotation().Yaw;
	const float At = Tokens->Book.Claim(X, Tokens->ClearGap(), Tokens->GroupCap()), Wait = FMath::Max(0.f, At - X.At);
	UE_LOG(LogLastGod, Log, TEXT("FoeBlow: %s boss move lands in %.2f s (%.2f s later for the others)"), *GetName(), LeadS + Wait, Wait);
	return Wait;
}

void ALGEnemy::MindCameDown()
{
	if (ULGAttackTokenSubsystem* Tokens = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>()) Tokens->Book.Landed(GetFoeId(), static_cast<float>(Tokens->GetGameTime()));
}

// a string's next blow: it goes on only while it has a place in the book
bool ALGEnemy::MindString(float Dist, float Base, bool bRed)
{
	if (!Rule(FB::Turns)) return true;
	ULGAttackTokenSubsystem* Tokens = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>();
	const ALGCharacter* A = Arin();
	if (!Tokens || !A) return true;
	if (Dist > (IsBoss() ? FMath::Max(3.6f, 2.8f * BossReachScale()) : 3.6f) || LedgeHolds()) return false; // (he is gone: no blow at air)
	const float C = MindClock();
	FB::StrikeBook::Entry X;
	X.Foe = GetFoeId();
	X.YawDeg = (GetActorLocation() - A->GetActorLocation()).Rotation().Yaw;
	X.bStarted = true;
	X.Asked = static_cast<float>(Tokens->GetGameTime());
	X.At = X.Asked + (Rule(FB::Tells) ? FB::Tell(ULGSaveSubsystem::Difficulty(this), bRed ? FB::ETell::Red : FB::ETell::String, ModeWindup(Base), C, Tokens->Help().Tells) : ModeWindup(Base)) / C + FB::ContactAfter(FB::EBlow::Strike, Dist);
	if (Tokens->Book.N >= FB::StrikeBook::Most || !Tokens->Book.Fits(X, Tokens->ClearGap(), Tokens->GroupCap())) return false;
	Tokens->Book.E[Tokens->Book.N++] = X;
	return true;
}

// ---------------- 2. tells ----------------
float ALGEnemy::MindClip(float Tail) const
{
	return Rule(FB::Tells) ? FB::ClipSeconds(AuthoredWindup, Tail, BlowContact, WindupDuration / MindClock()) * MindClock() : WindupDuration + Tail;
}

void ALGEnemy::MindTells(float Dt, float Dist)
{
	[[maybe_unused]] const FThink Think;
	const bool bBuilding = State == ELGFoeState::Windup || (State == ELGFoeState::Strike && !bHit);
	if (!bBuilding || LastBlow == FB::EBlow::WickBolt || InBossMove())
	{
		if (bMindMark) { bMindMark = false; ShowBossRing(FVector::ZeroVector, 0.f, 0.f); }
		if (bMindGlow)
		{
			bMindGlow = false;
			SetTell(Kind == ELGFoeKind::Thornling || Kind == ELGFoeKind::Thornwarden ? 1.5f : 0.f, MindRestColor);
			if (bRedGlowScale && TellGlow) { TellGlow->SetWorldScale3D(TellGlow->GetComponentScale() / FB::RedGlowScale); bRedGlowScale = false; }
		}
		return;
	}
	if (Rule(FB::Distance)) MindMarks(0.35f + 0.65f * FMath::Clamp(WindupElapsed / FMath::Max(0.1f, WindupDuration), 0.f, 1.f));
	if (!Rule(FB::Tells)) return;
	const float C = MindClock();
	MindGlow((State == ELGFoeState::Strike ? WindupDuration + AttackTime : WindupElapsed) / C, WindupDuration / C, BlowContact, IsRedBlow());
}

// a boss's grab and his leap have no wind-up of their own (MindTells never sees them): red, for neither can be blocked, with the
// flash as long before they meet him as before any other blow. How long they have run, how long they warn, and how long after
// that they meet him
void ALGEnemy::MindMoveTell(float ElapsedS, float TellS, float ContactS)
{
	const float C = MindClock();
	MindGlow(ElapsedS / C, TellS / C, ContactS / C, true);
}

void ALGEnemy::MindGlow(float Elapsed, float Tell, float Contact, bool bRed)
{
	if (!bMindGlow) MindRestColor = TellColor;
	SetTell(25.f * FB::Glow(Elapsed, Tell, Contact), bRed ? MindRed : MindAmber); // (25: the most SetTell shows, 0.4 of the orb)
	bMindGlow = true;
	if (bRed != bRedGlowScale && TellGlow) { TellGlow->SetWorldScale3D(TellGlow->GetComponentScale() * (bRed ? FB::RedGlowScale : 1.f / FB::RedGlowScale)); bRedGlowScale = bRed; }
	if (!bFlashed && Elapsed >= FB::FlashAt(Tell, Contact))
	{
		// the flash: press on it. A spark on the hand that strikes
		bFlashed = true;
		const FVector At = GetMesh() && GetMesh()->DoesSocketExist(TEXT("hand_r")) ? GetMesh()->GetSocketLocation(TEXT("hand_r")) : GetActorLocation() + FVector(0, 0, 70.f);
		if (ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>()) FX->Spawn(TEXT("guardSpark"), At, GetActorRotation(), 0.f, bRed ? 1.6f : 1.f);
	}
}

// ---------------- 4. bosses choose by distance ----------------
float ALGEnemy::MindReachOut(float DistM) const
{
	if (!IsBoss() || NextKind.IsNone() || !Rule(FB::Distance) || DistM <= FB::NearM || DistM > FB::FarM) return 0.f;
	return DistM <= FB::BossReach(MindBossOf(Kind), BlowNamed(NextKind)) ? DistM + 0.01f : 0.f;
}

// where the blow will land, on the ground, as large as it is
void ALGEnemy::MindMarks(float Glow)
{
	const FB::EBoss W = MindBossOf(Kind);
	if (!IsBoss() || W == FB::EBoss::None || W == FB::EBoss::Thornwarden || BossRing.Num() == 0) return;
	const FVector Feet = GetActorLocation() - FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	const float Yaw = GetActorRotation().Yaw;
	switch (LastBlow)
	{
	case FB::EBlow::Slam: ShowBossRing(Feet, 4.6f, Glow, MindRed); break;
	case FB::EBlow::Sweep: ShowBossRing(Feet, 5.2f, Glow, MindAmber, Yaw, 70.f); break;
	case FB::EBlow::Heavy: ShowBossRing(Feet, 5.f, Glow, MindRed); break;
	case FB::EBlow::Wave: case FB::EBlow::Gale: ShowBossLine(Feet, Feet + GetActorForwardVector() * FB::BossReach(W, LastBlow) * 100.f, Glow, MindRed); break;
	case FB::EBlow::Still: ShowBossRing(ThornTo, 3.2f, Glow, MindAmber); break;
	case FB::EBlow::Bolt: ShowBossRing(ThornTo, 2.6f, Glow, MindRed); break;
	default: return;
	}
	bMindMark = true;
}

// ---------------- 5. no boss vanishes: a rush round Arin, in sight ----------------
void ALGEnemy::StartRush()
{
	const ALGCharacter* A = Arin();
	if (!A) return;
	const FVector Off = GetActorLocation() - A->GetActorLocation();
	Rush = FB::RushPath::From(Off.Size2D() / 100.f, Off.Rotation().Yaw, A->GetActorRotation().Yaw, FMath::FRand());
	RushT = RushBlocked = RushFx = 0.f;
	bRushing = true;
	bRushStruck = false;
	// (booked now, the blow at its end: the others keep clear of it while he runs)
	MindClaim(Rush.Seconds + 0.1f + FB::TellFloor(ULGSaveSubsystem::Difficulty(this), FB::ETell::Red) + FB::ContactAfter(FB::EBlow::Heavy, 0.f));
	UE_LOG(LogLastGod, Log, TEXT("FoeRush: %s rushes %.1f m to %.1f m, %.0f degrees, in %.2f s"), *GetName(), Rush.R0, Rush.R1, Rush.A1 - Rush.A0, Rush.Seconds);
}

// true while it holds him
bool ALGEnemy::TickRush(float Dt)
{
	ALGCharacter* A = Arin();
	if (!A) return false;
	if (bRushStruck)
	{
		// a heavy blow stops him
		bRushing = bRushStruck = false;
		EndBossMove();
		SetState(ELGFoeState::Stagger, FB::RushStunnedFor);
		return true;
	}
	RushT += Dt / MindClock();
	float R, Deg;
	Rush.At(RushT, R, Deg);
	const FVector Goal = A->GetActorLocation() + FRotator(0.f, Deg, 0.f).Vector() * R * 100.f;
	const FVector Step = (Goal - GetActorLocation()) * FVector(1.f, 1.f, 0.f);
	const float Speed = FMath::Min(Step.Size2D() / FMath::Max(Dt, 0.001f), FB::RushPath::MostMps * 100.f / MindClock());
	UCharacterMovementComponent* Move = GetCharacterMovement();
	const float Went = Move->Velocity.Size2D(); // (what the walls let him keep of the last frame's)
	RushBlocked = RushT > 0.15f && Speed > 200.f && Went < 0.25f * Speed ? RushBlocked + Dt : 0.f;
	Move->MaxWalkSpeed = FMath::Max(100.f, Speed);
	const FVector Dir = Step.GetSafeNormal2D();
	Move->Velocity = FVector(Dir.X * Speed, Dir.Y * Speed, Move->Velocity.Z);
	AddMovementInput(Dir, 1.f);
	SetActorRotation(FRotator(0.f, FMath::FixedTurn(GetActorRotation().Yaw, (A->GetActorLocation() - GetActorLocation()).Rotation().Yaw, 540.f * Dt), 0.f));
	if ((RushFx -= Dt) <= 0.f)
	{
		RushFx = 0.15f;
		if (ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>()) FX->Spawn(TEXT("veyrFlame"), GetActorLocation(), GetActorRotation(), 0.5f, 0.7f);
	}
	const bool bWalled = RushBlocked > FB::RushBlockedAfter;
	if (RushT < Rush.Seconds + 0.15f && !bWalled && (RushT < Rush.Seconds || Step.Size2D() > 60.f)) return true;
	bRushing = false;
	EndBossMove();
	Move->StopMovementImmediately();
	Move->MaxWalkSpeed = 260.f;
	if (bWalled || FVector::Dist2D(GetActorLocation(), A->GetActorLocation()) > 480.f) { State = ELGFoeState::Chase; return false; } // (no blow at air)
	// and the red blow, with its whole tell
	bHeavy = true;
	VeyrAttack = 0; // (Veyr's: a plain heavy, not the sweep or the howl he did last)
	WindupDuration = FB::TellFloor(ULGSaveSubsystem::Difficulty(this), FB::ETell::Red) * MindClock();
	SetState(ELGFoeState::Windup, WindupDuration);
	AttackTime = 0.f;
	bHit = false;
	PlaySwing(TEXT("Foe_Heavy"), MindClip(0.65f + 0.6f));
	return true;
}

// ---------------- 6. they read a habit ----------------
void ALGEnemy::MindHabit(float Dt, float Dist)
{
	ULGAttackTokenSubsystem* Tokens = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>();
	const ALGCharacter* A = Arin();
	if (!Tokens || !A) return;
	CutLeft = FMath::Max(0.f, CutLeft - Dt);
	// what Arin did about the blow that has just come to land (a lob or a bolt is not counted: it lands far from the hand)
	if (State == ELGFoeState::Strike && bHit && !bAnswerNoted)
	{
		bAnswerNoted = true;
		if (Dist < 6.f && LastBlow != FB::EBlow::Fire && LastBlow != FB::EBlow::WickBolt)
			Tokens->Habit.Note(A->IsGuarding() ? FB::EAnswer::Guard : A->IsEvading() ? FB::EAnswer::Roll : FB::EAnswer::None);
		if (MyHabit == FB::EHabit::Guards || MyHabit == FB::EHabit::Rolls || MyHabit == FB::EHabit::Runs)
		{
			if (bBlowLanded) Tokens->Habit.AnswerLanded(); else Tokens->Habit.AnswerBeaten();
			MyHabit = FB::EHabit::None;
		}
	}
	if (MyHabit != FB::EHabit::None)
	{
		if ((HabitLeft -= Dt) <= 0.f || !Rule(FB::Habits)) { MyHabit = FB::EHabit::None; HoldS = 0.f; bGuardUp = false; }
		else if (MyHabit == FB::EHabit::SameString)
		{
			// the guard goes up before the third blow comes
			const int32 N = Tokens->StringSoFar();
			// (poses: never over a warning or a blow of his own; it goes up as soon as he is free for it)
			if (N == 2 && !bGuardUp && Dist < 3.5f && (State == ELGFoeState::Chase || State == ELGFoeState::Idle))
			{
				bGuardUp = true;
				if (!ShowPose(LGCore::FoePose::EMoment::Guard, 1.f) && LGAnim::Play(this, TEXT("Foe_Block"), 0.7f) <= 0.f) LGAnim::Play(this, TEXT("Foe_Ready"), 0.7f);
			}
			else if (N == 0) bGuardUp = false;
		}
		return;
	}
	if (!Rule(FB::Habits) || State != ELGFoeState::Chase || Dist > 12.f) return;
	const FB::EHabit H = Tokens->HabitNow();
	if (H == FB::EHabit::None) return;
	const FB::EFoe K = BrainKind();
	const bool bShoots = K == FB::EFoe::Wickeye || K == FB::EFoe::Warden;
	switch (H)
	{
	case FB::EHabit::Guards:
		if (Dist > 5.f || bShoots || K == FB::EFoe::Rimeshell) return;
		if (IsBoss())
		{
			const FB::MoveList L = FB::BossMovesAt(MindBossOf(Kind), Dist);
			FName Red = NAME_None;
			for (int32 I = 0; I < L.N; ++I) if (FB::IsRed(L.B[I], true)) Red = FName(UTF8_TO_TCHAR(FB::NameOf(L.B[I])));
			if (Red.IsNone() || !Rule(FB::Distance)) return;
			NextKind = Red;
		}
		else NextKind = K == FB::EFoe::Drowned ? FName(TEXT("grab")) : K == FB::EFoe::Shieldbearer && bShield ? FName(NAME_None) : FName(TEXT("smash")); // (his bash is red already)
		break;
	case FB::EHabit::Rolls:
		if (Dist > 5.f || bShoots || Kind == ELGFoeKind::Veyr || Kind == ELGFoeKind::Mardun || Kind == ELGFoeKind::Thornwarden) return;
		HoldS = FB::HeldBlow;
		break;
	case FB::EHabit::Runs:
		if (IsBoss() || K == FB::EFoe::Wickeye || K == FB::EFoe::Shieldbearer) return;
		if (K == FB::EFoe::Warden) Cooldown = 0.f; else CutLeft = 2.5f;
		break;
	case FB::EHabit::SameString:
		if (IsBoss() || Dist > 5.f || bShoots) return;
		break;
	default: return;
	}
	MyHabit = H;
	HabitLeft = 6.f;
	if (H == FB::EHabit::Guards && Plan == ELGFoePlan::Lunge) Plan = ELGFoePlan::Single; // (a smash is not leapt)
	Tokens->Habit.Answered(H);
	if (Tokens->SayOnce(static_cast<int32>(H)))
		if (ULGProgressSubsystem* P = GetWorld()->GetSubsystem<ULGProgressSubsystem>()) P->Toast(UTF8_TO_TCHAR(FB::HabitLine(H)), ULGProgressSubsystem::Amber, 2.4f);
	UE_LOG(LogLastGod, Log, TEXT("FoeHabit: %s answers %s"), *GetName(), H == FB::EHabit::Guards ? TEXT("guards") : H == FB::EHabit::Rolls ? TEXT("rolls") : H == FB::EHabit::Runs ? TEXT("runs") : TEXT("one string"));
}

// ---------------- 7. a shooter's place: behind a living shield's shoulder ----------------
bool ALGEnemy::MindShelter(FVector& Goal) const
{
	const ULGAttackTokenSubsystem* Tokens = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>();
	const ALGCharacter* A = Arin();
	if (!Rule(FB::Gaits) || !Tokens || !A) return false;
	float Best = 1200.f;
	const FB::EFoe K = BrainKind();
	const auto M2 = [](const FVector& V) { return FB::Vec2{ static_cast<float>(V.X / 100.0), static_cast<float>(V.Y / 100.0) }; };
	for (const TWeakObjectPtr<ALGEnemy>& O : Tokens->GetEnemies())
	{
		if (!O.IsValid() || O.Get() == this || O->IsDead() || O->Kind != ELGFoeKind::Shieldbearer || !O->bShield) continue;
		const float D = FVector::Dist2D(O->GetActorLocation(), GetActorLocation());
		FB::Vec2 At;
		if (D < Best && FB::ShelterAt(K, M2(A->GetActorLocation()), M2(O->GetActorLocation()), M2(GetActorLocation()), At)) { Best = D; Goal = FVector(At.X * 100.f, At.Y * 100.f, GetActorLocation().Z); }
	}
	return Best < 1200.f;
}

int32 ALGEnemy::MindInWay() const
{
	[[maybe_unused]] const FThink Think;
	const ULGAttackTokenSubsystem* Tokens = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>();
	const ALGCharacter* A = Arin();
	if (!Rule(FB::OwnBlows) || !Tokens || !A) return 0;
	const auto M2 = [](const FVector& V) { return FB::Vec2{ static_cast<float>(V.X / 100.0), static_cast<float>(V.Y / 100.0) }; };
	for (const TWeakObjectPtr<ALGEnemy>& O : Tokens->GetEnemies())
		if (O.IsValid() && O.Get() != this && !O->IsDead() && !O->IsBoss())
			if (const int32 Side = FB::WillBeInWay(M2(GetActorLocation()), M2(A->GetActorLocation()), M2(O->GetActorLocation()), M2(O->GetVelocity()))) return -Side; // (away from him)
	return 0;
}

FVector ALGEnemy::MindSeek(const FVector& U) const
{
	const FB::Step S = FB::SeekStep(static_cast<float>(GetWorld()->GetTimeSeconds() - SeenAt), FoeId);
	return FVector(-U.Y, U.X, 0.f) * S.Across + U * S.In;
}

// ---------------- 8. shooters aim ----------------
bool ALGEnemy::HasSight() const
{
	[[maybe_unused]] const FThink Think;
	if (!Rule(FB::Aim)) return true;
	const double Now = GetWorld()->GetTimeSeconds();
	const ALGCharacter* A = Arin();
	if (!A || Now - SightAt < FB::SightEvery) return bSight;
	SightAt = Now;
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(LGFoeSight), false, this);
	bSight = !GetWorld()->LineTraceSingleByObjectType(Hit, GetActorLocation() + FVector(0, 0, 60.f), A->GetActorLocation() + FVector(0, 0, 30.f), FCollisionObjectQueryParams(ECC_WorldStatic), Q);
	if (bSight || SeenAt < 0.0) SeenAt = Now;
	return bSight;
}

// ---------------- 9. their own blows hurt them ----------------
bool ALGEnemy::HurtByFriend()
{
	const double Now = GetWorld()->GetTimeSeconds();
	if (IsBoss() || !Rule(FB::OwnBlows) || IsDead() || bAir || State == ELGFoeState::Held || State == ELGFoeState::Down || State == ELGFoeState::Getup || Now - FriendAt < FB::FriendEvery) return false;
	const ALGCharacter* A = Arin();
	if (!A || A->IsCinematic()) return false;
	FriendAt = Now;
	Health->ApplyDamage(FB::FriendHurt(Health->GetHealth()));
	KindAttack = NAME_None;
	bLunge = false;
	ComboLeft = 0;
	SetState(ELGFoeState::Stagger, FB::FriendStagger);
	LGAnim::Play(this, TEXT("Foe_Hit"), FB::FriendStagger);
	if (ULGAttackTokenSubsystem* Tokens = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>(); Tokens && Tokens->SayOnce(8))
		if (ULGProgressSubsystem* P = GetWorld()->GetSubsystem<ULGProgressSubsystem>()) P->Toast(TEXT("Their own blow met them: draw them together"), ULGProgressSubsystem::Amber, 2.4f);
	UE_LOG(LogLastGod, Log, TEXT("FoeFriend: %s struck by a friend's blow, health %.0f"), *GetName(), Health->GetHealth());
	return true;
}

void ALGEnemy::MindFriends(FB::EBlow B)
{
	if (!Rule(FB::OwnBlows)) return;
	ULGAttackTokenSubsystem* Tokens = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>();
	if (!Tokens) return;
	if (FB::HurtsFriends(B) && B != FB::EBlow::Fire && B != FB::EBlow::WickBolt) // (a lob and a bolt: where they come down, ALGFireOrb)
		for (const TWeakObjectPtr<ALGEnemy>& O : Tokens->GetEnemies())
		{
			if (!O.IsValid() || O.Get() == this || O->IsDead()) continue;
			const FVector To = O->GetActorLocation() - GetActorLocation();
			if (FB::FriendInBlow(B, To.Size2D() / 100.f, FMath::Abs(FMath::FindDeltaAngleDegrees(GetActorRotation().Yaw, To.Rotation().Yaw)))) O->HurtByFriend();
		}
}

// ---------------- 10. choke the howl ----------------
bool ALGEnemy::MindChoke(const FLGHit& Hit)
{
	if (Kind != ELGFoeKind::Veyr || !VeyrPhased() || !Rule(FB::Howl) || !IsHowling() || State != ELGFoeState::Windup) return false;
	const bool bBig = Hit.Source == ELGSource::Heavy || Hit.bBreakPoise || Hit.Stagger == ELGStagger::Heavy || Hit.Stagger == ELGStagger::Knockdown || Hit.Stagger == ELGStagger::Launch;
	const FVector To = Hit.From - GetActorLocation();
	// (measured from his chest's front: he stands 4.6 m tall, and the 2.5 m of the rule are from his body)
	const float DistM = FMath::Max(0.f, To.Size2D() / 100.f - (GetCapsuleComponent()->GetScaledCapsuleRadius() / 100.f - 0.45f));
	if (!Choke.Struck(bBig, DistM, FMath::Abs(FMath::FindDeltaAngleDegrees(GetActorRotation().Yaw, To.Rotation().Yaw)))) return true;
	// it breaks: no wave, and his chest hollow opens as after a survived howl
	ExposedLeft = LGCore::VeyrFight::ChestSeconds;
	bHeavy = false;
	bHit = true;
	ShowVeyrMarks(false, 0.f);
	if (ULGAttackTokenSubsystem* Tokens = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>()) { Tokens->OnStrikeFinished(true); Tokens->Book.Drop(GetFoeId()); }
	SetState(ELGFoeState::Recover, LGCore::VeyrFight::ChestSeconds);
	AttackTime = 0.f;
	LGAnim::Play(this, TEXT("Foe_Hit"), 1.f);
	if (Rule(FB::Openings)) { Timer = FMath::Max(Timer, ExposedLeft); OwePose(LGCore::FoePose::EMoment::Chest); } // (then thrown back with it bare, for as long as it is: LGFoeBody.cpp)
	LGAudio::Event(this, TEXT("guard_break"), GetActorLocation(), 1.f, TEXT("howl choked"));
	if (ULGProgressSubsystem* P = GetWorld()->GetSubsystem<ULGProgressSubsystem>()) P->Toast(TEXT("The howl chokes. His chest hollow is open"), ULGProgressSubsystem::Ember, 2.6f);
	UE_LOG(LogLastGod, Log, TEXT("Veyr: the howl choked, his chest open %.1f s"), LGCore::VeyrFight::ChestSeconds);
	return true;
}

// ---------------- every tick, before a boss's moves ----------------
void ALGEnemy::MindTick(float Dt, float Dist)
{
	[[maybe_unused]] const FThink Think;
	if (bDummy || FoeRules() == 0) { if (bMindGlow || bMindMark) MindTells(Dt, Dist); return; }
	if (!IsPressing() || InBossMove()) MindTells(Dt, Dist); // (puts the glow and the marks out)
	MindHabit(Dt, Dist);
	const FB::EBoss W = MindBossOf(Kind);
	if (!IsBoss() || W == FB::EBoss::None || !Rule(FB::Distance)) return;
	Picker.Tick(Dt, Dist);
	if (State != ELGFoeState::Chase && State != ELGFoeState::Idle) return;
	if (!NextKind.IsNone())
	{
		// Arin has gone nearer or further than this blow is for
		const FB::EBlow B = BlowNamed(NextKind);
		const FB::MoveList L = FB::BossMovesAt(W, Dist);
		bool bStill = false;
		for (int32 I = 0; I < L.N; ++I) bStill |= L.B[I] == B;
		if (bStill) return;
		NextKind = NAME_None;
		if (ULGAttackTokenSubsystem* Tokens = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>()) Tokens->Book.DropWaiting(GetFoeId());
	}
	if (W == FB::EBoss::Thornwarden && Dist <= FB::NearM) return; // (its own turn of blows in close)
	FB::EBlow B;
	if ((Dist <= FB::NearM || Picker.MayReachOut(Dist)) && Picker.Choose(W, Dist, FMath::FRand(), FMath::FRand(), B)) NextKind = FName(UTF8_TO_TCHAR(FB::NameOf(B)));
}

// ---------------- how it closes in ----------------
void ALGEnemy::MindChase(float Dt, float Dist, const FVector& U, FVector& Want)
{
	[[maybe_unused]] const FThink Think;
	ULGAttackTokenSubsystem* Tokens = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>();
	const ALGCharacter* A = Arin();
	if (!Tokens || !A || Tokens->IsHeldBack() || FoeRules() == 0 || GuardMount.IsValid() || InPacedFight()) return;
	const LGCore::Difficulty::EMode M = ULGSaveSubsystem::Difficulty(this);
	const FVector Across(-U.Y, U.X, 0.f);
	if (IsBoss()) return; // (a boss walks by his own rules)
	const FB::EFoe K = BrainKind();
	// 6: the runner is met where he will be in a second
	if (CutLeft > 0.f && Dist > 3.f && Rule(FB::Habits))
	{
		const FVector Ahead = A->GetActorLocation() + A->GetVelocity() * FVector(1.f, 1.f, 0.f) * FB::CutOffAhead;
		Want = (Ahead - GetActorLocation()).GetSafeNormal2D() * LGCore::Difficulty::MaxChaseMps;
		return;
	}
	// 7: its own walk (the slide round him that keeps them apart stays)
	if (Rule(FB::Gaits))
	{
		const float On = static_cast<float>(FVector::DotProduct(Want, U));
		if (On > 0.3f) Want += U * (LGCore::Difficulty::ChaseMps(FB::GaitMps(K, Dist), M, true) - On);
		FVector Goal;
		if (K == FB::EFoe::Warden && bLanternLit && Dist > 4.5f && MindShelter(Goal))
		{
			const FVector To = (Goal - GetActorLocation()) * FVector(1.f, 1.f, 0.f);
			Want = To.Size() > 60.f ? To.GetSafeNormal2D() * 3.1f : Across * Strafe;
		}
		// the Thornling keeps its distance while its thorns are ready, and comes in once they are spent
		if (K == FB::EFoe::Thornling && Cooldown <= 0.f && Dist > 4.f && Dist < 8.f && Tokens->HoldsToken(this)) Want = Across * ((FoeId % 2) ? FB::ProwlMps : -FB::ProwlMps);
	}
	// 8: a shooter that cannot see him walks round to where it can
	if (K == FB::EFoe::Warden && bLanternLit && Dist > 4.5f && !HasSight()) Want = MindSeek(U) * FB::SeekMps;
	if (!Rule(FB::Turns)) return;
	// what a Drowned means to do is known before it asks, so its turn is booked for the right moment
	if (Kind == ELGFoeKind::Drowned && NextKind.IsNone()) NextKind = FMath::FRand() < 0.65f ? TEXT("grab") : TEXT("spray");
	FB::EBlow B;
	float Base;
	MindBlow(false, Dist, B, Base);
	const float From = B == FB::EBlow::Strike ? 4.1f : FB::AttackFrom(K, B);
	// (its blow is shorter than the place its plan stops at: on in, or it would stand there)
	if (B != FB::EBlow::Thorns && Dist > From && FVector::DotProduct(Want, U) < 0.3f) Want += U * LGCore::Difficulty::ChaseMps(FB::GaitMps(K, Dist), M, true);
	if (Dist > 4.1f || (IsWickeye() && !bEyeBroken && Dist > LGCore::Wickeye::BackOffInside)) return;
	if (Tokens->CanStartAttack(this))
	{
		// its turn: from beyond its reach it leaps the gap
		if (Dist > 2.15f) Plan = ELGFoePlan::Lunge;
		return;
	}
	if (AskWait <= 0.15f) return;
	// not yet: to a place on Arin's flank, and never still. Its place among those waiting: the longest wait first
	int32 Index = 0;
	for (const TWeakObjectPtr<ALGEnemy>& O : Tokens->GetEnemies())
		if (O.IsValid() && O.Get() != this && !O->IsDead() && O->GetFoeState() == ELGFoeState::Chase && O->StillAsks() && O->AskedAt >= 0.0 && (O->AskedAt < AskedAt || (O->AskedAt == AskedAt && O->GetFoeId() < GetFoeId()))) ++Index;
	const float Mine = (-U).Rotation().Yaw, Facing = A->GetActorRotation().Yaw, Rel = FMath::FindDeltaAngleDegrees(Facing, Mine);
	FB::Spot S = FB::FlankSpot(Index, Rel >= 0.f ? 1 : -1, static_cast<float>(Tokens->GetGameTime() - AskedAt));
	S.RadiusM = FMath::Min(S.RadiusM, FMath::Max(1.8f, From - 0.15f)); // (never further out than its blow reaches from)
	const FVector Goal = A->GetActorLocation() + FRotator(0.f, Facing + S.YawDeg, 0.f).Vector() * S.RadiusM * 100.f;
	const float Gap = FVector::Dist2D(Goal, GetActorLocation()) / 100.f;
	// (round him, never through him: at most 35 degrees of the ring ahead)
	const FVector Near = A->GetActorLocation() + FRotator(0.f, Mine + FMath::Clamp(FMath::FindDeltaAngleDegrees(Mine, Facing + S.YawDeg), -35.f, 35.f), 0.f).Vector() * S.RadiusM * 100.f;
	Want = (Near - GetActorLocation()).GetSafeNormal2D() * LGCore::Difficulty::ChaseMps(FB::FlankSpeed(Gap), M, true);
	// (they share one arc: each steps away from whoever is within a step of him)
	if (!SpreadOn()) return;
	const auto M2 = [](const FVector& V) { return FB::Vec2{ static_cast<float>(V.X / 100.0), static_cast<float>(V.Y / 100.0) }; };
	for (const TWeakObjectPtr<ALGEnemy>& O : Tokens->GetEnemies())
		if (O.IsValid() && O.Get() != this && !O->IsDead())
		{
			const FB::Vec2 Off = FB::KeepApart(M2(GetActorLocation()), M2(O->GetActorLocation()));
			Want += FVector(Off.X, Off.Y, 0.f);
		}
	Want = Want.GetClampedToMaxSize(LGCore::Difficulty::MaxChaseMps);
}
