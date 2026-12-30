// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// the camera guard, a camera modifier on the player's camera manager.
//   play      the lens never ends inside Arin. When his spring arm is pushed into him (a wall or rock at his back) or a
//             surface stands between his head and the lens, the guard looks for the open side: it swings the view round
//             him (up to 115 degrees) and raises it (up to 40), sweeping each try, and eases into the best one. As a
//             last guard his head (and the hair on it) is hidden while the lens is closer than 1.2 m to it. In a boss
//             fight a view where the boss covers him counts as blocked too.
//   cutscene  the speaking character is framed: the lens is pulled in front of whatever stands between it and the
//             speaker's head (a roof, a plank, rock), backed off a face it is inside, kept off Arin's head when Arin is
//             not the one speaking, and turned so the speaker's head sits inside the letterboxed frame; a soft key light
//             rides the lens onto the speaker. The fixes are eased within a shot and snap on a cut.
// Every fix is behind lg.UE3 (1, the default; 0 plays as r4 did), so the QA can measure before and after on one build.
// The guard also measures what the chapter bot reports (FLGCamStats), from the final view.
#pragma once

#include "CoreMinimal.h"
#include "Camera/CameraModifier.h"
#include "LGCore/LGCamSteady.h"
#include "LGCameraGuard.generated.h"

class ALGCharacter;
class ALGChapterDirector;
class APointLight;
class UPrimitiveComponent;
struct FHitResult;
struct FCollisionQueryParams;

namespace LGUE3
{
	// lg.UE3: the round-5 camera and presentation fixes (1); 0 plays as r4 did
	LASTGOD_API bool On();
	// lg.BotR5: the chapter bot's round-5 path fixes (1); 0 walks as the r4 bot did
	LASTGOD_API bool BotOn();
	// a body's head, chest and height (cm): its visible skeletal part's head bone, else its bounds' top
	LASTGOD_API FBox BodyBox(const AActor* A);
	LASTGOD_API bool BodyPoints(const AActor* A, FVector& Head, FVector& Chest, float& Height);
	// the one view allowed a roll, this frame: a close-up of a face lying on its side, turned so the face is
	// upright on the screen (the camera manager takes every other roll out). Set by the scene camera, read and cleared by
	// the camera manager.
	LASTGOD_API extern bool GSceneRollAllowed;
	// the body that says a cutscene line, by the speaker's name; null when that speaker has no body in the scene
	// (a narrator, "The fire", Saska where a scene has no body for her)
	LASTGOD_API AActor* SpeakerBody(const UWorld* World, const FString& Name);
	// lg.SceneFraming (over-the-shoulder speakers, Arin facing the speaker)
	LASTGOD_API bool SceneFramingOn();
	// (lg.ViewAfter, LGCore/LGViewAfter.h): play begins on a cut, the lens at its own distance behind him, looking to the goal, and
	// stays the player's while there is anything to do
	LASTGOD_API bool ViewAfterOn();
	// (the scene gate holds the new framing off for a moment to film the before shot)
	LASTGOD_API extern bool GSceneFramingHeld;
	// where a world point lands in a view: X, Y in -1..1 across the frame (Y up); false when it is behind the lens
	// QA (-devProbe=<file.json>): logs the surfaces under JS points and quits
	LASTGOD_API void Probe(UWorld* World);
	LASTGOD_API bool Project(const FVector& P, const FVector& Lens, const FRotator& Rot, float FovDeg, float Aspect, FVector2D& Out);

