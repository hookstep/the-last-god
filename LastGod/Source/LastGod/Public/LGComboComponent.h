// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// Arin's combat brain: the v0.10 combo state machine (LGCore::ComboMachine) driven by the moveset DataTable, plus
// everything a move does in the world - aim, spin, lunge, the chain sweeps that hit foes (one sphere-swept segment per
// brand per sub-step), hooks (haul or zip), shockwaves, launcher follow-leaps, juggles, Ash Fury
// (rage), the combo counter, hit-stop and camera nudges, and the montage each move plays on the body.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "LGCore/LGComboCore.h"
#include "LGTypes.h"
#include "LGComboComponent.generated.h"

class ALGCharacter;
class ALGEnemy;
class UNiagaraSystem;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;

class ULGComboComponent;

// Forwards the engine-free machine's callbacks to the component (kept out of the UCLASS's base list for UHT).
struct FLGComboHostAdapter : public LGCore::ComboHost
{
	ULGComboComponent* Owner = nullptr;
	virtual void OnMoveStarted(const LGCore::MoveSpec& Move, double Keep) override;
	virtual void OnMoveEnded(const LGCore::MoveSpec& Move, bool bInterrupted) override;
	virtual void OnSweep(const LGCore::MoveSpec& Move, int HeadIndex, int Pass, const LGCore::Vec3& Head, double Tb) override;
	virtual void OnCrack(const LGCore::MoveSpec& Move, int HeadIndex, const LGCore::Vec3& Head) override;
	virtual void OnArea(const LGCore::MoveSpec& Move, const LGCore::AreaSpec& Area) override;
	virtual void OnFollowLeap(const LGCore::MoveSpec& Move) override;
	virtual void OnTired(const LGCore::MoveSpec& Move) override;
};

// QA: what one move did while the bot watched (hits that landed, damage dealt, the move time of its first contact).
struct FLGMoveStat
{
	int32 Hits = 0;
	float Damage = 0.f;
	float FirstContact = -1.f;
	TSet<FString> Reactions;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FLGOnMove, FName, MoveId);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FLGOnCombo, int32, Count);

