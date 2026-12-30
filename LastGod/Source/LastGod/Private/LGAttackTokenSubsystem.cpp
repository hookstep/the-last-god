// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGAttackTokenSubsystem.h"
#include "LGEnemy.h"
#include "LGCore/LGTokenCore.h"
#include "LGCore/LGDamageCurve.h"
#include "LGCore/LGDifficulty.h"
#include "LGSave.h"
#include "LGGameMode.h"
#include "LGHealthComponent.h"
#include "LastGod.h"

#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"

namespace
{
	// one foe as the token rules see it (which slot it counts against)
	LGCore::TokenCandidate FoeCandidate(const ALGEnemy* E, const APawn* Arin)
	{
		LGCore::TokenCandidate C;
		C.Id = E->GetFoeId();
		C.bBoss = E->IsBoss();
		C.State = static_cast<LGCore::EFoeState>(static_cast<uint8>(E->GetFoeState()));
		C.Idle = LGCore::FoeLedge::GivesWay(E->IsWalledOff(), E->GetIdleTime()) ? 0.0 : E->GetIdleTime();
		C.Distance = Arin ? FVector::Dist2D(Arin->GetActorLocation(), E->GetActorLocation()) / 100.0 : 0.0;
		if (ALGEnemy::R37Combat())
		{
			bool bReady = true;
			C.bRanged = E->IsPressing() ? E->IsRangedPressing() : E->WantsRangedSlot(static_cast<float>(C.Distance), bReady);
			C.bReady = bReady;
		}
		C.Pressing = E->GetWindupElapsed();
		return C;
	}

	// the slots and the cap of the difficulty in use (Story and Warrior: 1.0.29's one melee slot and cap of 2)
	LGCore::TokenRules RulesFor(const UObject* WorldContext)
	{
		const LGCore::Difficulty::EMode M = ULGSaveSubsystem::Difficulty(WorldContext);
		LGCore::TokenRules R;
		const bool bAggro = ALGEnemy::Aggro();
		R.MeleeSlots = bAggro ? LGCore::Difficulty::AggroMeleeSlots(M) : LGCore::Difficulty::MeleeSlots(M);
		R.Cap = bAggro ? LGCore::Difficulty::AggroThreatCap(M) : LGCore::Difficulty::ThreatCap(M);
		R.Stagger = LGCore::Difficulty::SecondBlowAfter;
		return R;
	}
}

void ULGAttackTokenSubsystem::Register(ALGEnemy* Enemy)
{
	Enemies.AddUnique(Enemy);
	LogDamageCurve();
}

// once per chapter (its first foe), the curve its blows follow (LGCore::DamageCurve)
void ULGAttackTokenSubsystem::LogDamageCurve()
{
	if (!ALGEnemy::R37Combat()) return;
	const ALGGameMode* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<ALGGameMode>() : nullptr;
	const int32 Chapter = Mode ? Mode->GetChapter() : 1;
	if (Chapter == CurveLoggedChapter) return;
	CurveLoggedChapter = Chapter;
	using LGCore::DamageCurve;
	const APawn* Arin = UGameplayStatics::GetPlayerPawn(this, 0);
	const ULGHealthComponent* H = Arin ? Arin->FindComponentByClass<ULGHealthComponent>() : nullptr;
	const float Max = H ? H->GetMaxHealth() : DamageCurve::ExpectedMaxHealth(Chapter);
	UE_LOG(LogLastGod, Log, TEXT("DamageCurve: chapter %d raider blow %.0f cap %.0f%% of %.0f (expected max health %.0f, boss caps %.0f%% / %.0f%%, regular foe health x%.2f)"),
		Chapter, DamageCurve::Blow(DamageCurve::BaseRaiderBlow, Chapter, DamageCurve::EBlow::Regular, Max), DamageCurve::CapShare(DamageCurve::EBlow::Regular) * 100.f, Max,
		DamageCurve::ExpectedMaxHealth(Chapter), DamageCurve::CapShare(DamageCurve::EBlow::Boss) * 100.f, DamageCurve::CapShare(DamageCurve::EBlow::BossUnblockable) * 100.f,
		DamageCurve::RegularHealthScale(Chapter));
}