	// lg.R6: the round-6 player-eye fixes (1, the default; 0 plays as round 5 did, for before / after on one build)
	LASTGOD_API bool R6On();
	// lg.R7: the round-7 fixes (1, the default; 0 plays as round 6 did, for before / after on one build)
	LASTGOD_API bool R7On();
	// lg.R8: the round-8 fixes (1, the default; 0 plays as round 7 did, for before / after on one build): blade spec v2,
	// the cutscene lens fixes, a face measured by the part of it a player can see
	LASTGOD_API bool R8On();
	// (lg.R9, -devR9=0 plays as round 8 did)
	LASTGOD_API bool R9On();
	// (lg.R10, -devR10=0 plays as round 9 did)
	LASTGOD_API bool R10On();
	// (lg.R11, -devR11=0 plays as round 10 did)
	LASTGOD_API bool R11On();
	// the play lens in the Ember Cyclone (the arm's length, cm, and its downward look, degrees), above the
	// brands' 6.5 m spin circle (ULGCameraRig; the moves bot's game-camera shots use the same). 4.5 m at 35 degrees,
	// not 8.2 m at 28: Arin 24% of the frame's height, not 16%, and the chains still pass 2.9 m under the lens (round 10's
	// came within 0.7 m). With the brands 13 m apart on opposite sides of him, one chain leaves the frame through its
	// bottom edge for half or more of each turn at any lens that keeps him over a tenth of the frame
	constexpr float SpinLensArm = 450.f, SpinLensPitch = 35.f;
	// a cloth wrap over the crown of a body drawn without its helmet sections (Saska: round 7 left the top of her
	// skull cut away, a jagged open edge)
	LASTGOD_API void AddHeadWrap(USkeletalMeshComponent* Body);
	// the eyes behind a helm that is open over them (LGCore::FrameBudget::HelmEyesFor names the sheet): made in the
	// body's rest pose with its origin at the head bone, so it rides the head as the hood does. Nothing when the file is missing
	// CullCm: not drawn beyond this (a foe far off in a fight; 0: at every distance, a scene's lens may be a long one)
	LASTGOD_API void AddHelmEyes(USkeletalMeshComponent* Body, const FString& Mesh, float CullCm = 0.f);
	// a cap (its origin the middle of the rim, crown +Z, front +Y) on the head bone; the wool hood is taken off for it
	LASTGOD_API void AddCap(USkeletalMeshComponent* Body, const FString& Mesh, float Up = 0.f, float Fwd = 0.f, float Size = 1.f);
	// the trace channel collision-less scenery answers for the guard and the QA (no one else traces it)
	constexpr ECollisionChannel PropsChannel = ECC_GameTraceChannel6;
	// (LGCore/LGCamSteady.h 14; lg.CamSee, lg.CamGovern): small things do not push the camera, and every rule's move
	// of the play view is eased and capped (both need lg.CamSteady). SeeThrough: a component the guard tagged see-through.
	// SweepLens: a camera sweep that passes see-through props (the first real hit)
	LASTGOD_API bool SeeOn();
	LASTGOD_API bool GovernOn();
	// (LGCore/LGCamSteady.h 16; lg.CamFollow, needs lg.CamGovern): the governor's plain view follows Arin along the arm
	LASTGOD_API bool FollowOn();
	// (LGCore/LGCamSteady.h 17; lg.CamRetryCut, needs lg.CamSteady): a retry at a giant's arena starts from the plain
	// view behind Arin (the dead fight's giant framing let go on the respawn's frame; the manager's boss mark looked for again)
	LASTGOD_API bool RetryCutOn();
	// (LGCore/LGCamSteady.h 19; lg.CamPass, needs lg.CamSteady): out of a fight, what pulls the arm in as he passes does
	// not tilt the play view (the low-lens rule and the nudge's look down wait for their reason, a lens near his head is not urgent)
	LASTGOD_API bool PassOn();
	// nothing solid is hidden in play, the
	// lens goes round it
	LASTGOD_API bool SolidOn();
	// (LGCore/LGCamSteady.h 20b; lg.CamFoes, needs lg.CamSolid): nor a foe who stands between the lens and Arin
	LASTGOD_API bool FoesOn();
	LASTGOD_API bool SeeThrough(const UPrimitiveComponent* C);
	LASTGOD_API bool SweepLens(const UWorld* W, FHitResult& Hit, const FVector& From, const FVector& To, ECollisionChannel Channel, float Radius, const FCollisionQueryParams& Params);

	// what a player sees, not what the bot hopes. A body as coarse capsules from its own skeleton (torso, head,
	// arms, legs; radii from its height, a giant's bulkier): the boss covering Arin, a speaker's own arm over the face
	struct FCapsule { FVector A, B; float R; };
	LASTGOD_API void BodyCapsules(const AActor* Body, TArray<FCapsule>& Out, bool bArmsOnly = false, float Bulk = 1.f, const class USkeletalMeshComponent* Only = nullptr);
	LASTGOD_API bool SegmentBlocked(const FVector& From, const FVector& To, const TArray<FCapsule>& Caps, float Margin = 6.f);
	// how far a point is from a body's own surface in the pose it is in, standing, falling or lying (cm; under 0: inside him; 1000: no body)
	LASTGOD_API float BodyCm(const AActor* Body, const FVector& P);
	// is a foe put away by the camera rig now (his mesh hidden in game)
	LASTGOD_API bool PutAway(const AActor* Body);

	// Arin's skeleton seen through a lens: of 11 points (head, chest, pelvis, shoulders, hands, hips, feet), how many are
	// inside the frame, and how many of those nothing hides (the world on the visibility and camera channels, the boss's
	// body capsules, collision-less props the scene made solid)
	struct FBodySeen { int32 Points = 0, InFrame = 0, Visible = 0; float Frac() const { return Points ? float(Visible) / Points : 0.f; } float FracIn() const { return Points ? float(InFrame) / Points : 0.f; } };
	// (and the live effects over him, smoke and fire, as spheres)
	LASTGOD_API FBodySeen ArinSeen(const UWorld* World, const AActor* Arin, const FVector& Lens, const FRotator& Rot, float FovDeg, float Aspect, const TArray<FCapsule>& Blockers, float FrameX = 0.98f, float FrameY = 0.98f, bool bReduced = false, const TArray<FSphere>* Vfx = nullptr);

	// a face as a player sees it: the eyes (head bone + 9 cm up and forward) inside the letterboxed frame, the face
	// turned within 70 degrees of the lens, no world, no other body and none of the speaker's own arms on the line to the
	// eyes, in focus (the depth of field's blur circle at the eyes under 6 px of 1280) and not tiny on screen
	struct FFaceSeen
	{
		bool bIn = false, bToward = false, bWorldClear = false, bBodiesClear = false, bArmClear = false, bSharp = true, bBig = false, bTopIn = true;
		float Angle = 180.f, BlurPx = 0.f, FacePx = 0.f;
		FVector Eye = FVector::ZeroVector, Face = FVector::ForwardVector;
		bool Seen() const { return bIn && bTopIn && bToward && bWorldClear && bBodiesClear && bArmClear && bSharp && bBig; }
		FString Why() const;
	};
	LASTGOD_API bool EyePoint(const AActor* Body, FVector& Eye, FVector& Face, float& Scale);
	// (for a search over many lenses in one frame: Bodies: everybody's capsules, made once for all of them;
	// bTraces false: as if no wall or prop stood in the way, which no lens can beat)
	struct FFaceBodies { TArray<FCapsule> Others, Arms; };
	LASTGOD_API void FaceBodies(const AActor* Body, const TArray<const AActor*>& Others, FFaceBodies& Out);
	LASTGOD_API FFaceSeen FaceSeen(const UWorld* World, const AActor* Body, const FMinimalViewInfo& POV, float Aspect, const TArray<const AActor*>& Others, float FrameX = 0.92f, float FrameY = 0.70f, const FFaceBodies* Bodies = nullptr, bool bTraces = true);
}