UCLASS(ClassGroup = (LastGod), meta = (BlueprintSpawnableComponent))
class LASTGOD_API ULGComboComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	ULGComboComponent();

	// ---- input ----
	// a press reads Arin's state as it is now (not as the last tick left it): a launcher's leap sets him airborne
	// between ticks, and a press that saw him "grounded" started a ground light (the packaged air-string bug, part 3)
	void PressLight() { Press(LGCore::EButton::Light); }
	void ReleaseLight() { Machine.Release(LGCore::EButton::Light); }
	void PressHeavy() { Press(LGCore::EButton::Heavy); }
	void ReleaseHeavy() { Machine.Release(LGCore::EButton::Heavy); }
	// Dodge / jump / block from the current move's cancel time on; true if nothing (or a cancellable move) is playing.
	bool TryCancel(LGCore::ECancel Kind);
	// the same, with every waiting press given up to the hammer (LGCore::ComboMachine::HandOver)
	bool HandOver(LGCore::ECancel Kind, bool& bWaited) { return Machine.HandOver(Kind, bWaited); }
	void Interrupt() { Machine.Interrupt(); }
	// E with the Tethers: Tether Pull on the ground, Skyhook in the air.
	bool TetherPull();
	// the grabs and the finisher on E (Pyre Bind on a broken giant within 4 m,
	// Hearthbreak on an open small foe within 2.8 m in front, Chainfall on one within 12 m), the ember powers on the
	// held guard (Q + L / H / F, each on its own cooldown, after the awakening)
	bool TryGrab();
	ALGEnemy* GrabCandidate(FString* Verb = nullptr) const;
	bool TryPower(const TCHAR* Id);
	float GetPowerCooldown(int32 I) const { return I >= 0 && I < 3 ? PowerCool[I] : 0.f; }
	static float PowerCooldownMax(int32 I) { return I == 0 ? 12.f : I == 1 ? 14.f : 10.f; }
	void ResetPowers() { PowerCool[0] = PowerCool[1] = PowerCool[2] = 0.f; }
	// R / Shift+Q at a full meter: the 0.5 s roar and fire burst, then 10 s of Ash Fury.
	bool ActivateFury();
	void NotifyLanded();
	void ResetAirLights() { Machine.ResetAirLights(); }
	// the moves not yet bought at a burned stone (ULGProgressSubsystem pushes them)
	void SetLockedMoves(const TSet<FString>& Ids);
	bool IsMoveLocked(const FString& Id) const { return Machine.IsLocked(TCHAR_TO_UTF8(*Id)); }

	// ---- meters, for the HUD and the rest of Arin ----
	void AddFury(float Amount);
	UFUNCTION(BlueprintPure, Category = "Combo") float GetFury() const { return Fury; }
	UFUNCTION(BlueprintPure, Category = "Combo") bool IsFuryActive() const { return FuryTime > 0.f; }
	UFUNCTION(BlueprintPure, Category = "Combo") float GetFuryTime() const { return FuryTime; }
	UFUNCTION(BlueprintPure, Category = "Combo") int32 GetComboCount() const { return Counter.Count; }
	// Tether Pulls that bit a foe (the opening's lessons)
	int32 GetPullsLanded() const { return PullsLanded; }
	// Tether Pulls that started on a foe, landed or not (the practice's PULL step: a raider at arm's length took
	// the chain without the hook biting, so the step waited out its 20 s timeout twice)
	int32 GetPullsStarted() const { return PullsStarted; }
	// (COMBAT-DEPTH-REPORT 4.6): what PULL will take if pressed now (the HUD's bracket); null when nothing.
	// bWeak: its open weak point (a lens, a boss's glow, a raised lantern) rather than the body
	ALGEnemy* GetPullMarker(bool& bWeak);
	UFUNCTION(BlueprintPure, Category = "Combo") int32 GetBestCombo() const { return Counter.Best; }
	void ResetCombo() { Counter.Reset(); }

	// ---- state ----
	UFUNCTION(BlueprintPure, Category = "Combo") bool IsAttacking() const { return Machine.IsAttacking(); }
	UFUNCTION(BlueprintPure, Category = "Combo") FName GetCurrentMoveId() const;
	const LGCore::MoveSpec* GetCurrentMove() const { return Machine.CurrentMove(); }
	double GetMoveTime() const { return Machine.GetActive().Time; }
	bool IsHangingInAir() const;
	// the yaw the current move was aimed at when it started (a spin turns the body away from it)
	float GetAimYaw() const { return Yaw0; }
	float GetPlungeSpeed() const;
	void SetWeapon(LGCore::EWeapon InWeapon) { Machine.Weapon = InWeapon; }
	LGCore::EWeapon GetWeapon() const { return Machine.Weapon; }
	const LGCore::MoveTable& GetTable() const;
	// QA counters keyed by the exact move id (FName keys print in whatever case a cooked build kept)
	const TMap<FString, int32>& GetUseCounts() const { return UseCounts; }
	const TMap<FString, FLGMoveStat>& GetMoveStats() const { return Stats; }
	// QA: clear the counters, and a full meter with Ash Fury off
	FString DescribeForQA() const;
	// QA (the deaths QA's move kills): one contact of the move on this foe through the real hit path (the hook, the
	// blow, the haul, the hit-stop); bFirstContact starts a fresh move (its hook not yet thrown); false: no such move
	bool QAStrike(ALGEnemy* Enemy, const FString& MoveId, bool bFirstContact);
	void ResetQA() { UseCounts.Reset(); Stats.Reset(); Counter.Reset(); FuryTime = 0.f; Fury = 0.f; ResetPowers(); }

	UPROPERTY(BlueprintAssignable) FLGOnMove OnMoveStarted;
	UPROPERTY(BlueprintAssignable) FLGOnCombo OnComboHit;

	UPROPERTY(EditAnywhere, Category = "Combo") TObjectPtr<UNiagaraSystem> ImpactSystem;
	UPROPERTY(EditAnywhere, Category = "Combo") TObjectPtr<UNiagaraSystem> ShockwaveSystem;
	// snow thrown up at a struck foe's feet
	UPROPERTY(EditAnywhere, Category = "Combo") TObjectPtr<UNiagaraSystem> SnowKickSystem;
	// the fiery crescent at a blow's contact, on a camera-facing quad (M_FX_Slash)
	UPROPERTY(EditAnywhere, Category = "Combo") TObjectPtr<UMaterialInterface> SlashMaterial;
	UPROPERTY(EditAnywhere, Category = "Combo") TObjectPtr<UMaterialInterface> ScorchMaterial;
	UPROPERTY(EditAnywhere, Category = "Combo") TObjectPtr<UMaterialInterface> RingMaterial;
	// the Fury aura (Data/FX.json "furyAura"), stopped when the Fury burns out
	UPROPERTY(Transient) TArray<TObjectPtr<class UNiagaraComponent>> FuryAura;
	// the glow round Arin while Ash Fury burns (LGSurgeFX.h)
	TWeakObjectPtr<class ALGFuryAura> FuryGlow;
	// the drawn brand's drop across an arc swing (m, move space): +half at the start, -half at the end (visual only)
	UPROPERTY(EditAnywhere, Category = "Combo") float SlashTilt = 1.2f;
	// how far a ground strike pitches the body into the blow (degrees; visual only)
	UPROPERTY(EditAnywhere, Category = "Combo") float CommitDeg = 9.f;
	// and how far it turns the body through the swing (degrees about the vertical; visual only)
	UPROPERTY(EditAnywhere, Category = "Combo") float TwistDeg = 44.f;
	float Commit = 0.f, Twist = 0.f;

