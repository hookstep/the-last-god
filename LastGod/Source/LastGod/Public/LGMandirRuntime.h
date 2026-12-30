// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// The mandir as a played scene, the Unreal side of LGCore/LGMandir.h. Two places in
// Chapter One's map, both played, no film:
//   B  the Vishnu mandir behind the old shrine, after Veyr (ELGStage::Altar): the fire from the ember in a small diya, the
//      seven lamps, the bell and the doors, the blades laid at the threshold ("Pranam, Prabhu" on the kneel), the bow on the
//      bow stone, the lens settling on the murti (A1), Vishnu's voice beyond the fire, the lens on the lamps (V), the rewards
//   A  the Mahadev sthan beside the village lane (ELGStage::Gate and Ascent): hold to bow, the lens on the murti, the heal
// The game mode makes one when the map holds the pieces Scripts/build_mandir.py places (actor tags), hands it its stage,
// E and USE (Tap), the bow's hold (BowHoldTakes) and, while it holds Arin in a scene, the skip buttons (Hold). It drives the
// pieces the level placed: the flames, the lamps' warm reach on the stone (MPC_Mandir), the scene's two lights, the bell,
// the door leaves and their blocker, the diya in his hand and on the threshold; his blades (sheathed, laid, taken back), his
// kneel, the lenses, the mark where the next tap is (no words, never on a murti), the voice line's words, the sounds, the
// save and the usage events. Switch: lg.Mandir (0: the shrine as 1.0.48, the film included).
#pragma once

#include "CoreMinimal.h"
#include "Engine/Scene.h"
#include "LGBareFeetRuntime.h"
#include "LGCore/LGCourt.h"
#include "LGCore/LGMandir.h"
#include "LGCore/LGShiva.h"
#include "LGMandirRuntime.generated.h"

class AHUD;
class ALGGameMode;
class ALGCharacter;
class ACameraActor;
class UCanvas;
class USoundBase;
class UAudioComponent;
class UMaterialParameterCollection;
class ULevelStreamingDynamic;
class UNiagaraSystem;

UCLASS()
class LASTGOD_API ULGMandir : public UObject
{
	GENERATED_BODY()
public:
	// lg.Mandir (1: on)
	static bool SwitchOn();
	// finds the pieces in the map; false when it holds neither place
	bool Init(ALGGameMode* InMode);
	bool HasMandir() const { return bMandir; }
	bool HasSthan() const { return bSthan; }
	// the map ends: Arin, the HUD and the view put back
	void Shutdown();
	// the stage after Veyr began (played to, or opened from its checkpoint): the scene as the save left it
	void BeginAltar(const LGCore::Mandir::FSaved& Saved, bool bFromCheckpoint, bool bDoneBefore = false);
	// a stage of Chapter One began (the sthan's bow is offered at the gate and on the ascent; any scene running is ended)
	void StageChanged();
	void SetSthanBowed(bool bBowed) { LGCore::Mandir::Sthan::FSaved S; S.bDone = bBowed; Sthan.Restore(S); }
	// one frame (the game mode's tick)
	void Tick(float Dt);
	// E or USE: true when the place took the press
	bool Tap();
	// the bow a hold of E or USE goes to where he stands now: the sthan's, Vishnu's in the hall, Mahadev's in the court. The one
	// rule for the press (BowHoldTakes) and for the phone's USE, which stays down with the thumb while there is one
	enum class EBow : uint8 { None, Sthan, Hall, Court };
	EBow BowOffered() const;
	// the bow's hold: E or USE down or up; true when it went to a bow (offered, or a hold of it running)
	bool BowHoldTakes(bool bPressed);
	// a scene holds Arin (the laying, a settle, the voice line): the skip buttons go to Hold
	bool Holds() const;
	void Hold(bool bDown);
	// the scene is done (bowed, answered, rewarded): the ember's E ends the chapter again
	bool Complete() const { return bMandir && Scene.Complete(); }
	// the voice line was said in this mandir (its rewards given in a scene of its own, not a save from before it stood
	// done, and its take in the build): Chapter One's ending does not say the same words again. A build without Vishnu's
	// take bows in silence, so the ending keeps the fire's take of them (the words are never lost)
	bool LineHeard() const { return bMandir && Scene.bRewards && !bStoodDone && LineSound != nullptr; }
	// that line's own take (Content/Audio/Voice): Vishnu's voice, a man's, never the fire's
	static const TCHAR* LineVoiceName();
	// and the take of the same words Chapter One's ending names, left out of the ending once the line was heard here
	// (the fire's; the ending keeps it for a game that never played the mandir)
	static const TCHAR* EndingVoiceName();
	// Arin is in the mandir's own ground or at its ember: the chapter's text prompt stays away (the mark speaks)
	bool OwnsPrompt() const;
	// true when a murti's outline on the screen meets Rect (0..1 of the viewport): the HUD's words and marks keep off it
	bool MurtiCovers(const APlayerController* PC, const FBox2D& Rect) const;
	// the objective's line and where it points at the shrine after Veyr; false: the chapter's own
	bool Objective(FText& Out) const;
	bool ObjectiveTarget(FVector& Out) const;
	// the world point of the mark drawn now (and its hold fill); false: none
	bool Mark(FVector& At, float& OutFill, bool& bHold) const;
	bool InAltar() const { return bAltar; }
	// the phone's USE lights when a tap is offered
	bool Offers() const { return bOfferNow; }
	// the lens the view was last given (ApplyLens; the "Mandir: lens a -> b" log line)
	LGCore::Mandir::ELens LensShown() const { return LensNow; }
	// over the picture, from the HUD's canvas (so a capture of the view has it too): the mark where the next tap or hold is
	// (a ring, its hold filling round it; never words, never on a murti), the skip's thin bar in the corner during a settle
	// or the voice line, and the voice line's words (and his "Pranam, Prabhu") in the lower third (Settings > Subtitles)
	void DrawHud(AHUD* Hud, UCanvas* Canvas) const;