// what the chapter bot reports, measured on the final view (after the guard's own fixes, or without them at lg.UE3 0)
struct FLGCamStats
{
	// play: frames and seconds; inside = the lens < 35 cm from Arin's head bone or inside his capsule; near = < 120 cm;
	// behind = a surface between his head and the lens (the lens in rock, in the ground, behind an ice slab)
	int32 PlayFrames = 0, InsideFrames = 0, NearFrames = 0, BehindFrames = 0, GuardFrames = 0, HeadHiddenFrames = 0;
	double PlaySeconds = 0.0, InsideSeconds = 0.0, NearSeconds = 0.0, BehindSeconds = 0.0, GuardSeconds = 0.0;
	// separate stretches of "inside" and "behind" (gaps under 0.3 s merge), with where and how long
	int32 InsideEpisodes = 0, BehindEpisodes = 0;
	TArray<FString> Episodes;
	// boss fights: seconds with a live boss within 40 m, and of those, Arin hidden (off the frame, behind the boss or the
	// world) or small (under 12% of the frame's height)
	double BossSeconds = 0.0, BossHiddenSeconds = 0.0, BossSmallSeconds = 0.0;
	// cutscenes: each shot (a cut in the keyed camera) and, per speaker with a body, seconds spoken and seconds seen
	// (head inside the letterboxed frame, nothing between the lens and the head, not tiny, the lens not in Arin's head)
	struct FShot
	{
		FString Scene;
		int32 Index = 0;
		float Start = 0.f, Length = 0.f, Fixed = 0.f;
		TMap<FString, FVector2D> Spoken;   // speaker -> (seconds spoken, seconds seen)
		TSet<FString> NoBody;              // speakers with no body in the scene
		TMap<FString, float> FaceSeenS;    // speaker -> seconds the face test passed
		float MinSubjectDist = 1e9f;
	};
	TArray<FShot> Shots;
	// measured on the frames as a player sees them: play seconds with under half of Arin's skeleton visible
	// (hidden) or under 80% of it inside the frame (cut off), the summed visible share; the same in boss fights
	double ArinHiddenSeconds = 0.0, ArinCutSeconds = 0.0, ArinVisSum = 0.0;
	double BossVisSum = 0.0, BossHidden6Seconds = 0.0;
	// cutscenes: why a speaker's face was missed, frames per reason
	TMap<FString, int32> FaceMiss;
	// seconds the lens sat buried in a mesh (play, cutscenes), and play seconds with a non-spark effect at a fist
	double BuriedPlaySeconds = 0.0, BuriedCineSeconds = 0.0, HandFxSeconds = 0.0;
};

UCLASS()
class LASTGOD_API ULGCameraGuard : public UCameraModifier
{
	GENERATED_BODY()

public:
	// frames whose final view pitch was brought back into the play band (QA)
	int32 PitchClamps = 0;
	ULGCameraGuard();
	virtual bool ModifyCamera(float DeltaTime, FMinimalViewInfo& InOutPOV) override;

	static ULGCameraGuard* Get(const UObject* WorldContext);
	static void Install(class APlayerController* PC);