void ULGAttackTokenSubsystem::Unregister(ALGEnemy* Enemy)
{
	Enemies.Remove(Enemy);
	if (Holder.Get() == Enemy) Holder.Reset();
	if (Holder2.Get() == Enemy) Holder2.Reset();
	if (RangedHolder.Get() == Enemy) RangedHolder.Reset();
}

TArray<ALGEnemy*> ULGAttackTokenSubsystem::GetAlive() const
{
	TArray<ALGEnemy*> Out;
	for (const TWeakObjectPtr<ALGEnemy>& E : Enemies)
		if (E.IsValid() && !E->IsDead()) Out.Add(E.Get());
	return Out;
}

int32 ULGAttackTokenSubsystem::CountAlive() const
{
	return GetAlive().Num();
}

double ULGAttackTokenSubsystem::GetGameTime() const
{
	return FightClock;
}

bool ULGAttackTokenSubsystem::CanStartAttack(const ALGEnemy* Enemy, bool bRanged) const
{
	// (148): nothing starts while the practice holds the raiders back (the boss is never in the practice)
	if (IsHeldBack() && Enemy && !Enemy->IsBoss()) return false;
	if (!ALGEnemy::R37Combat())
	{
		// as it shipped
		if (!Enemy || GetGameTime() < NextAttackAt) return false;
		if (!Enemy->IsBoss() && Holder.Get() != Enemy) return false;
		for (const TWeakObjectPtr<ALGEnemy>& E : Enemies)
			if (E.IsValid() && E.Get() != Enemy && !E->IsDead() && E->IsPressing()) return false;
		return true;
	}
	if (!Enemy) return false;
	// a fight with a pace of its own (its boss, if it has one, is no part of it). a thrower's shot takes its turn
	// from the ranged slot too; before, a Warden threw only while he held a melee turn, that is hardly ever
	if (Paced() && !Enemy->IsBoss()) return GetGameTime() >= BreatheUntil && (HoldsToken(Enemy) || (bRanged && RangedHolder.Get() == Enemy)) && Pace.MayStart(GetGameTime(), Pressing(Enemy));
	// (lg.FoeAggro 2): no slots, no cap, no shared gap; each foe attacks on its own clock (its recovery). Only the
	// first practice prompt and a parry's or perfect dodge's breathing room hold a blow
	// (LGCore/LGFoeBrain.h rule 1: and its turn: the moment its blow would land is free in the book; lg.FoeTurns 0: always)
	if (Unleashed() && GetGameTime() < BreatheUntil) Enemy->HoldAsk(); // (a breather keeps every place in the line)
	if (Unleashed()) return GetGameTime() >= BreatheUntil && Enemy->AskTurn(bRanged);
	const bool bBoss = Enemy->IsBoss(), bRangedSlot = bRanged && !bBoss;
	if (GetGameTime() < (bRangedSlot ? NextRangedAt : NextAttackAt)) return false;
	if (!bBoss && !(bRangedSlot ? RangedHolder.Get() == Enemy : HoldsToken(Enemy))) return false;
	const APawn* Arin = UGameplayStatics::GetPlayerPawn(this, 0);
	std::vector<LGCore::TokenCandidate> Others;
	for (const TWeakObjectPtr<ALGEnemy>& E : Enemies)
		if (E.IsValid() && E.Get() != Enemy && !E->IsDead()) Others.push_back(FoeCandidate(E.Get(), Arin));
	return LGCore::MayStartAttack(bBoss, bRangedSlot, Others, RulesFor(this));
}

bool ULGAttackTokenSubsystem::MayStartRanged(const ALGEnemy* Enemy) const
{
	if (!ALGEnemy::R37Combat()) return HoldsToken(Enemy) && CanStartAttack(Enemy);
	return HoldsRangedSlot(Enemy) && CanStartAttack(Enemy, true);
}

void ULGAttackTokenSubsystem::OnStrikeFinished(bool bBoss, bool bRanged)
{
	const bool bR37 = ALGEnemy::R37Combat();
	// (Godslayer's foes come again sooner; Story and Warrior: x1)
	const LGCore::Difficulty::EMode GapMode = ULGSaveSubsystem::Difficulty(this);
	const double At = GetGameTime() + LGCore::StrikeGap(bBoss, bR37, FMath::FRand(), ALGEnemy::Aggro() ? LGCore::Difficulty::AggroGapScale(GapMode) : LGCore::Difficulty::GapScale(GapMode));
	// (a ranged strike spaces only the ranged slot, so the melee holder never waits on a bolt)
	if (bR37 && bRanged && !bBoss) NextRangedAt = At;
	else NextAttackAt = At;
}