	// the courts' life (LGCore/LGCourt.h; LGCourtRuntime.cpp): E or USE at the sthan's bell or its cow, anywhere in
	// Chapter One (true when it took the press)
	bool TapSthan();
	// the murtis tried in the sthan side by side (tags SthanMurti_<name>, one shown): -devSthanMurti=<name> picks
	// one at the start, the comparison walk shows each in turn. The build keeps only the chosen one, tagged SthanMurti
	bool ShowSthanVariant(const FString& Name);
	TArray<FString> SthanVariantNames() const;
	// the sthan as the story's step at the gate, not yet bowed in this save: its objective line and where it points
	bool SthanObjective(FText& Out) const;
	bool SthanObjectiveTarget(FVector& Out) const;

	LGCore::Mandir::FScene Scene;
	LGCore::Mandir::Sthan::FBow Sthan;
	LGCore::Mandir::Court::FSthanCourt SthanCourt;
	LGCore::Mandir::Court::FCourtyard Yard;
	// Mahadev's open court behind the hall (LGCore/LGShiva.h, LGShivaRuntime.cpp): lg.ShivaCourt (0 by default: the
	// figure's licence does not cover a worldwide release), its own level streamed in over the village in Chapter One
	static bool ShivaOn();
	// whether a phone's button stands on the screen now (its name in LGTouch.cpp): all of them, but for Mahadev's forecourt and court
	// (LGCore::Shiva::TouchShows). Both of the phone's layouts ask this
	static bool TouchShows(const UWorld* W, FName Button);
	// from Mahadev's forecourt on, while he strolls there (LGCore::Shiva::FDarshan::Strolls), none of the fight's signs are up:
	// no bars, no "ready", no pips. What stays: the place's one line and the ring on the flags. Asked by the HUD every frame
	static bool QuietHud(const UWorld* W);
	// the benchmark's scene of the court (LGCore/LGBench.h Court): the hall's scene stands done and he waits in the courtyard until the
	// court is in, then he is set down before its gate (true once the gate's lens has him); then what a player does there, a frame at a time
	static bool BenchCourtStands(ALGGameMode* Mode, ALGCharacter* A, bool& bBegun);
	static void BenchCourt(ALGGameMode* Mode, ALGCharacter* A, int32& Step);
	// and its scene of the way there (Shrine): from the last lamp through the bow to the lane, while the court's level comes in
	static bool BenchShrineStands(ALGGameMode* Mode, ALGCharacter* A, bool& bBegun);
	static void BenchShrine(ALGGameMode* Mode, ALGCharacter* A, int32& Step, float Dt);
	// tests only (lg.ShivaKnobs): one of the tries put on the court's materials and light, 0 the level as it is. -> how many there are
	int32 PutShivaKnobs(int32 Try);
	bool HasShiva() const { return bShiva; }
	// the court's own level asked for, once a map, when Veyr has fallen: by BeginAltar, whichever way that stage begins, so a save that
	// opens in it still asks in the map's first frame, behind the card. (asked at every start of the map, its title screen too)
	void AskShiva();
	// the chapter's end has begun: whether he bowed before Mahadev, and if not why (one line in the log)
	void TellShivaEnd() const;
	const LGCore::Shiva::FComing& ShivaComing() const { return Coming; }
	float BedScale() const { return 1.f - 0.8f * ShivaHeard.Morning; }
	LGCore::Shiva::FDarshan Shiva;
	virtual UWorld* GetWorld() const override;

private:
	ALGCharacter* Arin() const;
	LGCore::Mandir::FWorld World() const;
	LGCore::Mandir::Sthan::FWorld SthanWorld() const;
	bool MenuOpen() const;
	bool WriteAllowed() const;
	float NearestFoeM() const;
	void TickScene(float Dt);
	void TickSthan(float Dt);
	void OnEvent(const LGCore::Mandir::FEvent& E, bool bSthan);
	void ApplyLamps(float Dt);
	void ApplyDoors();
	void ApplySnow(bool bAtAltar);
	void ApplyBell(float Dt);
	void ApplyArin(float Dt);
	void KeepFoesOff();
	void ApplyLens(LGCore::Mandir::ELens Want);
	void HideHud(bool bHide);
	void SaveScene();
	void Grant();
	void SayLine();
	void StopLine();
	// Arin's "Pranam, Prabhu" on the threshold's kneel (LGCore::Darshan::Line's take), and its end
	void SayPranam();
	void StopPranam(float FadeSeconds);
	FVector Ue(const LGCore::Mandir::FPoint& P) const;
	double GroundJs(double X, double Z) const;
	AActor* Tagged(const TCHAR* Tag) const;