	const FLGCamStats& Stats() const { return Numbers; }
	// what the last frame saw (the chapter bot's frame log)
	struct FFrameNote
	{
		bool bCine = false, bSeen = false, bGuard = false, bHeadHidden = false;
		FString Scene, Speaker, Subject;
		int32 Shot = -1;
		float LensHead = 0.f;
		FVector Lens = FVector::ZeroVector, Head = FVector::ZeroVector;
		FVector2D BoxMin = FVector2D::ZeroVector, BoxMax = FVector2D::ZeroVector; // the subject's box on screen, 0..1
		// round 6: the face test (cutscenes) and Arin's visible / in-frame share (play)
		bool bFace = false;
		FString FaceWhy;
		float FaceAngle = 0.f, BlurPx = 0.f, Vis = -1.f, VisIn = -1.f;
		bool bR6Fix = false;
		// the lens buried in a mesh, parts the guard hides, effects at the fists (count, the first one's name)
		bool bBuried = false;
		int32 Hidden = 0, HandFx = 0;
		FString HandFxName, VfxName;
	};
	const FFrameNote& LastNote() const { return Note; }
	// (the camera probe, ALGCameraManager): the guard's share of the play view (0..1), whether its search is on, the
	// low-lens rule's share
	float GetGuardMix() const { return GuardMix; }
	bool IsSteering() const { return bActive; }
	float GetR9Mix() const { return R9.Mix; }
	// (the probe's L, Z, gb= and hd=): the level answer holds the lens in along the arm's line; the frame-keeping
	// nudge turns the view; why the guard's tests failed (LGCore::CamSteady::EGuardWhy bits) and the arm's lens's distance
	// from his head, this frame
	bool IsLevelHeld() const { return Level.Reach >= 0.f; }
	bool IsNudging() const { return FMath::Abs(NudgePitch) > 0.5f || FMath::Abs(NudgeYaw) > 0.5f; }
	int32 GetProbeWhy() const { return ProbeWhy; }
	float GetProbeHeadCm() const { return ProbeHeadCm; }
	// (LGCore/LGCamSteady.h 14, 15; the probe's T, V and A): a see-through prop passed by the arm or hidden at the
	// lens this frame; the governor held the view off the rules' this frame; the arm's pull-in stood after the see-through
	// props were passed (a real thing stopped it)
	bool IsSeeThroughFrame() const { return bSeeFrame || SeeHidden.Num() > 0; }
	bool IsGoverning() const { return bGovFrame; }
	bool IsArmPulled(bool bEngine) const { return bEngine && !bArmSeeClear; }
	// (LGCore/LGCamSteady.h 16; the probe's X and fo=): the governor took the rules' lens whole this frame (a
	// lens-in-wall emergency), and what the arm's lag added to the lens's distance from his pivot this frame (cm, over 0:
	// the lens left behind), which the governor took into its eased offset (0 while it does not govern or lg.CamFollow is 0)
	bool IsGovEmergency() const { return bGovEmergency; }
	// (LGCore/LGCamSteady.h 19; the probe's P): round the arm's pull-in the low-lens rule, the nudge's look down or the
	// head's urgency was held off this frame, its reason not yet PassAfterS old
	bool IsPassWaiting() const { return bPassFrame; }
	// (LGCore/LGCamSteady.h 20; the probe's O, sy=, su= and sk=): the lens stands off the plain view this frame to go
	// round a solid thing: its turn, its raise (degrees) and how far in (0..1)
	bool IsRoundSolid() const { return bSolidFrame; }
	const LGCore::CamSteady::FSolidAt& GetSolidAt() const { return SolidWay.Now; }
#if !UE_BUILD_SHIPPING
	bool BossHidden(const class ALGCharacter* Arin, const struct FMinimalViewInfo& POV) const;	// (sb=: the boss of the fight, in the picture and behind scenery)
	void SolidCensus(const class ALGCharacter* Arin, const FVector& Lens, int32& Covered, bool& bIn, int32& Hidden) const;
#endif
	float GetFollowCm() const { return FollowCm; }
	// the giant's own framing holds the view (over GiantHoldW); the camera manager keeps its lens and its look up
	bool IsGiantFraming() const { return GiantW > LGCore::CamSteady::GiantHoldW; }
	// (LGCore/LGCamSteady.h 15): the camera manager's last word on a play view, after its clamps and the wall rules:
	// the view's offset from the plain view (the arm at the player's look, the band's pitch, no collision) moves toward the
	// rules' at most 4 cm and 1 degree a frame, eased in and out; a true lens-in-wall emergency takes the rules' lens whole,
	// and the aim turns faster only to keep Arin in the frame.
	// bSkip: a boss near, EYE or the look-up, a fall death. Also hides the see-through props the final lens stands in.
	// True when it moved the view
	bool Govern(const class ALGCharacter* Arin, float Dt, FMinimalViewInfo& POV, bool bSkip);
	int32 SeeThroughProps = 0, SeeHides = 0, GovFrames = 0, GovEmergencies = 0, GovKeeps = 0;

private:
	void Play(ALGCharacter* Arin, float Dt, FMinimalViewInfo& POV);
	void Cine(ALGCharacter* Arin, ALGChapterDirector* D, float Dt, FMinimalViewInfo& POV);
	void Measure(ALGCharacter* Arin, ALGChapterDirector* D, float Dt, const FMinimalViewInfo& POV);
	void SetHeadHidden(ALGCharacter* Arin, bool bHide);
	// (SK-03): a line said by nobody in the scene that keeps the shot keyed for it (lg.KeepKeyed)
	static bool KeepsOwnShot(const struct FLGLine* Line, const AActor* SpeakerBody);
	// (SK-15): the talk lamp in a kept shot, at the strength its line asks for (none unless it does)
	void KeptLamp(ALGCharacter* Arin, const struct FLGLine* Line, const FMinimalViewInfo& POV, float Dt);
	void KeyLight(const AActor* Subject, const FVector& Head, const FMinimalViewInfo& POV, float Dt, float Lux = 6.f);
	AActor* AxisSubject(const FVector& Lens, const FRotator& Rot) const;
	float Aspect() const;
	// the second reading  (LGCore/LGSceneLens.h): the scene's own person a shot is of while nobody
	// speaks; the talk lamp then, as the line of this shot has it
	AActor* SilentSubject(const ALGChapterDirector* D, const FMinimalViewInfo& POV) const;
	void SilentLamp(ALGCharacter* Arin, const ALGChapterDirector* D, AActor* Of, const FMinimalViewInfo& POV, float Dt);
	TWeakObjectPtr<AActor> R36ReactOn;   // whom this frame's reaction shot shows
	// and nothing goes away in the player's sight: the last picture of the scene, how long its shot stands, what was put away on
	// this frame (Inst -1: the whole mesh) and what stays because it was seen (until the next cut)
	struct FCineAway { TWeakObjectPtr<class UPrimitiveComponent> C; int32 Inst = -1; FBox Box = FBox(ForceInit); };
	TArray<FCineAway> CineNow;
	TSet<TPair<TWeakObjectPtr<class UPrimitiveComponent>, int32>> CineKept;
	FVector PicturedAt = FVector::ZeroVector;
	FRotator PicturedRot = FRotator::ZeroRotator;
	bool bPictured = false, bCineCutNow = false;
	float PictureAge = 0.f, PicturedFov = 90.f;
	const struct FLGLine* PicturedLine = nullptr;
	bool Stays(const class UPrimitiveComponent* C, int32 Inst = -1) const;
	void PutAway(class UPrimitiveComponent* C, int32 Inst, const FBox& Box);
	void SceneSeen(const ALGChapterDirector* D, const FMinimalViewInfo& Keyed, const FMinimalViewInfo& Final, float Dt);
	int32 CineHides = 0, CineRefused = 0;
	TWeakObjectPtr<const AActor> KeyOn;   // whose face the talk lamp was last set for