void ULGAttackTokenSubsystem::DelayAttacks(float Seconds)
{
	NextAttackAt = FMath::Max(NextAttackAt, GetGameTime() + Seconds);
	NextRangedAt = FMath::Max(NextRangedAt, GetGameTime() + Seconds);
	// (every blow booked and not yet begun waits as long)
	if (GetGameTime() + Seconds > BreatheUntil) Book.Breathe(static_cast<float>(GetGameTime() + Seconds - FMath::Max(BreatheUntil, GetGameTime())));
	BreatheUntil = FMath::Max(BreatheUntil, GetGameTime() + Seconds);
}

bool ULGAttackTokenSubsystem::Unleashed() { return ALGEnemy::Unleashed(); }

int32 ULGAttackTokenSubsystem::Pressing(const ALGEnemy* But) const
{
	int32 N = 0;
	for (const TWeakObjectPtr<ALGEnemy>& E : Enemies)
		if (E.IsValid() && E.Get() != But && !E->IsDead() && E->IsPressing()) ++N;
	return N;
}

void ULGAttackTokenSubsystem::SetPace(int32 Strikers, float GapS)
{
	Pace = LGCore::GroupPace();
	Pace.Strikers = Strikers;
	Pace.GapS = GapS;
#if !UE_BUILD_SHIPPING
	PaceStarts = PaceMost = 0;
	PaceShortest = 1e9;
	PaceFirst = -1.0;
#endif
}

void ULGAttackTokenSubsystem::ClearPace()
{
	if (!Paced()) return;
#if !UE_BUILD_SHIPPING
	UE_LOG(LogLastGod, Log, TEXT("FoePace: %d blows begun in %.1f s, the first %.2f s after the hold, two never closer than %.2f s, %d at once at most"),
		PaceStarts, FMath::Max(0.0, GetGameTime() - Pace.From), PaceFirst, PaceStarts > 1 ? PaceShortest : -1.0, PaceMost);
#endif
	Pace = LGCore::GroupPace();
}

void ULGAttackTokenSubsystem::NoteStart(const ALGEnemy* Enemy)
{
	if (!Paced()) return;
	const double Now = GetGameTime();
#if !UE_BUILD_SHIPPING
	if (PaceStarts > 0) PaceShortest = FMath::Min(PaceShortest, Now - Pace.LastStart);
	else PaceFirst = Now - Pace.From;
	++PaceStarts;
	PaceMost = FMath::Max(PaceMost, Pressing(Enemy) + 1);
#endif
	Pace.Started(Now);
}

void ULGAttackTokenSubsystem::HoldBack(float Seconds)
{
	DelayAttacks(Seconds);
	HeldBackUntil = FMath::Max(HeldBackUntil, GetGameTime() + Seconds);
}

float ULGAttackTokenSubsystem::ClearGap() const { return LGCore::FoeBrain::ClearGap(ULGSaveSubsystem::Difficulty(this), MindAlive, MindShooters); }
int32 ULGAttackTokenSubsystem::GroupCap() const { return LGCore::FoeBrain::GroupCap(ULGSaveSubsystem::Difficulty(this), MindChapter, MindHelp.FewerInGroup, MindAlive); }

