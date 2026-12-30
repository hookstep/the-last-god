// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// The attack token and the foe registry. Each frame, if nobody is winding up or striking, the
// token goes to the chasing foe that has waited longest nearby (LGCore::PickTokenHolder); only the holder presses in
// and attacks, the rest circle a ring 2.5-3.5 m out. A global cooldown (NextAttackAt) spaces the blows.
// 1.0.29 (lg.R37Combat): a second, ranged slot of 1 (the Wickeye's bolt, the Warden's
// lantern-fire) that never waits for the melee holder, its own gap after a strike, and a cap of 2 active threats over
// both slots, the boss included (LGCore::PickTokenHolders / MayStartAttack). lg.R37Combat 0 plays as 1.0.28.
// 1.0.39 (LGCore/LGDifficulty.h): on Godslayer two melee foes may press at once (the second 0.4 s behind the first), the
// cap is 3 and the gap after a strike is shorter; Story and Warrior keep 1.0.29's slots, cap and gap.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "LGCore/LGTokenCore.h"
#include "LGCore/LGFoeBrain.h"
#include "LGAttackTokenSubsystem.generated.h"

class ALGEnemy;

UCLASS()
class LASTGOD_API ULGAttackTokenSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	void Register(ALGEnemy* Enemy);
	void Unregister(ALGEnemy* Enemy);

	// The live foes (Arin's sweeps, lock-on and the HUD read this).
	const TArray<TWeakObjectPtr<ALGEnemy>>& GetEnemies() const { return Enemies; }
	TArray<ALGEnemy*> GetAlive() const;
	int32 CountAlive() const;

	// the melee token (only token): its holder presses in and strikes
	// (Godslayer: a second foe may hold one beside it, LGCore::TokenRules)
	// (lg.FoeAggro 2: no slots, every foe holds one, LGCore::Difficulty::Unleashed)
	// (SetPace: a fight with a pace of its own has its two holders back, unleashed or not)
	bool HoldsToken(const ALGEnemy* Enemy) const
	{
		if (Paced()) return Enemy && (Holder.Get() == Enemy || Holder2.Get() == Enemy);
		return Enemy && (Unleashed() || Holder.Get() == Enemy || Holder2.Get() == Enemy);
	}
	// the ranged slot (never held with lg.R37Combat 0)
	bool HoldsRangedSlot(const ALGEnemy* Enemy) const { return Enemy && (Unleashed() || RangedHolder.Get() == Enemy); }
	static bool Unleashed();
	// Arin opened himself (a heartwood orb taken): foes near him punish it (LGCore::Difficulty::PunishReach)
	void NoteOpening(float Seconds) { OpeningUntil = FMath::Max(OpeningUntil, GetGameTime() + Seconds); }
	bool IsOpening() const { return GetGameTime() < OpeningUntil; }
	// May this foe start its wind-up now? (holder or boss, cooldown passed, nobody else pressing). bRanged asks
	// for the ranged slot; another foe pressing blocks only its own slot, and the threats stay under the cap.
	bool CanStartAttack(const ALGEnemy* Enemy, bool bRanged = false) const;
	// may this foe loose its ranged attack now? (the melee token, as any attack)
	bool MayStartRanged(const ALGEnemy* Enemy) const;
	// After a strike's recovery begins: the next blow waits 0.6 s (Veyr 0.35 s) plus up to 0.5 s.
	// (0.45-0.8 s for regular foes, and a ranged strike spaces only the ranged slot)
	void OnStrikeFinished(bool bBoss, bool bRanged = false);
	// A parry or a perfect dodge buys Arin breathing room.
	void DelayAttacks(float Seconds);
	// (148): the opening practice holds the raiders back for this long: no attack starts, they keep about 3.5 m
	// off and stand in their calm idle, not the weapon-ready stance (LGEnemy)
	void HoldBack(float Seconds);
	bool IsHeldBack() const { return GetGameTime() < HeldBackUntil; }
	// (the Drumback's gate): from here on at most Strikers foes wind up or strike at one time, two blows never begin
	// closer together than GapS, and none begins before HoldPace's end; the rest circle in sight (LGCore::GroupPace, WaitDrift).
	// It is the fight's to clear; it goes with the world
	void SetPace(int32 Strikers, float GapS);
	void HoldPace(float Seconds) { Pace.From = FMath::Max(Pace.From, GetGameTime() + Seconds); }
	void ClearPace();
	bool Paced() const { return Pace.On(); }
	// a foe's wind-up has begun (ALGEnemy::SetState), and whether the next blow of its string may
	void NoteStart(const ALGEnemy* Enemy);
	bool MayGoOn(const ALGEnemy* Enemy) const { return !Paced() || Pace.MayStart(GetGameTime(), Pressing(Enemy)); }
	double GetGameTime() const; // the fight's seconds (FightClock below), not the world's

	// (LGCore/LGFoeBrain.h; the switches are ALGEnemy::FoeRules): when every blow lands, and what Arin always does.
	// Plain records: a foe writes its own line (LGFoeMind.cpp)
	LGCore::FoeBrain::StrikeBook Book;
	LGCore::FoeBrain::HabitBook Habit;
	float ClearGap() const;                             // between two groups of blows
	int32 GroupCap() const;                             // blows in one group
	int32 AliveNow() const { return MindAlive; }
	const LGCore::FoeBrain::HelpStep& Help() const { return MindHelp; }
	void SetHelp(const LGCore::FoeBrain::HelpStep& In) { MindHelp = In; bOrbGiven = false; }
	bool TakeExtraOrb() { const bool b = MindHelp.ExtraOrbs > 0 && !bOrbGiven; bOrbGiven = bOrbGiven || b; return b; }
	LGCore::FoeBrain::EHabit HabitNow() const;          // the habit one foe may answer now
	bool SayOnce(int32 Bit) { const bool b = !(Said & (1 << Bit)); Said |= 1 << Bit; return b; }
	// Arin's strings, from the blows that met a foe: their first three moves
	void NoteMove(const FName& Id, bool bHeavy);
	int32 StringSoFar() const { return GetGameTime() - LastMoveAt > 1.2 ? 0 : StringN; }

	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableInEditor() const override { return false; }