	FLGCamStats Numbers;
	FFrameNote Note;
	float VfxLogClock = 0.f;

	// play
	float Swing = 0.f, Raise = 0.f, WantSwing = 0.f, WantRaise = 0.f, SearchCool = 0.f, Clear = 0.f;
	bool bActive = false, bHeadHidden = false;
	// play frames whose lens was moved off the ground or out of the briars
	int32 R9LensFixes = 0;
	// frames the guard brought a look-up or EYE lens in along its arm out of a mesh or stems (QA)
	int32 EyeLensFixes = 0;
	// lg.CamSteady (LGCore/LGCamSteady.h): how long the plain view has failed the guard's tests, the guard's share of
	// the view (0..1), the low-lens rule's eased state and its aim's height over Arin (-1: not yet), the arm's eased reach
	// (-1: none) and the pivot it was measured from, the round-26 clamp's share of the way onto the line through his chest
	float BadFor = 0.f, GuardMix = 0.f, R9AimZ = -1.f, ArmReach = -1.f, BandHold = 0.f;
	LGCore::CamSteady::FR9 R9;
	FVector ArmRoot = FVector::ZeroVector;
	void SteadyArm(const class USpringArmComponent* Arm, const FVector& Root, const FVector& Sock, float Dt, FMinimalViewInfo& POV);
	// (LGCore/LGCamSteady.h 9-13): the level answer's held reach, the guard lens's eased reach along its own line
	// (-1: none), the nudge's steady point's height over Arin (-1: not yet) and whether it looks down, the pivot last play
	// frame (a jump of TeleportCm clears the play state), the probe's why and head distance, frames the level answer held
	LGCore::CamSteady::FLevel Level;
	float GuardReach = -1.f, NudgeAimZ = -1.f, ProbeHeadCm = 0.f;
	bool bNudgeDown = false, bPlayPivot = false;
	// (LGCore/LGCamSteady.h 19): how long the low-lens rule's reason has held and the nudge has wanted to look down
	// (round the arm's pull-in neither is answered before PassAfterS), the seconds since something real had the arm pulled in,
	// and whether one of the three waits held a rule off this frame
	float R9For = 0.f, NudgeLowFor = 0.f, ArmPullAgo = LGCore::CamSteady::PassNever;
	bool bPassFrame = false;
	FVector PlayPivot = FVector::ZeroVector;
	int32 ProbeWhy = 0, LevelFixes = 0;
	void ClearPlay();
	// (LGCore/LGCamSteady.h 14): the see-through props SolidifyProps tagged (LGSeeThrough), those hidden while the
	// final lens stands in them (soft ones) or, lg.CamSolid 0, they cover him from it (with the time it has been out), how long one not hidden yet has
	// covered him, whether the arm was taken past one this frame and its pull-in then left with nothing real behind it
	TArray<TWeakObjectPtr<class UPrimitiveComponent>> SeeProps;
	// (the see-through props that are two-sided foliage or cloth, hidden while the lens stands inside their core;
	// the lens's time inside each)
	TSet<TWeakObjectPtr<class UPrimitiveComponent>> SoftProps;
	TMap<TWeakObjectPtr<class UPrimitiveComponent>, float> SoftIn;
	int32 SoftHides = 0;
	TMap<TWeakObjectPtr<class UPrimitiveComponent>, float> SeeHidden, SeeCover;
	bool bSeeFrame = false, bArmSeeClear = false;
	// (LGCore/LGCamSteady.h 20): the see-through props a player sees as things (no rope, rod, flame or hidden box): the
	// obstacles; the way round one, the share of its line kept before a wall's edge (1: all), whether it moved the view this frame, on how many
	TArray<TWeakObjectPtr<class UPrimitiveComponent>> SolidProps;
	LGCore::CamSteady::FSolid SolidWay;
	float SolidReach = 1.f;
	// (the plain view a frame ago: how fast it turns; 1000: none. The frames nothing was looked at: SolidCalmFrames)
	float SolidPlainYaw = 1000.f, SolidPlainPitch = 0.f;
	uint32 SolidSkip = 0;
	bool bSolidFrame = false;
	int32 SolidFrames = 0;
	// (20b: the living man-sized foes drawn about him; how long one has covered him from the place the lens has reached; how far
	// it may go for what was last in the way)
	using FFoeBodies = TArray<LGCore::CamSteady::FFoe, TInlineAllocator<12>>;
	float SolidFoeFor = 0.f;
	LGCore::CamSteady::EMay SolidMay = LGCore::CamSteady::EMay::Any;
	static void FoeBodies(const class ALGCharacter* Arin, const FVector& Pivot, float Range, float RateDegS, FFoeBodies& Out);
	void SolidLens(ALGCharacter* Arin, float Dt, FMinimalViewInfo& POV);
	const class ALGEnemy* SolidBoss(const class ALGCharacter* Arin, const struct FMinimalViewInfo& POV, FVector& Head, FVector& Chest) const;
	void SolidNear(const FVector& At, float Range, TArray<const class UPrimitiveComponent*, TInlineAllocator<24>>& Out) const;
	bool SolidCovers(const ALGCharacter* Arin, const TArray<const class UPrimitiveComponent*, TInlineAllocator<24>>& Near, const FVector& L, const FVector& Head, const FVector& Chest, float Room) const;
	void TagSeeThrough(UWorld* W);
	void HideSeeThrough(const ALGCharacter* Arin, const FVector& Lens, float Dt);
	void RestoreSee();
	// (LGCore/LGCamSteady.h 15): the governor's state, the plain view's lens and turn as the view target made them
	// this frame (ModifyCamera's input, the arm's collision taken off), whether this frame is one it may govern (play, not
	// the giant framing, a spoken line's framing, a scene's hand-off, a boss or the player's own look-up), and whether it
	// moved the view this frame
	LGCore::CamSteady::FGov Gov;
	FVector GovBaseLens = FVector::ZeroVector;
	FRotator GovBaseRot = FRotator::ZeroRotator;
	bool bGovBase = false, bGovMay = false, bGovFrame = false;
	// (LGCore/LGCamSteady.h 16): this frame's emergency and the lag along the arm the plain view left out
	bool bGovEmergency = false;
	float FollowCm = 0.f;