// the book is kept true: a foe struck out of its blow, or gone from reach, gives its moment back
void ULGAttackTokenSubsystem::TickMind(float Dt)
{
	using namespace LGCore::FoeBrain;
	[[maybe_unused]] const ALGEnemy::FThink Think;
	const float Now = static_cast<float>(GetGameTime());
	const ALGGameMode* Mode = GetWorld()->GetAuthGameMode<ALGGameMode>();
	MindChapter = Mode ? Mode->GetChapter() : 1;
	MindAlive = MindShooters = 0;
	const APawn* Arin = UGameplayStatics::GetPlayerPawn(this, 0);
	float Nearest = 99.f;
	for (const TWeakObjectPtr<ALGEnemy>& E : Enemies)
	{
		if (!E.IsValid() || E->IsDead()) continue;
		++MindAlive;
		const EFoe K = E->BrainKind();
		if (K == EFoe::Warden || K == EFoe::Wickeye) ++MindShooters;
		if (Arin) Nearest = FMath::Min(Nearest, static_cast<float>(FVector::Dist2D(Arin->GetActorLocation(), E->GetActorLocation())) / 100.f);
	}
	Book.Prune(Now);
	for (int32 I = 0; I < Book.N;)
	{
		const StrikeBook::Entry& X = Book.E[I];
		const ALGEnemy* Who = nullptr;
		for (const TWeakObjectPtr<ALGEnemy>& E : Enemies) if (E.IsValid() && E->GetFoeId() == X.Foe) { Who = E.Get(); break; }
		const bool bLives = Who && !Who->IsDead();
		// (a lob or a bolt already in the air still comes)
		const bool bKeep = X.bStarted ? X.At <= Now || X.bShooter || (bLives && (Who->IsPressing() || Who->InBossMove())) : bLives && Who->GetFoeState() == ELGFoeState::Chase && Who->StillAsks();
		if (bKeep) ++I; else Book.E[I] = Book.E[--Book.N];
	}
	if (MindAlive == 0) Habit.FightS = 0.f; // (the record of his answers goes on into the next fight; the first 10 s are quiet)
	else Habit.Tick(Dt, Nearest);
}

LGCore::FoeBrain::EHabit ULGAttackTokenSubsystem::HabitNow() const
{
	return Habit.Ready(ULGSaveSubsystem::Difficulty(this), MindChapter > 1 && !IsHeldBack() && !MindHelp.bNoHabits);
}

void ULGAttackTokenSubsystem::NoteMove(const FName& Id, bool bHeavy)
{
	const double Now = GetGameTime();
	if (Id == LastMove && Now - LastMoveAt < 0.35) return; // (one swing through several foes)
	if (Now - LastMoveAt > 1.2) { StringN = 0; StringV = 0; }
	LastMove = Id;
	LastMoveAt = Now;
	if (++StringN > 3) return;
	StringV = StringV * 10 + (bHeavy ? 2 : 1);
	if (StringN == 3) Habit.NoteString(StringV);
}

void ULGAttackTokenSubsystem::Tick(float DeltaTime)
{
	Enemies.RemoveAll([](const TWeakObjectPtr<ALGEnemy>& E) { return !E.IsValid(); });
	if (ALGEnemy::FoeRules() != 0) TickMind(DeltaTime);
	const APawn* Arin = UGameplayStatics::GetPlayerPawn(this, 0);
	std::vector<LGCore::TokenCandidate> Candidates;
	for (const TWeakObjectPtr<ALGEnemy>& E : Enemies)
		if (E.IsValid() && !E->IsDead()) Candidates.push_back(FoeCandidate(E.Get(), Arin));
	// (a melee holder and a ranged one; lg.R37Combat 0 picks the one 1.0.28 token)
	// (Godslayer's second melee holder)
	// (SetPace: the fight's own number of holders)
	LGCore::TokenHolders Picked = LGCore::PickTokenHolders(Candidates, ALGEnemy::R37Combat(), RulesFor(this));
	if (Paced())
	{
		LGCore::TokenRules Rules = RulesFor(this);
		Rules.MeleeSlots = Rules.Cap = Pace.Strikers;
		Picked = LGCore::PickTokenHolders(Candidates, ALGEnemy::R37Combat(), Rules);
	}
	Holder.Reset();
	Holder2.Reset();
	RangedHolder.Reset();
	for (const TWeakObjectPtr<ALGEnemy>& E : Enemies)
	{
		if (!E.IsValid()) continue;
		if (Picked.Melee != 0 && E->GetFoeId() == Picked.Melee) Holder = E;
		if (Picked.Melee2 != 0 && E->GetFoeId() == Picked.Melee2) Holder2 = E;
		if (Picked.Ranged != 0 && E->GetFoeId() == Picked.Ranged) RangedHolder = E;
	}
	// (last: the foes, who ticked before this, and the book above read one and the same time within a picture)
	FightClock += FMath::Min(DeltaTime, 0.05f);
}

TStatId ULGAttackTokenSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(ULGAttackTokenSubsystem, STATGROUP_Tickables);
}