private:
	TArray<TWeakObjectPtr<ALGEnemy>> Enemies;
	TWeakObjectPtr<ALGEnemy> Holder;
	// the fight's own seconds, at most 0.05 of them a picture, as ALGEnemy::Tick counts a wind-up and ALGCharacter::Tick Arin's
	// roll. The world's clock runs on below 20 pictures a second: by it, blows booked a second apart came down 0.4 to 0.8 s apart for
	// him, too close for one roll and for two. Every moment kept here, and every one in the book, is in these seconds
	double FightClock = 0.0;
	double NextAttackAt = 0.0;
	double HeldBackUntil = 0.0;
	// a parry or a perfect dodge still buys its breathing room with the slots gone (a reward for skill), and Arin's
	// opening to be punished
	double BreatheUntil = 0.0, OpeningUntil = 0.0;
	// the ranged slot's holder and its own gap after a strike
	TWeakObjectPtr<ALGEnemy> RangedHolder;
	double NextRangedAt = 0.0;
	// (LGCore/LGDifficulty.h): Godslayer's second melee holder (never held on Story or Warrior)
	TWeakObjectPtr<ALGEnemy> Holder2;
	LGCore::GroupPace Pace;
	int32 Pressing(const ALGEnemy* But) const;
#if !UE_BUILD_SHIPPING
	// what the pace let through, for the log: blows begun, the most at once, the shortest time between two, when the first came
	int32 PaceStarts = 0, PaceMost = 0;
	double PaceShortest = 1e9, PaceFirst = -1.0;
#endif
	// the chapter whose damage curve line was last logged
	int32 CurveLoggedChapter = 0;
	// counted once a frame
	int32 MindAlive = 0, MindShooters = 0, MindChapter = 1;
	LGCore::FoeBrain::HelpStep MindHelp;
	void TickMind(float Dt);
	bool bOrbGiven = false;
	int32 Said = 0, StringN = 0, StringV = 0;
	FName LastMove = NAME_None;
	double LastMoveAt = -99.0;
	void LogDamageCurve();
};