	// cutscene: the shot and the eased correction (location offset, rotation offset)
	bool bWasCine = false;
	FVector LastKeyLoc = FVector::ZeroVector;
	FRotator LastKeyRot = FRotator::ZeroRotator;
	FVector Shift = FVector::ZeroVector;
	FQuat Turn = FQuat::Identity;
	int32 ShotIndex = -1;
	float ShotAge = 0.f;
	TWeakObjectPtr<AActor> LastSubject;
	UPROPERTY(Transient) TObjectPtr<APointLight> Key;
	// (an 8 s still frame as the first scene began): the scenes' key light made and shown for the map's
	// first 1.5 s (real time), so the draw states it needs are built under the loading gate, not as the scene cuts in
	float KeyWarmLeft = 1.5f;
	TSet<TWeakObjectPtr<class UPrimitiveComponent>> KeyLit;

	// cutscenes: the face view chosen for the speaker (an orbit round the face: yaw from its facing, pitch,
	// distance), held while it keeps the face seen; the subject it was chosen for
	bool bFaceView = false;
	float FaceYaw = 0.f, FacePitch = 0.f, FaceDist = 0.f, FaceBadFor = 0.f;
	TWeakObjectPtr<AActor> FaceFor;
	bool FaceView(ALGCharacter* Arin, AActor* Subject, const FMinimalViewInfo& Keyed, bool bSearch, FVector& OutLens, FRotator& OutRot);
	// play: Arin kept inside the frame (a yaw / pitch nudge, eased)
	float NudgeYaw = 0.f, NudgePitch = 0.f;
	// collision-less props near the play area block the camera channel (a snow slab hid Arin for 4 s)
	bool bPropsSolid = false, bWasScene = false;
	float SolidAgainAt = -1.f;
	void SolidifyProps(UWorld* W, bool bAgain = false);
	// a box per pillar of every wall with a doorway (LGCore/LGPropRules.h ArchPillars), from SolidifyProps
	void AddArchPillars(UWorld* W);
	// the boss (live, within 40 m) whose body capsules count as a blocker in play
	const class ALGEnemy* PlayBoss(const ALGCharacter* Arin) const;