	TWeakObjectPtr<ALGGameMode> Mode;
	bool bMandir = false, bSthan = false;
	bool bAltar = false;        // the scene runs (Chapter One's stage after Veyr)
	bool bStoodDone = false;    // the scene stood done for a save from before the mandir (LGCore::Mandir::PastItBefore)
	bool bOfferNow = false;
	EBow BowWas = EBow::None; // the bow in his reach at the last tick
	TArray<TWeakObjectPtr<AActor>> Flames;          // MandirFlame0..6
	TWeakObjectPtr<AActor> Bell, DoorL, DoorR, DoorBlock, LightA, LightB, DiyaDown, DiyaDownFlame, DiyaHand, DiyaHandFlame;
	TWeakObjectPtr<AActor> SthanMurti, MurtiB;
	TWeakObjectPtr<class UNiagaraComponent> SnowFall;
	TArray<FVector> FlameScale;
	// each pillar's own light (MandirFlameLight0..6, flickering with its flame) and the short row of diyas along the
	// path that catches with it (MandirRowFlame<i>, any number a lamp)
	TArray<TWeakObjectPtr<AActor>> FlameLights;
	TArray<float> FlameLightFull;
	TArray<TPair<int32, TWeakObjectPtr<AActor>>> RowFlames;
	float Clock = 0.f;
	// the mandir's ground at dusk: a warm, darker grade on the play camera and the scene's lens while he is inside it
	float DuskW = 0.f;
	bool bDuskBase = false;
	FPostProcessSettings DuskBase;
	// the sky and the fog at dusk too (the look's height fog and sky atmosphere, two colours: nothing more to draw)
	TWeakObjectPtr<class UExponentialHeightFogComponent> DuskFog;
	TWeakObjectPtr<class USkyAtmosphereComponent> DuskSky;
	FLinearColor DuskFogBase = FLinearColor::White, DuskSkyBase = FLinearColor::White;
	bool bDuskSkyBase = false;
	void TintDuskSky(float W);
	void ApplyDusk(float Dt);
	void GradeDusk(class UCameraComponent* C, float W) const;
	FRotator BellRot0, DoorLRot0, DoorRRot0;
	// the laying at the threshold: it begins with a cut in which he is set on the spot (bLayPlace: due), and its two blades (0 the
	// right hand's) go down with his hands: how far that is, where they leave them and lie, and where that hand was then
	void PlaceForLaying(ALGCharacter* A);
	void LayBlades(ALGCharacter* A, bool bLaying);
	enum class ELayStep : uint8 { None, InHand, Down, Lain };
	ELayStep LayStep = ELayStep::None;
	bool bLayPlace = false;
	FTransform LaidFrom[2], LaidAt[2];
	FVector LaidHand[2] = { FVector::ZeroVector, FVector::ZeroVector };
	// bare feet on holy ground (LGBareFeetRuntime.h/.cpp), and his weapons beside his way there, not across it
	// (LayAside, in the same file; Aside: the first of those it has put there)
	FLGBareFeet BareFoot;
	void ApplyFeet(float Dt);
	void LayAside(ALGCharacter* A, bool bCourt);
	TWeakObjectPtr<UPrimitiveComponent> Aside;
	float KneelT = -1.f, KneelLength = 0.f;
	bool bToastDue = false;     // the second life's line once he is out of the hall
	UPROPERTY(Transient) TObjectPtr<UMaterialParameterCollection> Collection;
	UPROPERTY(Transient) TObjectPtr<USoundBase> LineSound;
	UPROPERTY(Transient) TObjectPtr<USoundBase> PranamSound;
	UPROPERTY(Transient) TObjectPtr<ACameraActor> Lens;
	TWeakObjectPtr<UAudioComponent> LineVoice, PranamVoice;
	float PranamT = -1.f;       // seconds into his "Pranam, Prabhu" (its words; -1: none)
	UPROPERTY(Transient) TObjectPtr<class ULGTempleWords> Words; // the words said here, over the hidden HUD (lg.TempleWords)
	void ApplyWords();
	bool bPranamSaid = false;   // said in this laying (once a laying)
	LGCore::Mandir::ELens LensNow = LGCore::Mandir::ELens::Play;
	int32 NewestLamp = -1;
	float NewestT = 99.f;       // seconds since the newest flame caught (the moving light's jump and fade)
	float FaceW = 0.f, FlameW = 1.f; // how far the moving light is up at the murti's face, and at the newest flame
	float LightAReachCm = 1400.f;    // and its reach there, the level's own
	float BellT = 99.f;         // seconds since the last strike
	float LineT = -1.f;         // seconds into the voice line's words (-1: none)
	float RewardToast = -1.f;
	bool bKneeling = false, bHudHidden = false, bHeldCine = false;
	float HudOpacity = 1.f;
	double SthanGroundY = LGCore::Mandir::Plan::SthanGroundY;
	// the courts' pieces (actor tags SthanBell, SthanCow, MandirChime<i>, MandirYardFlame<i>, MandirExitL/R/Block)
	void FindCourtPiece(const FString& Tag, AActor* A);
	void TickCourt(float Dt);
	void OnCourtEvent(const LGCore::Mandir::FEvent& E);
	void ApplyCourt(float Dt);
	TWeakObjectPtr<AActor> SthanBell, Cow, ExitL, ExitR, ExitBlock;
	TMap<int32, TWeakObjectPtr<AActor>> Chimes, YardFlames;
	TMap<int32, FRotator> ChimeRot0;
	TMap<FString, TWeakObjectPtr<AActor>> SthanVariants;
	TMap<int32, FVector> YardFlameScale;
	FRotator SthanBellRot0 = FRotator::ZeroRotator, CowRot0 = FRotator::ZeroRotator, ExitLRot0 = FRotator::ZeroRotator, ExitRRot0 = FRotator::ZeroRotator;
	float SthanBellT = 99.f;
	float CowTurn = 0.f;        // degrees she has turned her head (her body, a little) toward him
	float CowTurnRate = 0.f;    // and how fast, degrees a second (LGCore::Mandir::Court::CowTurnStep)
	bool bCowEating = false;
	bool bChapterOn = false;    // walked out on the road east: Chapter One's end begun
	LGCore::Mandir::EStage StageWas = LGCore::Mandir::EStage::Idle;
	uint8 LitWas = 0;
	// Mahadev's open court (LGShivaRuntime.cpp)
	LGCore::Shiva::FWorld ShivaWorld() const;
	bool ShivaStands() const;   // the court's level is in and shown, the figure in it
	void TickShiva(float Dt);
	void OnShivaEvent(LGCore::Shiva::EEvent E);
	// Arin's own words at the court's gate, before the bow (LGCore::Shiva::Line): his voice, and the words over DrawHud's canvas
	void SayShivaLine();
	void DrawShivaLine(const APlayerController* PC, UCanvas* C) const;
	UPROPERTY(Transient) TObjectPtr<USoundBase> ShivaSound;
	// the court's own air (LGCore::Shiva::HeardAt, eased): the morning, the drone under the bow, the lingam's dripping pot. The
	// chapter's bed (the storm's wind) goes down for them: BedScale, read by ALGGameMode's ambience. bOurs: he is on the forecourt or
	// in the court, where the play's music is silent
	void TickShivaSound(float Dt, const LGCore::Shiva::FHeard& Want, bool bOurs);
	LGCore::Shiva::FHeard ShivaHeard;
	struct FShivaLoop { TWeakObjectPtr<UAudioComponent> At; bool bAsked = false; };
	FShivaLoop ShivaMorning, ShivaDrone, ShivaDrip;
	bool bShivaHush = false;
	TWeakObjectPtr<AActor> ShivaLingam;
	UPROPERTY(Transient) TObjectPtr<UNiagaraSystem> ShivaDust;  // the paving's dust at his feet from the lane on
	void ApplyShivaLens(float Dt);
	bool bShiva = false;        // the court is in: its level shown, its pieces found, the parapet open
	// its level on the way there (LGCore::Shiva::FComing decides; LGShivaRuntime.cpp)
	LGCore::Shiva::FComing Coming;
	LGCore::Shiva::FComing::EHow ShivaTold = LGCore::Shiva::FComing::EHow::Coming;     // the last of them the log has told
	double ShivaAskedAt = 0.0, ShivaHeldUntil = 0.0;   // real seconds of the world; held back by a test until then (0: not)
	float ShivaLoadedIn = -1.f;                        // seconds from the asking until it was loaded (-1: not yet)
	int32 ShivaSettled = 0;                            // how many of SettleShiva's three parts are done
	bool bShivaHurry = false;
	void LoadShiva();
	bool BringShiva(float Dt);
	void SettleShiva(int32 Third);
	void TellShiva(const FString& More = FString());
	TWeakObjectPtr<ULevelStreamingDynamic> ShivaLevel;
	TWeakObjectPtr<AActor> ShivaMurti;
	TArray<TPair<TWeakObjectPtr<AActor>, FRotator>> ShivaBells;   // the gate's, each as it hangs
	float ShivaBellT = 99.f;
	FVector ShivaSlideFrom = FVector::ZeroVector;
	float ShivaSlideT = -1.f;
	UPROPERTY(Transient) TObjectPtr<ACameraActor> ShivaLens;
	int32 ShivaLensMode = 0;     // 0 the play lens, 1 the lane's or the approach's lens, 2 the scene's shots, 3 the gate's locked wide, 4 the east gate's wide, 5 the forecourt's far wide
	// the village's trees near the way (found once the court is in) and those hidden from the lens now
	TArray<TWeakObjectPtr<AActor>> ShivaTrees;
	TArray<TWeakObjectPtr<AActor>> ShivaHidden;
	TArray<TWeakObjectPtr<AActor>> ShivaNear;      // every other actor near the way (logged once when in or beside the lens's view)
	TArray<TWeakObjectPtr<AActor>> ShivaWaySet;    // trees and rock set beside the lane hidden for the whole walk's lens
	TSet<FName> ShivaNearLogged;
	bool bShivaWayCut = false;
	void HideShivaOccluders(const FVector& Cam, const FVector& Target);
	void FitShivaMurti();
	// a rect of the screen (0..1, as MurtiCovers) touches Mahadev in his open court; what a build not for the stores watches and tests
	bool ShivaCovers(const APlayerController* PC, FBox2D Rect) const;
	void TestShiva(float Dt);
	float ShivaApproachW = 0.f;
	float ShivaWayW = 0.f;      // the lens over the lane and the forecourt
	float ShivaEndT = -1.f;     // the fade to black before Chapter One's ending
};

// the mandir's scripted walk (-devMandirWalk=<dir>, never in Shipping): from the shrine's checkpoint after Veyr it plays the
// scene as a player would (walks to the ember, takes the fire, lights the seven lamps, rings the bell, lays the blades, holds
// the bow, waits out the settle and the voice line, walks back out), and with -devMandirWalkPart=sthan the sthan's bow from
// the gate's checkpoint. It writes every frame from the player's camera as a JPEG (<dir>/frames, for the 720p video), the
// named stills as PNG, and a line per step to the log; then it ends the game
namespace LGMandirWalk
{
	LASTGOD_API bool Active();
	void Tick(ALGGameMode* Mode, float Dt);
	// the same walk played for the chapter bot at Chapter One's shrine (never in Shipping): 1 while it plays, 0 when there is
	// nothing to play, -1 when it stopped early (LGMandirRuntime.cpp)
	int32 BotPlay(ALGGameMode* Mode, float Dt);
}