protected:
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	// release AIR-10: the move is being ended by a landing
	bool bEndingOnLanding = false;
	// the scripted part of the grabs, the finisher and the powers (LGMovesV07.cpp)
	void BeginV07(const LGCore::MoveSpec& Move);
	void EndV07(const LGCore::MoveSpec& Move, bool bInterrupted);
	void TickV07(float Dt);
	void SlamHeld(const LGCore::MoveSpec& Move, const FVector& At);
	void HitWith(ALGEnemy* E, const LGCore::MoveSpec& Move, float Damage, ELGStagger Stagger, float Push, float HitStop, bool bReact = true, float Launch = 0.f);
	void HandleAreaAt(const LGCore::MoveSpec& Move, const LGCore::AreaSpec& Area, const FVector& Center);
	TWeakObjectPtr<ALGEnemy> GrabFoe, ThrownFoe, ShardFoe, PendingGrab;
	FVector GrabFrom = FVector::ZeroVector, ShardAt = FVector::ZeroVector;
	float ShardLeft = -1.f, ThrownLeft = 0.f, PowerCool[3] = { 0.f, 0.f, 0.f };
	int32 BurstsDone = 0, MaelTicks = 0;
	bool bSeized = false, bSlammed = false, bThrownHit = false, bFinisherStruck = false, bReleaseCheck = false, bShardThrown = false;

	friend struct FLGComboHostAdapter;
	// the machine's callbacks
	void HandleMoveStarted(const LGCore::MoveSpec& Move, double Keep);
	void HandleMoveEnded(const LGCore::MoveSpec& Move, bool bInterrupted);
	void HandleSweep(const LGCore::MoveSpec& Move, int HeadIndex, int Pass, const LGCore::Vec3& Head);
	void HandleCrack(const LGCore::MoveSpec& Move, const LGCore::Vec3& Head);
	void HandleArea(const LGCore::MoveSpec& Move, const LGCore::AreaSpec& Area);
	void HandleFollowLeap(const LGCore::MoveSpec& Move);
	void HandleTired(const LGCore::MoveSpec& Move);
	// upgrades: a Tether blow's damage and a Tether head's reach (move space) after the burned stone's upgrades
	float DamageScaleFor(const LGCore::MoveSpec& Move) const;
	LGCore::Vec3 Reached(const LGCore::MoveSpec& Move, const LGCore::Vec3& Head) const;
	// urns in the chain's path or a shockwave's ring
	void BreakAlong(const FVector& A, const FVector& B, float WidthCm, const FVector& From);
	float FuryCap() const;
	// the crescent slash at a contact: tilted along the swing, sized by the blow, swept on and burnt out in ~0.22 s
	struct FLGSlash { TWeakObjectPtr<UStaticMeshComponent> Mesh; TWeakObjectPtr<UMaterialInstanceDynamic> Mid; float Age = 0.f, Life = 0.22f, Size = 200.f; };
	TArray<FLGSlash> Slashes;
	double LastSlashAt = -9.0;
	// a blow lights its surroundings for an instant: a short orange point-light flash at the contact
	struct FLGFlash { TWeakObjectPtr<class UPointLightComponent> Light; float Age = 0.f, Life = 0.14f, Peak = 60.f; };
	TArray<FLGFlash> Flashes;
	void SpawnSlash(const FVector& At, const LGCore::MoveSpec* Move, float Weight);
	void SpawnFlash(const FVector& At, float Weight);
	void TickSlashes(float Dt);

	ALGCharacter* Arin() const;
	FVector Feet() const;
	// the tap-picked foe, then the Simple controls' soft target (LGCore::Wire::AimPick), else the nearest in front;
	// OutStepM: the step toward a picked / soft foe standing a little past the move's reach (LGCore::Wire::AimStepM)
	ALGEnemy* AimTarget(const LGCore::MoveSpec& Move, float* OutStepM = nullptr) const;
	ALGEnemy* PullTarget(float RangeM, bool bAir) const;
	ALGEnemy* PullPickR36(float RangeM, bool bAir) const;
	TWeakObjectPtr<ALGEnemy> Marker;
	float MarkerAge = 99.f;
	void Strike(ALGEnemy* Enemy, const LGCore::MoveSpec& Move, const FVector& Contact);
	bool Hook(ALGEnemy* Enemy, const LGCore::MoveSpec& Move);
	void AfterHit(ALGEnemy* Enemy, float Dealt, float HitStop, float Weight, const LGCore::MoveSpec* Move);
	void UpdateHeads();
	void Scorch(const FVector& At, float RadiusCm, bool bRing = true);
	void Press(LGCore::EButton Button);
	void SyncOwnerState();

	LGCore::ComboMachine Machine;
	FLGComboHostAdapter HostAdapter;
	LGCore::ComboCounter Counter;
	float Yaw0 = 0.f;
	float AimStep = 0.f; // metres stepped toward the aim target over the move's startup (moves without a lunge)
	TSet<uint64> HitKeys;
	bool bHooked = false;
	// the swing sound of the current move has played; the Cyclone's loop
	bool bSwung = false;
	UPROPERTY(Transient) TObjectPtr<class UAudioComponent> SpinLoop;
	UPROPERTY(Transient) TObjectPtr<class UAudioComponent> FuryLoop;
	void TickSwing();
	float Fury = 0.f, FuryTime = 0.f;
	TMap<FString, int32> UseCounts;
	TMap<FString, FLGMoveStat> Stats;
	void Record(const LGCore::MoveSpec& Move, const FLGHit& Hit, float Dealt);
	int32 PullsLanded = 0;
	int32 PullsStarted = 0;
};