	// props hidden for a cutscene shot, effects hidden while they cover Arin in play (each with its clear time)
	TSet<TWeakObjectPtr<class UPrimitiveComponent>> CineHidden;
	TMap<TWeakObjectPtr<class UNiagaraComponent>, float> VfxHidden;
	void ClearCineView(ALGCharacter* Arin, AActor* Subject, FMinimalViewInfo& POV, bool bStands = false);
	void RestoreCine();
	void HideVfx(UWorld* W, ALGCharacter* Arin, const FVector& Lens, const FVector& Head, const FVector& Chest, float Dt);
	void RestoreVfx();
	TMap<TWeakObjectPtr<class UPrimitiveComponent>, float> PropHidden, PropCover;
	// small scenery within ~2.4 m
	// in front of the final lens, hidden while it is that near (its collision stays)
	TMap<TWeakObjectPtr<class UPrimitiveComponent>, float> NearHidden;
	// (orbit: how long each thin prop has stood on the line to him, before the near fade takes it)
	TMap<TWeakObjectPtr<class UPrimitiveComponent>, float> NearCover;
	// the narration's wide shot over the fallen father, held for its line
	const struct FLGLine* NarrLine = nullptr;
	// the father's dying lines and Veyr's intro lines framed from their bodies, chosen once per line
	const struct FLGLine* R36Line = nullptr;
	FVector R36Lens = FVector::ZeroVector;
	// a narrator's line over a keyed close view of Arin's body without his head gets a medium shot of him
	bool R37NarrationShot(class ALGCharacter* Arin, const FString& Text, FMinimalViewInfo& POV);
	// a boss's signature move at its first meeting, filmed whole from a low three-quarter
	bool R37SignatureShot(class ALGCharacter* Arin, float Dt, FMinimalViewInfo& POV);
	TWeakObjectPtr<class ALGEnemy> R37SigBoss;
	FVector R37SigLens = FVector::ZeroVector;
	bool R37SigClear = false;
	FString R37NarrText;
	bool R37NarrOn = false, R37NarrLogged = false;
	FVector R37NarrLens = FVector::ZeroVector;
	FRotator R37NarrRot = FRotator::ZeroRotator;
	FRotator R36Rot = FRotator::ZeroRotator;
	// the last "keyed" line judged (scene|text), and whether its sequence shot was kept
	FString R36KeyedText;
	bool R36KeyedOk = false;
	float HeldLensFov = 0.f;
	float HeldCutS = 0.f;   // (how long the lens before a cut has been kept over the step between two keyed shots)
	int32 LastKept = INDEX_NONE;                // part 12: the scene's own "keepShots" range the lens is in
	double KeptAt = 0.0;
	bool KeyedLineHolds(class ALGChapterDirector* D, const FMinimalViewInfo& POV);
	bool R36SpeakerShot(ALGCharacter* Arin, class ALGChapterDirector* D, float Dt, FMinimalViewInfo& POV);
	void R36FaceLog(class ALGChapterDirector* D, UWorld* W, float Dt, const FMinimalViewInfo& BeforeGrammar, const FMinimalViewInfo& InOutPOV);
	// shot grammar state: the scene's 180-degree side, the last speaker (for the listener's reaction shot)
	FString R36Scene, R36ShotText, R36CheckText, R36LoggedText;
	float R36Side = 0.f, R36ReactLeft = 0.f, R36HoldLeft = 0.f;
	TWeakObjectPtr<AActor> R36LastSpeaker;
	TWeakObjectPtr<AActor> R36OtherSpeaker; // the scene's last speaker who is not Arin (his listener)
	FString R36LastSpeakerName;
	// face check: once per line, the speaker's face in the view before the grammar and after it
	const struct FLGLine* R36Checked = nullptr;
	float R36LineAge = 0.f;
	int32 FaceLines = 0, FacePassBefore = 0, FacePassAfter = 0;
	TArray<FString> FaceRows;
	// the scene gate's per-line record (-devSceneAudit=<dir>; Tools/scene_gate.py)
	FString AuditPending;
	float AuditAge = 0.f;
	// the over-the-shoulder shot's own (longer) lens, 0 = the scene's
	float R36Fov = 0.f;
	// the listener of the current over-the-shoulder shot (none: a close-up)
	TWeakObjectPtr<const AActor> R36OtsListener;
	// (LGCore::TwoShot, the scene audit: the listener in the frame for 0 of 8 Chapter I lines): a line with a listener
	// the over-the-shoulder lens could not take is a two-shot, both in the frame. R36TwoSide: the scene's side of the line
	// from Arin to the one he talks with (+1 / -1, 0 not yet chosen), so shot and reverse shot stay on one side
	bool R36TwoShot(class ALGCharacter* Arin, AActor* Subject, const AActor* Other, FVector& OutLens, FRotator& OutRot, float& OutFov);
	bool bR36TwoShot = false;
	float R36TwoSide = 0.f;
	// (the two-shot's listener, and the check every R36TwoCheck s that both still hold the frame while the scene's poses
	// settle: chosen again when either has left it)
	TWeakObjectPtr<const AActor> R36TwoOther;
	float R36TwoCheck = 0.f;
	// (a line whose two-shot found no lens: tried again R36TwoRetries more times, the next in R36TwoRetry s: LGCore::TwoShot::TwoRetryWaits)
	FString R36TwoRetryKey;
	int32 R36TwoRetries = 0;
	float R36TwoRetry = 0.f;
	// a line spoken to Arin in play frames the two of them (blend 0..1)
	float TalkFrame(class ALGCharacter* Arin, class ALGChapterDirector* D, float Dt, FMinimalViewInfo& POV);
	float TalkBlend = 0.f, TalkSide = 0.f, TalkFov = 0.f;
	FString TalkText;
	TOptional<FTransform> TalkLens;
	TWeakObjectPtr<AActor> TalkOther;
	void AuditLine(class ALGChapterDirector* D, UWorld* W, const AActor* Sp, const FMinimalViewInfo& V, bool bFaceOk, float Frac, bool bOn, bool bOcc, float Toward);
	// (LGCore::Stage: only his legs were in the frame in the air): in the air (the chain swing, a jump,
	// the Galehook's haul) the view keeps his head in the frame: the lens drawn back from a collapsed arm and raised or
	// lowered until the head sits where AirHeadWantY puts it, eased in and out
	void AirFrame(class ALGCharacter* Arin, class ALGChapterDirector* D, float Dt, FMinimalViewInfo& POV);
	float AirFor = 0.f, AirNext = 0.f;
	int32 AirShots = 0, AirEpisode = 0;
	// the scene gate's record of a scene's first frame (Tools/scene_gate.py "starts") and of every airborne moment ("air")
	void AuditStart(class ALGChapterDirector* D, UWorld* W, const FMinimalViewInfo& V);
	void AuditAir(class ALGCharacter* Arin, UWorld* W, const FMinimalViewInfo& V, bool bFixed);
public:
	// (the scene gate's records, from the view as the camera manager last left it: ALGCameraManager::DoUpdateCamera)
	void AuditFinal(const FMinimalViewInfo& V);
	// (LGCore/LGLensNear.h, the Glasswater swings): in the air the final play view's lens is kept 40 cm off solid
	// scenery (ALGCameraManager, after its last clamp); true when it moved the view. bSkip: a boss near, EYE, a fall death
	bool KeepNearClear(const class ALGCharacter* Arin, float Dt, FMinimalViewInfo& POV, bool bSkip);
	// and, every play frame, a lens touching or inside blocking scenery steps in toward his head until it is clear
	bool KeepOutOfWalls(const class ALGCharacter* Arin, FMinimalViewInfo& POV);
	int32 WallFixes = 0;
	int32 NearFixes = 0, NearHeld = -1;
	float NearBeforeCm = 999.f, NearAfterCm = 999.f;
	FVector NearOff = FVector::ZeroVector;
	bool bNearOn = false;
	// the face check for the bot's report (Shipping has no log): lines, passes before/after the grammar, one row per line
	void FaceCheckReport(int32& Lines, int32& Before, int32& After, TArray<FString>& Rows) const { Lines = FaceLines; Before = FacePassBefore; After = FacePassAfter; Rows = FaceRows; }
private:
	bool R36FaceOk(const AActor* Sp, const FMinimalViewInfo& V, float& OutFrac, bool& bOnScreen, bool& bOccluded, float& OutToward) const;
	FVector NarrLens = FVector::ZeroVector;
	FRotator NarrRot = FRotator::ZeroRotator;
	void FadeNearLens(UWorld* W, ALGCharacter* Arin, const FMinimalViewInfo& POV, float Dt);
	int32 NearFades = 0, NearFrame = 0;
	float CoveredFor = 0.f;
	// a giant's fight framed from Arin's side (the eased lens and rotation, how far in)
	// (LGCore/LGCamSteady.h 17: bRespawn, his pivot jumped this frame: with no giant left the framing is let go whole)
	bool GiantFraming(ALGCharacter* Arin, float Dt, FMinimalViewInfo& POV, bool bRespawn);
	// cutscenes: meshes whose bounds hold the lens and props crowding the lens hidden for the shot, embers at the
	// lens hidden, a speaker's own carried parts over the face hidden; play: the first frames after a scene snap the lens
	// out of Arin; a thrown brand hidden behind Arin moves the lens out (blade spec 10.6)
	void ClearCineViewR8(ALGCharacter* Arin, AActor* Subject, FMinimalViewInfo& POV);
	// the leftovers a player still saw after round 8's fixes: a speaker out of the frame or seen from behind
	// after the lens was moved out of a mesh (Saska's cap in a corner over blurred snow), the lens against a mound or a
	// thorn cage, a body part filling the frame (the glove and grip inserts, fur and strap), a lens down at the ankles
	// looking up, a carried brand in front of a face, a prop crowding a card with no one in it
	void CineR9(ALGCharacter* Arin, AActor* Subject, AActor* Speaker, bool bCut, float Dt, FMinimalViewInfo& POV, bool bKeyed = false);
	bool bR9Hold = false;
	float R9Lift = 0.f;
	bool bR9NoLift = false;   // this shot's view is as free from where it was keyed as from above
	int32 R9HoldShot = -1;
	TWeakObjectPtr<AActor> R9HoldFor;
	TArray<TPair<TWeakObjectPtr<class UInstancedStaticMeshComponent>, int32>> CineInstHidden;
	TMap<TWeakObjectPtr<class UInstancedStaticMeshComponent>, TMap<int32, FTransform>> CineInstXf;
	float SincePlay = 0.f, BrandHiddenFor = 0.f, BrandSwing = 0.f, BrandWant = 0.f, BrandShown = 0.f;
	bool bWasCineR8 = false, bFaceThrough = false;
	void BrandLens(ALGCharacter* Arin, float Dt, FMinimalViewInfo& POV);
	FVector GiantLens = FVector::ZeroVector;
	FRotator GiantRot = FRotator::ZeroRotator;
	float GiantW = 0.f;
	bool bGiantInit = false, GiantInitRot = false;
	// (the view lens as shown, swept out of walls from his chest, then eased; kept for the hand-back)
	FVector GiantView = FVector::ZeroVector;
	bool bGiantViewInit = false;
	// the giant framing searched (Arin big enough, the giant's head in the frame), four times a second
	float GiantSearchCool = 0.f, GiantBack = 380.f, GiantUp = 200.f, GiantAimK = 0.3f;
	// the giant lens's turn round Arin off the giant -> Arin line, degrees
	float GiantYaw = 0.f, GiantYawNext = 0.f;
	// frames the eased giant lens was pushed back out of the giant's body
	int32 R10GiantPushes = 0;
	// respawns that let a dead fight's giant framing go
	int32 GiantLetGos = 0;
	void HideProps(UWorld* W, ALGCharacter* Arin, const FVector& Lens, const FVector& Head, const FVector& Chest, float Dt);
	// a round-6 fix changed this frame's view (the frame log's "fix")
	bool bR6FixFrame = false;

	// episodes
	float InsideGap = 1e9f, BehindGap = 1e9f;
	double Clock = 0.0;
};
