// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGTouch.h"
#include "LastGod.h"
#include "LGCharacter.h"
#include "LGAnimInstance.h"
#include "LGFaceComponent.h"
#include "LGAttackTokenSubsystem.h"
#include "LGLaterOpen.h"
#include "LGChapter.h"
#include "LGComboComponent.h"
#include "LGEnemy.h"
#include "LGGameMode.h"
#include "LGHealthComponent.h"
#include "LGHUD.h"
#include "LGMandirRuntime.h"
#include "LGMenu.h"
#include "LGPuzzle.h"
#include "LGPuzzleBook.h"
#include "GameFramework/PhysicsVolume.h"
#include "GameFramework/PainCausingVolume.h"
#include "LGPlayBounds.h"
#include "Components/CapsuleComponent.h"
#include "LGSurgeFX.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Animation/AnimInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "LGGameplay.h"
#include "LGSave.h"
#include "LGCore/LGHaptics.h"
#include "LGCore/LGRules.h"
#include "LGCore/LGPhone.h"
#include "LGCore/LGMenuLayout.h"
#include "LGCore/LGControlsWire.h"
#include "LGCore/LGGuides.h"
#include "LGTutorial.h"
#include "LGHelpRuntime.h"
#include "LGWarpScreen.h"
#if WITH_EDITOR
#include "ShaderCompiler.h"
#endif
#if PLATFORM_IOS
#include "IOS/IOSAppDelegate.h"
#include "IOS/IOSApplication.h"
#include "IOS/IOSView.h"
#endif
#include "UnrealClient.h"

// a new player's screen (LGCore::Wire::HudShown / HudRunShown / HudUseInReachOnly): the settings' HudLessons and
// CardsSeen say which buttons he has been taught; everyone else, and every automated run, sees them all
// (the switch: 0 draws every button for everyone, the 1.0.44 screen, whatever the settings decided)
static TAutoConsoleVariable<int32> CVarTaughtButtons(TEXT("lg.TaughtButtons"), 1, TEXT("1.0.45: a new player's screen holds only the buttons taught so far (0: every button for everyone, as in 1.0.44)"));
static void HudLessonsOf(const UObject* O, int32& Lessons, int32& Cards)
{
	Lessons = LGCore::Wire::HudEverything;
	Cards = 0;
	const UWorld* W = O ? O->GetWorld() : nullptr;
	const UGameInstance* GI = W ? W->GetGameInstance() : nullptr;
	const ULGSaveSubsystem* Saves = GI ? GI->GetSubsystem<ULGSaveSubsystem>() : nullptr;
	if (const ULGSettingsSave* Set = Saves ? Saves->GetSettings() : nullptr) { Lessons = Set->HudLessons; Cards = Set->CardsSeen; }
	if (CVarTaughtButtons.GetValueOnGameThread() == 0) Lessons = LGCore::Wire::HudEverything;
}
static bool HudRunTaught(const UObject* O)
{
	int32 Lessons, Cards;
	HudLessonsOf(O, Lessons, Cards);
	return LGCore::Wire::HudRunShown(Lessons, Cards, ULGTutorialSubsystem::IsAutomatedRun());
}
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "AnimationRuntime.h"
#include "Particles/ParticleSystemComponent.h"
#include "UObject/UObjectIterator.h"
#include "Engine/Engine.h"

#include "Blueprint/WidgetTree.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CoreDelegates.h"
#include "Camera/PlayerCameraManager.h"
#include "LGCameraGuard.h"
#include "LGHeadAnimInstance.h"
#include "LGAnim.h"
#include "LGCore/LGSceneLens.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Dom/JsonObject.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformApplicationMisc.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "UnrealClient.h"

namespace
{
	// the HUD's palette (LGHUD.cpp): bone text, warm amber, ember red, near-black panels
	// (BoneInk, not Bone: in one unity file with LGTalkRuntime.cpp its Bone() lookup and this clashed)
	const FLinearColor BoneInk(0.92f, 0.9f, 0.86f, 0.92f);
	const FLinearColor FillIdle(0.02f, 0.018f, 0.016f, 0.5f);
	const FLinearColor FillDown(1.f, 0.6f, 0.2f, 0.42f);
	const FLinearColor FillEmber(0.95f, 0.16f, 0.05f, 0.5f);
	const FLinearColor RingIdle(1.f, 0.74f, 0.46f, 0.5f);
	const FLinearColor RingHot(1.f, 0.6f, 0.2f, 0.98f);
	// a look drag: UI units to the mouse's own axis units (0.07 per pixel, x 2.5 in the controller): ~0.19 degrees a unit
	constexpr float LookScale = 0.075f;

	FSlateBrush DiscBrush(float Diameter, bool bRing, const FLinearColor& Outline)
	{
		FSlateBrush B;
		B.DrawAs = ESlateBrushDrawType::RoundedBox;
		B.ImageSize = FVector2D(Diameter, Diameter);
		B.TintColor = FSlateColor(bRing ? FLinearColor::Transparent : FLinearColor::White);
		B.OutlineSettings = FSlateBrushOutlineSettings(FSlateColor(bRing ? Outline : FLinearColor::Transparent), bRing ? 2.f : 0.f);
		B.OutlineSettings.RoundingType = ESlateBrushRoundingType::HalfHeightRadius;
		return B;
	}
}

bool LGTouch::IsOn()
{
	static int32 Cached = -1;
	if (Cached < 0)
	{
		FString Dir;
		const TCHAR* C = LGLaunch::Line();
		if (FParse::Param(C, TEXT("devNoTouch"))) Cached = 0;
		else if (FParse::Param(C, TEXT("devTouch")) || FParse::Value(C, TEXT("devTouchBot="), Dir)) Cached = 1;
		else Cached = FPlatformMisc::SupportsTouchInput() ? 1 : 0;
	}
	return Cached == 1;
}

static TAutoConsoleVariable<int32> CVarSigButtons(TEXT("lg.SigButtons"), 1, TEXT("1.0.51 (LGCore/LGSceneLens.h, SK-02): the buttons are off a boss's signature shot from its first frame and on their way back 0.2 s before play. 0: they fade in and out round it"));
// the seconds a boss's signature shot still holds the view (0: none does)
static float SigShotLeft(const UWorld* W)
{
	const ULGAttackTokenSubsystem* Tok = W && CVarSigButtons.GetValueOnGameThread() != 0 ? W->GetSubsystem<ULGAttackTokenSubsystem>() : nullptr;
	if (Tok)
		for (const TWeakObjectPtr<ALGEnemy>& E : Tok->GetEnemies())
		{
			if (!E.IsValid() || !E->IsBoss()) continue;
			if (E->InSignature()) return FMath::Max(0.01f, LGCore::SceneLens::SigSeconds - E->SignatureTime());
			if (E->SignatureComing()) return LGCore::SceneLens::SigSeconds;
		}
	return 0.f;
}

// the Simple controls; 0 plays as 1.0.30, like lg.R37Combat
static TAutoConsoleVariable<int32> CVarR39Controls(TEXT("lg.R39Controls"), 1,
	TEXT("1.0.31 phone controls: 1 Simple (ATTACK, DODGE, FIRE, USE/PULL/JUMP, FURY when full, auto-target), 0 the 1.0.30 Classic layer"));
namespace { bool GSchemeSimple = true; }
// (r2: while the PULL button reads another word, HOOK on Mardun's lit link, a line's "· E" names that word, so the line and
// the button agree: cap-r2-avg-1 showed "hook it · PULL" beside a button reading HOOK)
namespace { FString GTouchPullWord; }
void ULGTouchWidget::SetPullWord(const FString& Word) { PullWord = Word; GTouchPullWord = Word; }

// part 13. The white shine says: press now. It stands on POUR, GIVE and MEND, and on FIRE over a wet place; LIFT and SET DOWN are only lit
bool ULGTouchWidget::CoastShines() const { return CoastWord == LGCore::Coast::EWord::Pour || CoastWord == LGCore::Coast::EWord::Give || CoastWord == LGCore::Coast::EWord::Mend; }
FLinearColor ULGTouchWidget::CoastFill(float Pulse) { return FLinearColor(0.92f, 0.96f, 1.f, 0.38f + 0.3f * Pulse); }
// (bars even with no word: a dark button still counts what he carries)
FString ULGTouchWidget::CoastLabel() const { return CoastBars.IsEmpty() ? PullWord : PullWord.IsEmpty() ? CoastBars : PullWord + TEXT("\n") + CoastBars; }

bool LGTouch::SimpleAllowed()
{
	return CVarR39Controls.GetValueOnGameThread() != 0;
}

bool LGTouch::IsSimple()
{
	return IsOn() && SimpleAllowed() && GSchemeSimple;
}

void LGTouch::SetSchemeSimple(bool bSimple)
{
	GSchemeSimple = bSimple;
}

bool LGTouch::NewControlsCardPending(const ULGSettingsSave* Set)
{
	FString BotDir;
	return IsOn() && SimpleAllowed() && Set && !Set->bNewControlsSeen && !ULGTutorialSubsystem::IsAutomatedRun()
		&& !FParse::Value(LGLaunch::Line(), TEXT("devTouchBot="), BotDir);
}

bool LGTouch::IsDesktopTest()
{
	return IsOn() && !FPlatformMisc::SupportsTouchInput();
}

FString LGTouch::Words(const FString& In)
{
	if (!IsOn() || In.IsEmpty()) return In;
	// E is one button on a phone: it reads USE only when a thing in reach can be used (a door, a hearth, a stone, a
	// person), else PULL; the line's own verb says which it means (every boss window is the chain's, so PULL) (the
	// rules are LGCore::PhoneWords, engine-free, so Tests/LGThornFightTests.cpp reads a line as a phone
	// shows it; "PULL (E)" no longer reads "PULL (PULL)")
	// (and in the buttons of the layout in use, LGCore::LayoutWords)
	return UTF8_TO_TCHAR(LGCore::LayoutWords(LGCore::PhoneWords(TCHAR_TO_UTF8(*In), TCHAR_TO_UTF8(*GTouchPullWord)), IsSimple()).c_str());
}

FString LGTouch::MoveInput(const FString& In)
{
	if (!IsOn()) return In;
	// Simple: the four buttons' words ("L L H" -> "ATTACK ATTACK hold ATTACK"), LGCore::Guides::SimpleInput
	return UTF8_TO_TCHAR(LGCore::LayoutInput(TCHAR_TO_UTF8(*In), IsSimple()).c_str());
}

#if PLATFORM_ANDROID
extern void AndroidThunkCpp_Vibrate(int32 Intensity, int32 Duration);
#endif

namespace { int32 GBuzzes = 0; double GLastBuzz = -1.0; }

#if PLATFORM_IOS
// the island's size from the first frame (LGCore::SafeKeeper): the window's safe edges asked on the main thread, compared
// with Slate's in the game's; when they differ the engine reads them again, by the call it makes after a turn
static void KeepSafeEdges()
{
	static LGCore::SafeKeeper Keeper;
	static FCriticalSection Lock;
	static LGCore::SafeEdges Said;
	static bool bSaid = false;
	if (!FSlateApplication::IsInitialized()) return;
	LGCore::SafeEdges Phone;
	bool bHave = false;
	{
		FScopeLock Guard(&Lock);
		Phone = Said;
		bHave = bSaid;
		bSaid = false;
	}
	if (bHave)
	{
		FDisplayMetrics M;
		FSlateApplication::Get().GetCachedDisplayMetrics(M);
		LGCore::SafeEdges Engine;
		Engine.L = static_cast<float>(M.TitleSafePaddingSize.X); Engine.T = static_cast<float>(M.TitleSafePaddingSize.Y);
		Engine.R = static_cast<float>(M.TitleSafePaddingSize.Z); Engine.B = static_cast<float>(M.TitleSafePaddingSize.W);
		if (Keeper.Tell(Phone, Engine))
		{
			UE_LOG(LogLastGod, Log, TEXT("Touch: the phone's safe edges are %.0f %.0f %.0f %.0f px, the engine had %.0f %.0f %.0f %.0f: read again"), Phone.L, Phone.T, Phone.R, Phone.B, Engine.L, Engine.T, Engine.R, Engine.B);
			dispatch_async(dispatch_get_main_queue(), ^{ FIOSApplication::UpdateSafeZoneAfterRotation(); });
		}
	}
	if (!Keeper.Ask(FPlatformTime::Seconds())) return;
	dispatch_async(dispatch_get_main_queue(), ^{
		IOSAppDelegate* App = [IOSAppDelegate GetDelegate];
		UIWindow* Window = App.Window;
		UIView* View = (UIView*)App.IOSView;
		if (!Window || !View) return;
		const UIEdgeInsets In = [Window safeAreaInsets];
		const float Px = static_cast<float>(View.contentScaleFactor);
		FScopeLock Guard(&Lock);
		Said.L = static_cast<float>(In.left) * Px; Said.T = static_cast<float>(In.top) * Px;
		Said.R = static_cast<float>(In.right) * Px; Said.B = static_cast<float>(In.bottom) * Px;
		bSaid = true;
	});
}

// (LGCore/LGHaptics.h): the engine keeps one tap ready at a time; the one played last stays ready, so a string of blows
// makes none anew. None: let go (the setting is off)
static void TapIos(LGCore::Haptics::ETap Tap)
{
	using LGCore::Haptics::ETap;
	static ETap Ready = ETap::None;
	if (Tap != Ready)
	{
		if (Ready != ETap::None) FPlatformMisc::ReleaseMobileHaptics();
		if (Tap != ETap::None) FPlatformMisc::PrepareMobileHaptics(Tap == ETap::Heavy ? EMobileHapticsType::ImpactHeavy : Tap == ETap::Medium ? EMobileHapticsType::ImpactMedium : EMobileHapticsType::ImpactLight);
		Ready = Tap;
	}
	if (Tap != ETap::None) FPlatformMisc::TriggerMobileHaptics();
}
#endif

void LGTouch::Buzz(const UObject* Context, int32 Milliseconds, float Strength)
{
	if (!IsOn() || Milliseconds <= 0) return;
	const UWorld* World = Context ? Context->GetWorld() : nullptr;
	const UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
	const ULGSaveSubsystem* S = GI ? GI->GetSubsystem<ULGSaveSubsystem>() : nullptr;
	if (S && S->GetSettings() && !S->GetSettings()->bHaptics)
	{
#if PLATFORM_IOS
		TapIos(LGCore::Haptics::ETap::None);
#endif
		return;
	}
	// (a string of hits is a run of taps, not one long buzz)
	const double T = FPlatformTime::Seconds();
	if (!LGCore::Haptics::MayFollow(T, GLastBuzz, PLATFORM_IOS != 0)) return;
	GLastBuzz = T;
	++GBuzzes;
#if PLATFORM_ANDROID
	AndroidThunkCpp_Vibrate(FMath::Clamp(FMath::RoundToInt(Strength * 255.f), 1, 255), FMath::Clamp(Milliseconds, 8, 120));
#elif PLATFORM_IOS
	TapIos(LGCore::Haptics::TapFor(Milliseconds, Strength));
#endif
}

int32 LGTouch::BuzzCount()
{
	return GBuzzes;
}

// ---------------------------------------------------------------------------------------------------------------------
// -devTouchBot=<dir>: a short fight played only through touch events, the layout photographed at the screen size the run
// was given (-ResX/-ResY), the HUD's rects checked against every control, and the pause menu driven by taps
// round 13: then the checks of that round's fixes, each a "pass <name>" or "FAIL <name> <what was found>" line in
// <dir>/checks.txt: GUARD and the run held into a scene are let go by it, the pause menu's Move List and Upgrades in
// the phone's words, the Licences page and its notices, New Game asking once more when a save exists
class FLGTouchBot
{
public:
	FLGTouchBot(ULGTouchWidget* InW, const FString& InDir) : W(InW), Dir(InDir)
	{
		IFileManager::Get().MakeDirectory(*Dir, true);
#if !UE_BUILD_SHIPPING
		FParse::Value(LGLaunch::Line(), TEXT("devSkipProof="), SkipProof);
#endif
	}
	void Tick(float Dt);

private:
	ULGTouchWidget* W;
	FString Dir;
	float T = 0.f, PhaseT = 0.f, Ready = 0.f;
	int32 Phase = 0, Shots = 0, Step = 0;
	bool bSlate = true, bChecked = false;
	float YawAtStart = 0.f;
	FVector2D LookAt = FVector2D::ZeroVector;
	bool bLookDown = false, bStickDown = false;
	TArray<TSharedPtr<FJsonValue>> Overlaps, Notes, Frames;
	TSharedPtr<FJsonObject> Report = MakeShared<FJsonObject>();
	float FoeStart = -1.f, FoeMin = 1.f;
	int32 FoesAtStart = 0, ComboMax = 0, TapsSent = 0;
	TMap<FString, int32> Downs;
	FString Waiting;

	ALGCharacter* Arin() const { return Cast<ALGCharacter>(UGameplayStatics::GetPlayerPawn(W, 0)); }
	ALGHUD* Hud() const
	{
		const APlayerController* PC = W->GetOwningPlayer();
		return PC ? Cast<ALGHUD>(PC->GetHUD()) : nullptr;
	}
	void Shot(const FString& Name)
	{
		const FString Path = FPaths::Combine(Dir, FString::Printf(TEXT("%02d-%s.png"), ++Shots, *Name));
		FScreenshotRequest::RequestScreenshot(Path, true, false);
		Frames.Add(MakeShared<FJsonValueString>(FPaths::GetCleanFilename(Path)));
		UE_LOG(LogLastGod, Log, TEXT("TouchBot: shot %s"), *Path);
	}
	void Note(const FString& S)
	{
		Notes.Add(MakeShared<FJsonValueString>(S));
		UE_LOG(LogLastGod, Log, TEXT("TouchBot: %s"), *S);
	}
	// one finger event at a point of the touch layer (or of another widget's geometry), through Slate's own touch path;
	// if Slate cannot route it (no window under the point), straight into the layer's handler
	void Touch(int32 Phase01, int32 Pointer, const FVector2D& Local, const FGeometry* Geo = nullptr)
	{
		const FGeometry& G = Geo ? *Geo : W->GetLastGeometry();
		const FVector2D Abs = G.LocalToAbsolute(Local);
		const FPointerEvent Ev(0u, static_cast<uint32>(Pointer), Abs, Abs, 1.f, Phase01 != 2, false, false);
		if (bSlate && FSlateApplication::IsInitialized())
		{
			FSlateApplication& S = FSlateApplication::Get();
			const int32 Seen = W->EventsSeen;
			if (Phase01 == 0) S.ProcessTouchStartedEvent(nullptr, Ev);
			else if (Phase01 == 1) S.ProcessTouchMovedEvent(Ev);
			else S.ProcessTouchEndedEvent(Ev);
			// a press on the layer that never reached it: Slate has no window under the point (an offscreen run)
			if (!Geo && Phase01 == 0 && W->EventsSeen == Seen)
			{
				bSlate = false;
				Note(TEXT("Slate did not route an injected touch to the layer (offscreen window): events go to its handler directly"));
				W->HandleTouch(Phase01, G, Ev);
			}
		}
		else if (!Geo) W->HandleTouch(Phase01, G, Ev);
		++TapsSent;
	}
	void Tap(FName Action, float Hold = 0.08f)
	{
		if (W->IsSimpleLayout()) { TapSimple(Action, Hold); return; }
		// lock-on, jump and Fury are gestures now: a double tap and a flick up on the camera side, FIRE held
		if (Action == TEXT("IA_Lock")) { DoubleTapLook(); return; }
		if (Action == TEXT("IA_Jump") && W->FindControl(Action) >= 0 && W->GetControls()[W->FindControl(Action)].Fill->GetVisibility() == ESlateVisibility::Collapsed) { FlickLook(FVector2D(0.f, -1.f)); return; }
		if (Action == TEXT("IA_Fury")) { Action = TEXT("IA_Surge"); Hold = 0.45f; }
		if (Action == TEXT("IA_Guard")) { Action = TEXT("IA_Roll"); Hold = FMath::Max(Hold, 0.4f); }
		Waiting = Action.ToString(); Downs.Add(Waiting, 0); TapHold = Hold; TapLeft = Hold; const int32 I = W->FindControl(Action); if (I >= 0) Touch(0, 3, W->ControlCentre(I));
	}
	// Simple: the actions on the four buttons (a heavy is ATTACK held past the hold time, BLOCK is DODGE held, a
	// jump is a swipe up on the context button, a lock is a tap on the foe)
	void TapSimple(FName Action, float Hold)
	{
		FName Btn = NAME_None;
		if (Action == TEXT("IA_Lock")) { TapFoe(); return; }
		if (Action == TEXT("IA_Pause")) Btn = TEXT("IA_Pause");
		else if (Action == TEXT("IA_Light")) Btn = TEXT("Attack");
		else if (Action == TEXT("IA_Heavy")) { Btn = TEXT("Attack"); Hold = FMath::Max(Hold, 0.35f); }
		else if (Action == TEXT("IA_Roll")) Btn = TEXT("Dodge");
		else if (Action == TEXT("IA_Guard")) { Btn = TEXT("Dodge"); Hold = FMath::Max(Hold, 0.4f); }
		else if (Action == TEXT("IA_Surge")) Btn = TEXT("Fire");
		else if (Action == TEXT("IA_Fury")) Btn = TEXT("Fury");
		// (the bot's E is USE at a prompt the phone calls USE, else PULL, exactly as a player would choose)
		else if (Action == TEXT("IA_Pull") || Action == TEXT("IA_Use") || Action == TEXT("IA_Tether"))
		{
			// (one interact button; it reads USE or PULL by what is in reach, so the bot taps the same disc)
			Btn = TEXT("Pull");
		}
		else if (Action == TEXT("IA_Jump")) Btn = TEXT("Jump");
		const int32 I = W->FindControl(Btn);
		if (I < 0 || W->GetControls()[I].Fill->GetVisibility() == ESlateVisibility::Collapsed) { Note(FString::Printf(TEXT("simple: %s has no visible button"), *Action.ToString())); return; }
		Waiting = Btn.ToString(); Downs.Add(Waiting, 0); TapHold = Hold; TapLeft = Hold; Touch(0, 3, W->ControlCentre(I));
	}
	// a quick swipe up that starts on the context button (pointer 3): always a jump
	void SwipeContext()
	{
		const int32 I = W->FindControl(TEXT("Jump"));
		if (I < 0) return;
		const FVector2D P = W->ControlCentre(I);
		QueueOn(3, { { T, 0, P }, { T + 0.05f, 1, P + FVector2D(0.f, -50.f) }, { T + 0.1f, 1, P + FVector2D(0.f, -110.f) }, { T + 0.3f, 2, P + FVector2D(0.f, -110.f) } });
	}
	// a tap on the nearest foe's screen point (the camera side)
	bool FoeScreen(FVector2D& Out) const
	{
		ALGCharacter* A = Arin();
		APlayerController* PC = W->GetOwningPlayer();
		const ALGEnemy* E = A ? A->NearestFoe(2000.f) : nullptr;
		FVector2D S;
		if (!E || !PC || !PC->ProjectWorldLocationToScreen(E->GetActorLocation() + FVector(0.f, 0.f, 40.f), S, true)) return false;
		Out = S / FMath::Max(0.01f, UWidgetLayoutLibrary::GetViewportScale(W));
		return true;
	}
	void TapFoe()
	{
		FVector2D P;
		if (!FoeScreen(P)) { Note(TEXT("simple: no foe on screen to tap")); return; }
		QueueOn(8, { { T, 0, P }, { T + 0.06f, 2, P } });
	}
	// timed finger events on the camera side (pointer 8)
	struct FQueued { float At; int32 Phase; FVector2D P; int32 Pointer = 8; };
	TArray<FQueued> Queue;
	void QueueOn(int32 Pointer, std::initializer_list<FQueued> Q) { for (FQueued E : Q) { E.Pointer = Pointer; Queue.Add(E); } }
	FVector2D LookPoint() const { return W->GetLastGeometry().GetLocalSize() * FVector2D(0.7f, 0.42f); }
	void DoubleTapLook()
	{
		const FVector2D P = LookPoint();
		Queue.Append({ { T, 0, P }, { T + 0.06f, 2, P }, { T + 0.18f, 0, P }, { T + 0.24f, 2, P } });
	}
	void FlickLook(const FVector2D& Way)
	{
		const FVector2D P = LookPoint() + FVector2D(0.f, 120.f);
		Queue.Append({ { T, 0, P }, { T + 0.04f, 1, P + Way * 60.f }, { T + 0.08f, 1, P + Way * 140.f }, { T + 0.3f, 2, P + Way * 140.f } });
	}
	void TickQueue()
	{
		for (int32 I = 0; I < Queue.Num();)
			if (Queue[I].At <= T) { Touch(Queue[I].Phase, Queue[I].Pointer, Queue[I].P); Queue.RemoveAt(I); }
			else ++I;
	}
	float TapHold = 0.f, TapLeft = -1.f;
	void TickTap(float Dt)
	{
		if (TapLeft < 0.f) return;
		TapLeft -= Dt;
		if (TapLeft >= 0.f) return;
		const int32 I = W->FindControl(FName(*Waiting));
		if (I >= 0) Touch(2, 3, W->ControlCentre(I));
		TapLeft = -1.f;
	}
	void Steer(const FVector& To)
	{
		ALGCharacter* A = Arin();
		const APlayerController* PC = W->GetOwningPlayer();
		if (!A || !PC) return;
		// the stick's direction for a world direction: (right, forward) in the camera's yaw
		const FVector D = (To - A->GetActorLocation()).GetSafeNormal2D();
		const FRotator Yaw(0.f, PC->GetControlRotation().Yaw, 0.f);
		const FVector L = Yaw.UnrotateVector(D);
		const FVector2D Stick(L.Y, L.X);
		const FVector2D Rest = W->StickRestCentre();
		// (a cutscene let every finger go)
		if (bStickDown && W->StickPointer < 0) bStickDown = false;
		if (!bStickDown) { Touch(0, 1, Rest); bStickDown = true; }
		Touch(1, 1, Rest + FVector2D(Stick.X, -Stick.Y) * W->StickRadius() * 0.95f);
	}
	void StopStick()
	{
		if (!bStickDown) return;
		Touch(2, 1, W->StickRestCentre());
		bStickDown = false;
	}
	// a tap on the open menu, Offset from its centre: through Slate when it routes, else into the menu's own handler
	void MenuTap(ULGMenuWidget* M, const FVector2D& Offset)
	{
		if (!M) return;
		if (!bSlate) { M->TouchTap(Offset); ++TapsSent; return; }
		const FGeometry G = M->GetCachedGeometry();
		const FVector2D P = G.GetLocalSize() * 0.5f + Offset;
		Touch(0, 5, P, &G);
		Touch(2, 5, P, &G);
	}
	void CheckLayout(const TCHAR* Tag);
	void Finish();
#if !UE_BUILD_SHIPPING
	// -devSkipProof=hammer|hold|early beside -devTouchBot=<dir>: the awakening scene under a thumb that goes on hammering
	// ATTACK (it must play to its end), or skipped by the hold; then a page that comes by itself under the same thumb
	FString SkipProof;
	float SceneAt = -1.f, HammerAt = 0.f;
	int32 Hammered = 0, BuzzesWere = 0;
	void TickSkipProof(ALGCharacter* A, ALGHUD* H, float Dt);
	void WriteChecks();
#endif
	// round 13
	TArray<FString> Checks;
	void Verdict(const TCHAR* Name, bool bOk, const FString& Found)
	{
		Checks.Add(bOk ? FString::Printf(TEXT("pass %s"), Name) : FString::Printf(TEXT("FAIL %s %s"), Name, *Found.Replace(TEXT("\n"), TEXT(" | "))));
		Note(Checks.Last());
	}
	ULGMenuWidget* Menus() const { ALGHUD* H = Hud(); return H ? H->GetMenus() : nullptr; }
	void TapRow(const TCHAR* StartsWith)
	{
		ULGMenuWidget* M = Menus();
		const int32 Row = M ? M->FindRow(StartsWith) : -1;
		if (Row >= 0) MenuTap(M, M->RowTapPoint(Row));
		else Note(FString::Printf(TEXT("no row '%s' on page %d"), StartsWith, M ? static_cast<int32>(M->GetPage()) : -1));
	}
	void TapOffList() { if (ULGMenuWidget* M = Menus()) MenuTap(M, M->GetCachedGeometry().GetLocalSize() * FVector2D(0.35f, -0.3f)); }
	void TickHeldThroughScene(ALGCharacter* A);
	void TickMenus(ALGCharacter* A);
	// Simple: the spec's r39-* checks (section 9.2) through injected touches on the real layer
	void TickR39(ALGCharacter* A);
	int32 Uses(ALGCharacter* A, int Move) const
	{
		const ULGComboComponent* C = A ? A->GetCombo() : nullptr;
		int32 N = 0;
		if (C) for (const TPair<FString, int32>& It : C->GetUseCounts())
			if (const LGCore::MoveSpec* M = C->GetTable().Find(TCHAR_TO_UTF8(*It.Key))) if (LGCore::Wire::MoveOfInput(M->Input) == Move) N += It.Value;
		return N;
	}
	int32 UseOf(ALGCharacter* A, const TCHAR* Id) const { return A && A->GetCombo() ? A->GetCombo()->GetUseCounts().FindRef(Id) : 0; }
	int32 NoteOf(ALGCharacter* A, const TCHAR* Id) const { return A ? A->GetActionCounts().FindRef(Id) : 0; }
	bool Visible(const TCHAR* Name) const { const int32 I = W->FindControl(Name); return I >= 0 && W->GetControls()[I].Fill->GetVisibility() != ESlateVisibility::Collapsed; }
	void Hold(const TCHAR* Name, float Seconds, int32 Pointer = 3)
	{
		const int32 I = W->FindControl(Name);
		if (I < 0) return;
		const FVector2D P = W->ControlCentre(I);
		QueueOn(Pointer, { { T, 0, P }, { T + Seconds, 2, P } });
	}
	int32 RBefore = 0, RBefore2 = 0;
	ALGEnemy* RFoe = nullptr;
	FString HeldBefore, SaveBefore;
	FVector2D LightBefore = FVector2D::ZeroVector;
	bool bMitSeen = false;
};

void FLGTouchBot::CheckLayout(const TCHAR* Tag)
{
	ALGHUD* H = Hud();
	ULGHudWidget* HW = H ? H->GetWidget() : nullptr;
	if (!HW) return;
	TArray<TPair<FString, FSlateRect>> Rects;
	HW->CollectRects(Rects);
	const FGeometry& G = W->GetLastGeometry();
	const float Scale = G.GetAccumulatedLayoutTransform().GetScale();
	auto Circle = [&](const FString& Name, const FVector2D& LocalC, float LocalR)
	{
		const FVector2D C = G.LocalToAbsolute(LocalC);
		const float R = LocalR * Scale;
		for (const TPair<FString, FSlateRect>& It : Rects)
		{
			const FSlateRect& Rc = It.Value;
			const float Nx = FMath::Clamp(static_cast<float>(C.X), static_cast<float>(Rc.Left), static_cast<float>(Rc.Right));
			const float Ny = FMath::Clamp(static_cast<float>(C.Y), static_cast<float>(Rc.Top), static_cast<float>(Rc.Bottom));
			const float D = FVector2D::Distance(C, FVector2D(Nx, Ny));
			if (D < R)
			{
				TSharedPtr<FJsonObject> O = MakeShared<FJsonObject>();
				O->SetStringField(TEXT("when"), Tag);
				O->SetStringField(TEXT("control"), Name);
				O->SetStringField(TEXT("hud"), It.Key);
				O->SetNumberField(TEXT("depth_px"), R - D);
				Overlaps.Add(MakeShared<FJsonValueObject>(O));
			}
		}
	};
	for (int32 I = 0; I < W->GetControls().Num(); ++I)
	{
		const ULGTouchWidget::FControl& C = W->GetControls()[I];
		if (C.Fill && C.Fill->GetVisibility() != ESlateVisibility::Collapsed) Circle(C.Action.ToString(), W->ControlCentre(I), W->ControlRadius(I));
	}
	Circle(TEXT("Stick"), W->StickRestCentre(), W->StickRadius());
	// (the boss's name on its bar, the subtitle over the boss's name, the objective over a foe's
	// name): HUD against HUD. A frame and the bars inside it, and the stone menu's panel and its rows, are meant to overlap
	auto Nested = [](const FString& A, const FString& B)
	{
		auto Is = [&](const TCHAR* X, const TCHAR* Y) { return (A.StartsWith(X) && B.StartsWith(Y)) || (A.StartsWith(Y) && B.StartsWith(X)); };
		return Is(TEXT("BossFrame"), TEXT("BossBar")) || Is(TEXT("BossFrame"), TEXT("BossTrail")) || Is(TEXT("MenuPanel"), TEXT("Menu")) || Is(TEXT("SapIcon"), TEXT("SapText"));
	};
	for (int32 I = 0; I < Rects.Num(); ++I)
		for (int32 J = I + 1; J < Rects.Num(); ++J)
		{
			if (Nested(Rects[I].Key, Rects[J].Key)) continue;
			const FSlateRect& A = Rects[I].Value;
			const FSlateRect& B = Rects[J].Value;
			const float Ox = FMath::Min(A.Right, B.Right) - FMath::Max(A.Left, B.Left), Oy = FMath::Min(A.Bottom, B.Bottom) - FMath::Max(A.Top, B.Top);
			// (2 px of an outline's edge is not an overlap)
			if (Ox <= 2.f * Scale || Oy <= 2.f * Scale) continue;
			TSharedPtr<FJsonObject> O = MakeShared<FJsonObject>();
			O->SetStringField(TEXT("when"), Tag);
			O->SetStringField(TEXT("control"), FString::Printf(TEXT("hud:%s"), *Rects[I].Key));
			O->SetStringField(TEXT("hud"), Rects[J].Key);
			O->SetNumberField(TEXT("depth_px"), FMath::Min(Ox, Oy));
			Overlaps.Add(MakeShared<FJsonValueObject>(O));
		}
	// the rects themselves, for the record
	TArray<TSharedPtr<FJsonValue>> List;
	for (const TPair<FString, FSlateRect>& It : Rects)
	{
		TSharedPtr<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetStringField(TEXT("hud"), It.Key);
		O->SetStringField(TEXT("rect"), FString::Printf(TEXT("%.0f %.0f %.0f %.0f"), It.Value.Left, It.Value.Top, It.Value.Right, It.Value.Bottom));
		List.Add(MakeShared<FJsonValueObject>(O));
	}
	Report->SetArrayField(FString::Printf(TEXT("hud_rects_%s"), Tag), List);
	Note(FString::Printf(TEXT("layout %s: %d HUD rects checked, %d overlaps so far"), Tag, Rects.Num(), Overlaps.Num()));
}

void FLGTouchBot::Finish()
{
	ALGCharacter* A = Arin();
	Report->SetBoolField(TEXT("slate_routed"), bSlate);
	Report->SetNumberField(TEXT("events_sent"), TapsSent);
	Report->SetNumberField(TEXT("events_seen_by_layer"), W->EventsSeen);
	const FVector2D Sz = W->GetLastGeometry().GetLocalSize();
	Report->SetStringField(TEXT("ui_size"), FString::Printf(TEXT("%.0f x %.0f"), Sz.X, Sz.Y));
	const FVector2D Px = W->GetLastGeometry().GetAbsoluteSize();
	Report->SetStringField(TEXT("pixels"), FString::Printf(TEXT("%.0f x %.0f"), Px.X, Px.Y));
	Report->SetBoolField(TEXT("simple_controls"), W->IsSimpleLayout());
	Report->SetNumberField(TEXT("machine_events"), W->MachineEvents);
	Report->SetNumberField(TEXT("tap_picks"), W->TapPicks);
	Report->SetNumberField(TEXT("pinches"), W->Pinches);
	TSharedPtr<FJsonObject> Presses = MakeShared<FJsonObject>();
	for (const ULGTouchWidget::FControl& C : W->GetControls()) Presses->SetNumberField(C.Action.ToString(), C.Presses);
	Report->SetObjectField(TEXT("button_presses"), Presses);
	if (A)
	{
		TSharedPtr<FJsonObject> Acts = MakeShared<FJsonObject>();
		for (const TPair<FString, int32>& It : A->GetActionCounts()) Acts->SetNumberField(It.Key, It.Value);
		Report->SetObjectField(TEXT("arin_actions"), Acts);
		Report->SetNumberField(TEXT("arin_health"), A->GetHealth() ? A->GetHealth()->GetFraction() : -1.f);
	}
	Report->SetNumberField(TEXT("foe_health_start"), FoeStart);
	Report->SetNumberField(TEXT("foe_health_min"), FoeMin);
	Report->SetNumberField(TEXT("foes_alive_start"), FoesAtStart);
	Report->SetNumberField(TEXT("combo_max"), ComboMax);
	// the gestures and the five-button layout
	{
		const TMap<FString, int32> Acts = A ? A->GetActionCounts() : TMap<FString, int32>();
		Verdict(TEXT("flick-up-jumps"), W->Flicks > 0 && Acts.FindRef(TEXT("jump")) + Acts.FindRef(TEXT("double")) > 0, FString::Printf(TEXT("flicks %d, jumps %d"), W->Flicks, Acts.FindRef(TEXT("jump"))));
		Verdict(TEXT("double-tap-locks"), W->DoubleTaps > 0 && Acts.FindRef(TEXT("lock")) > 0, FString::Printf(TEXT("double taps %d, locks %d"), W->DoubleTaps, Acts.FindRef(TEXT("lock"))));
		Verdict(TEXT("dodge-held-guards"), W->HoldGuards > 0, FString::Printf(TEXT("holds %d"), W->HoldGuards));
		Verdict(TEXT("hits-buzz"), LGTouch::BuzzCount() > 0, FString::Printf(TEXT("buzzes %d"), LGTouch::BuzzCount()));
		Note(FString::Printf(TEXT("lock switches by flick: %d (needs two foes in reach); FIRE held for Fury: %d"), W->Switches, W->HoldFuries));
		int32 Shown = 0;
		float MinGap = 1e9f;
		const TArray<ULGTouchWidget::FControl>& Cs = W->GetControls();
		for (int32 I = 0; I < Cs.Num(); ++I)
		{
			if (Cs[I].Action == TEXT("IA_Pause") || Cs[I].bOptional) continue;
			++Shown;
			for (int32 J = I + 1; J < Cs.Num(); ++J)
				if (Cs[J].Action != TEXT("IA_Pause") && !Cs[J].bOptional)
					MinGap = FMath::Min(MinGap, static_cast<float>(FVector2D::Distance(W->ControlCentre(I), W->ControlCentre(J))) - (Cs[I].Diameter + Cs[J].Diameter) * 0.5f);
		}
		Verdict(TEXT("five-buttons"), Shown == 5, FString::Printf(TEXT("%d shown"), Shown));
		Verdict(TEXT("buttons-apart"), MinGap >= 40.f, FString::Printf(TEXT("closest rims %.0f units apart"), MinGap));
	}
	Report->SetArrayField(TEXT("overlaps"), Overlaps);
	Report->SetArrayField(TEXT("notes"), Notes);
	Report->SetArrayField(TEXT("frames"), Frames);
	FString Out;
	const TSharedRef<TJsonWriter<>> Wr = TJsonWriterFactory<>::Create(&Out);
	FJsonSerializer::Serialize(Report.ToSharedRef(), Wr);
#if !UE_BUILD_SHIPPING // store builds carry no test writers (Tools/shipping_strip_gate.py)
	FFileHelper::SaveStringToFile(Out, *FPaths::Combine(Dir, TEXT("touch-report.json")));
#endif
#if !UE_BUILD_SHIPPING // store builds carry no test writers (Tools/shipping_strip_gate.py)
	FFileHelper::SaveStringToFile(FString::Join(Checks, TEXT("\n")) + TEXT("\n"), *FPaths::Combine(Dir, TEXT("checks.txt")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
#endif
	UE_LOG(LogLastGod, Log, TEXT("TouchBot: done, %d overlaps, report in %s"), Overlaps.Num(), *Dir);
	FGenericPlatformMisc::RequestExit(false);
}

#if !UE_BUILD_SHIPPING
void FLGTouchBot::WriteChecks()
{
	FFileHelper::SaveStringToFile(FString::Join(Checks, TEXT("\n")) + TEXT("\n"), *FPaths::Combine(Dir, TEXT("checks.txt")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	UE_LOG(LogLastGod, Log, TEXT("TouchBot: skip proof done, %d checks"), Checks.Num());
	FGenericPlatformMisc::RequestExit(false);
}

void FLGTouchBot::TickSkipProof(ALGCharacter* A, ALGHUD* H, float Dt)
{
	ALGGameMode* Mode = W->GetWorld()->GetAuthGameMode<ALGGameMode>();
	const ALGChapterDirector* D = Mode ? Mode->GetDirector() : nullptr;
	const int32 Attack = W->FindControl(W->IsSimpleLayout() ? TEXT("Attack") : TEXT("IA_Light"));
	if (!D || Attack < 0) return;
	const bool bHammer = SkipProof == TEXT("hammer");
	const FVector2D Sz = W->GetLastGeometry().GetLocalSize(), Disc = W->ControlCentre(Attack);
	// the thumb: on ATTACK, in the part of the disc that lies in the skip corner
	const FVector2D Thumb(FMath::Max(Disc.X, Sz.X - 400.0), FMath::Max(Disc.Y, Sz.Y - 150.0));
	const LGCore::SkipHold::FMachine& M = A->GetSkipHold();
	auto Next = [&](int32 S) { Step = S; PhaseT = 0.f; };
	auto Hammer = [&]() { if (T < HammerAt) return; HammerAt = T + 0.17f; ++Hammered; QueueOn(4, { { T, 0, Thumb }, { T + 0.07f, 2, Thumb } }); };
	auto At = [&](float S) { return SceneAt >= 0.f && T - SceneAt >= S && T - SceneAt - Dt < S; };
	const float Into = SceneAt < 0.f ? 0.f : T - SceneAt;
	const bool bAwake = D->InCutscene() && D->GetCutName().Contains(TEXT("Awakening"));
	switch (Step)
	{
	case 0:
		if (A->IsCinematic() && D->InCutscene()) { Mode->SkipCinematic(); PhaseT = 0.f; } // (the raid's own scene is not the one tried here)
		Ready = H->IsLoadingGateUp() || !W->IsShowingControls() ? 0.f : Ready + Dt;
		if (Ready > 2.f)
		{
			Note(FString::Printf(TEXT("screen %.0f x %.0f, ATTACK at %.0f,%.0f, %.0f across, its middle %s the skip corner; the thumb at %.0f,%.0f"), Sz.X, Sz.Y, Disc.X, Disc.Y, W->ControlRadius(Attack) * 2.f, W->InSkipCorner(Disc) ? TEXT("in") : TEXT("beside"), Thumb.X, Thumb.Y));
			Next(1);
		}
		break;
	case 1:
		// the fight's last second: hammering, a finger that stays down into the scene, and one more as the scene is beginning
		Hammer();
		if (PhaseT > 0.3f && PhaseT - Dt <= 0.3f) Touch(0, 7, Thumb - FVector2D(60.f, 0.f));
		if (PhaseT > 1.2f) { Touch(0, 6, Thumb - FVector2D(60.f, 0.f)); Mode->OpenCheckpoint(TEXT("awakening")); Next(2); }
		break;
	case 2:
		Hammer();
		if (bAwake) { SceneAt = T; Hammered = 0; Next(3); }
		else if (PhaseT > 20.f) { Verdict(TEXT("scene-starts"), false, D->GetCutName()); WriteChecks(); Next(9); }
		break;
	case 3:
		if (bHammer)
		{
			if (Into < 12.f) Hammer();
			if (At(0.7f)) Shot(TEXT("deaf-second"));
			if (At(2.f)) { Verdict(TEXT("finger-from-the-fight-skips-nothing"), bAwake, D->GetCutName()); Touch(2, 7, Thumb - FVector2D(60.f, 0.f)); Touch(2, 6, Thumb - FVector2D(60.f, 0.f)); }
			if (At(2.5f)) Shot(TEXT("hammered-hint-lit"));
			if (At(12.f)) Verdict(TEXT("hammering-skips-nothing"), bAwake && Hammered > 50, FString::Printf(TEXT("%d taps"), Hammered));
			if (At(16.f)) Shot(TEXT("hint-at-rest"));
			if (!bAwake)
			{
				Note(FString::Printf(TEXT("the scene was over %.1f s in, after %d taps on its start"), Into, Hammered));
				Verdict(TEXT("scene-plays-to-its-end"), Into > 40.f, FString::Printf(TEXT("%.1f s"), Into));
				Next(4);
			}
			break;
		}
		if (At(0.1f)) { Touch(2, 7, Thumb - FVector2D(60.f, 0.f)); Touch(2, 6, Thumb - FVector2D(60.f, 0.f)); }
		if (SkipProof == TEXT("early"))
		{
			// pressed too early and kept down, as a HEAVY begun when the fight ended: nothing, and the hint says to lift; then anew
			if (At(0.4f)) QueueOn(4, { { T, 0, Thumb }, { T + 3.f, 2, Thumb }, { T + 3.4f, 0, Thumb }, { T + 4.6f, 2, Thumb } });
			if (At(3.f)) { Verdict(TEXT("early-press-kept-down-skips-nothing"), bAwake && M.Early() && M.Fill() <= 0.f, FString::Printf(TEXT("fill %.2f"), M.Fill())); Shot(TEXT("early-held")); }
			if (!bAwake || Into > 7.f) { Verdict(TEXT("lifted-and-held-anew-skips"), !bAwake && Into > 4.5f && Into < 4.9f, FString::Printf(TEXT("over at %.2f s, held anew from 3.80"), Into)); Next(4); }
			break;
		}
		if (At(0.4f)) QueueOn(4, { { T, 0, Thumb }, { T + 0.9f, 2, Thumb } });
		if (At(2.1f)) Verdict(TEXT("press-in-the-first-second-skips-nothing"), bAwake && M.Fill() <= 0.f, FString::Printf(TEXT("fill %.2f"), M.Fill()));
		if (At(2.5f)) QueueOn(4, { { T, 0, Thumb }, { T + 0.5f, 2, Thumb } });
		if (At(2.9f)) { Verdict(TEXT("bar-fills"), M.Fill() > 0.3f && M.Fill() < 0.7f, FString::Printf(TEXT("fill %.2f"), M.Fill())); Shot(TEXT("hold-half")); }
		if (At(3.3f)) Verdict(TEXT("let-go-early-empties"), bAwake && M.Fill() <= 0.f, FString::Printf(TEXT("fill %.2f"), M.Fill()));
		if (At(5.5f)) { BuzzesWere = LGTouch::BuzzCount(); QueueOn(4, { { T, 0, Thumb }, { T + 1.0f, 2, Thumb } }); SceneAt = T - 5.5f; }
		if (At(6.1f)) Shot(TEXT("hold-nearly"));
		if (!bAwake)
		{
			Verdict(TEXT("hold-skips"), Into > 6.2f && Into < 6.6f, FString::Printf(TEXT("over at %.2f s, the hold began at 5.50"), Into));
			Verdict(TEXT("hold-buzzes-twice"), LGTouch::BuzzCount() - BuzzesWere == 2, FString::Printf(TEXT("%d"), LGTouch::BuzzCount() - BuzzesWere));
			Next(4);
		}
		else if (Into > 9.f) { Verdict(TEXT("hold-skips"), false, TEXT("still playing")); Next(4); }
		break;
	case 4:
		// a page by itself: "YOU FELL", under the thumb
		if (PhaseT < 2.5f || A->IsCinematic()) { if (PhaseT < 12.f) break; }
		if (ULGMenuWidget* Menu = Menus()) { Menu->OpenPaywallFor(2, FString(), true); SceneAt = T; Next(6); }
		break;
	case 6:
		// first the closing card at a part's end: a tap beside its rows, on Book Two's pictures, leaves nothing
		if (ULGMenuWidget* Menu = Menus())
		{
			const FGeometry G = Menu->GetCachedGeometry();
			const FVector2D P = G.LocalToAbsolute(G.GetLocalSize() * FVector2D(0.85f, 0.5f));
			if (At(0.3f)) Shot(TEXT("offer-coming"));
			for (const float When : { 0.8f, 1.1f, 1.4f })
				if (At(When)) { Menu->TakeWidget()->OnTouchStarted(G, FPointerEvent(0u, 5u, P, P, 1.f, true, false, false)); Menu->TakeWidget()->OnTouchEnded(G, FPointerEvent(0u, 5u, P, P, 1.f, false, false, false)); }
			if (At(1.7f)) Shot(TEXT("offer"));
			if (At(1.9f)) { Verdict(TEXT("tap-beside-the-offer-leaves-nothing"), Menu->IsOpen() && Menu->GetPage() == ELGMenuPage::Paywall, FString::Printf(TEXT("page %d"), static_cast<int32>(Menu->GetPage()))); Menu->Close(); Menu->Open(ELGMenuPage::Fallen); SceneAt = T; Next(5); }
		}
		break;
	case 5:
		if (ULGMenuWidget* Menu = Menus())
		{
			const FGeometry G = Menu->GetCachedGeometry();
			const FVector2D P = G.LocalToAbsolute(G.GetLocalSize() * 0.5f + Menu->RowTapPoint(0)); // ("Retry from last checkpoint")
			auto Finger = [&](bool bDown) { const FPointerEvent Ev(0u, 5u, P, P, 1.f, bDown, false, false); if (bDown) Menu->TakeWidget()->OnTouchStarted(G, Ev); else Menu->TakeWidget()->OnTouchEnded(G, Ev); };
			if (At(0.15f)) { Finger(true); Finger(false); }
			if (At(0.3f)) { Finger(true); Finger(false); Shot(TEXT("page-coming")); }
			if (At(0.45f)) Finger(true); // (down before the page listens, lifted after)
			if (At(0.8f)) Finger(false);
			if (At(0.95f)) { Verdict(TEXT("page-deaf-at-first"), Menu->IsOpen() && Menu->GetPage() == ELGMenuPage::Fallen, FString::Printf(TEXT("page %d"), static_cast<int32>(Menu->GetPage()))); Shot(TEXT("page")); }
			if (At(1.2f)) { Finger(true); Finger(false); }
			if (At(1.6f)) { Verdict(TEXT("page-then-takes-a-tap"), !Menu->IsOpen(), FString::Printf(TEXT("page %d"), static_cast<int32>(Menu->GetPage()))); WriteChecks(); Next(9); }
		}
		break;
	default: break;
	}
}
#endif

void FLGTouchBot::Tick(float Dt)
{
	T += Dt;
	PhaseT += Dt;
	TickTap(Dt);
	TickQueue();
	ALGCharacter* A = Arin();
	ALGHUD* H = Hud();
	if (!A || !H) return;
	auto Next = [&](int32 P) { Phase = P; PhaseT = 0.f; Step = 0; };
#if !UE_BUILD_SHIPPING
	if (!SkipProof.IsEmpty()) { TickSkipProof(A, H, Dt); return; }
#endif
	// a cutscene in the way: the skip corner, by touch and held
	if (Phase < 6 && T > 3.f && A->IsCinematic())
	{
		if (PhaseT > 0.5f && FMath::Fmod(PhaseT, 1.5f) < Dt)
		{
			const FVector2D P = W->GetLastGeometry().GetLocalSize() - FVector2D(140.f, 50.f);
			QueueOn(4, { { T, 0, P }, { T + 1.1f, 2, P } });
			Note(TEXT("cutscene: held the skip corner"));
		}
		return;
	}
	switch (Phase)
	{
	case 0:
		// the world settled: the loading gate down, the layer drawn
		Ready = H->IsLoadingGateUp() || !W->IsShowingControls() ? 0.f : Ready + Dt;
		if (Ready > 2.0f) { Next(1); Note(TEXT("controls up")); }
		break;
	case 1:
		// the HUD at its fullest (every bar, a boss name, a long line, a toast) under the controls: photograph and measure
		if (Step == 0) { H->GetWidget()->SetLayoutProbe(true); Step = 1; PhaseT = 0.f; }
		else if (Step == 1 && PhaseT > 0.4f) { CheckLayout(TEXT("probe")); Shot(TEXT("layout-full-hud")); Step = 2; PhaseT = 0.f; }
		else if (Step == 2 && PhaseT > 0.4f) { H->GetWidget()->SetLayoutProbe(false); Step = 3; PhaseT = 0.f; }
		else if (Step == 3 && PhaseT > 0.5f) { CheckLayout(TEXT("play")); Shot(TEXT("layout-play")); Next(2); }
		break;
	case 2:
	{
		// walk to the nearest foe on the stick, turning the camera with a right-side drag on the way
		if (Step == 0)
		{
			// a right-side finger down: the camera drag (and the first touch: does Slate route it?)
			LookAt = W->GetLastGeometry().GetLocalSize() * FVector2D(0.72f, 0.4f);
			Touch(0, 2, LookAt);
			if (bSlate) Note(TEXT("Slate routed the injected touch to the layer"));
			bLookDown = true;
			Step = 2;
			if (const ULGAttackTokenSubsystem* Foes = W->GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>()) FoesAtStart = Foes->GetAlive().Num();
			YawAtStart = W->GetOwningPlayer() ? W->GetOwningPlayer()->GetControlRotation().Yaw : 0.f;
			break;
		}
		ALGEnemy* Foe = A->NearestFoe(8000.f);
		if (bLookDown)
		{
			LookAt.X += 260.f * Dt;
			Touch(1, 2, LookAt);
			if (PhaseT > 1.0f && Shots < 3) Shot(TEXT("look-drag"));
			if (PhaseT > 1.4f)
			{
				Touch(2, 2, LookAt);
				bLookDown = false;
				const float Yaw = W->GetOwningPlayer() ? W->GetOwningPlayer()->GetControlRotation().Yaw : 0.f;
				Note(FString::Printf(TEXT("camera drag of %.0f UI units turned the view %.1f degrees"), 260.f * 1.4f, FRotator::NormalizeAxis(Yaw - YawAtStart)));
			}
		}
		if (Foe)
		{
			// (at least 2.6 s on the stick: a foe that comes to Arin is circled first)
			const bool bNear = FVector::Dist2D(Foe->GetActorLocation(), A->GetActorLocation()) < 320.f;
			if (bNear && PhaseT < 2.6f)
			{
				const FVector Side = FVector::CrossProduct((Foe->GetActorLocation() - A->GetActorLocation()).GetSafeNormal2D(), FVector::UpVector);
				Steer(A->GetActorLocation() + Side * 300.f);
			}
			else Steer(Foe->GetActorLocation());
			if (PhaseT > 2.0f && Shots < 4) Shot(TEXT("stick-walk"));
			if ((bNear && PhaseT >= 2.6f) || PhaseT > 18.f)
			{
				Note(FString::Printf(TEXT("reached %s at %.0f cm"), *Foe->GetDisplayName().ToString(), FVector::Dist2D(Foe->GetActorLocation(), A->GetActorLocation())));
				FoeStart = Foe->GetHealthFraction();
				FoeMin = FoeStart;
				Next(3);
			}
		}
		else if (PhaseT > 20.f) { Note(TEXT("no foe within 80 m")); StopStick(); Next(4); }
		break;
	}
	case 3:
	{
		// the fight: lock, a light string, a heavy, a dodge, a jump and an air light, use, Fury when it is full
		ALGEnemy* Foe = Cast<ALGEnemy>(A->GetLockTarget());
		if (!Foe) Foe = A->NearestFoe(3000.f);
		if (Foe)
		{
			FoeMin = FMath::Min(FoeMin, Foe->GetHealthFraction());
			if (FVector::Dist2D(Foe->GetActorLocation(), A->GetActorLocation()) > 330.f) Steer(Foe->GetActorLocation());
			else StopStick();
		}
		else StopStick();
		ComboMax = FMath::Max(ComboMax, A->GetCombo()->GetComboCount());
		static const FName Script[] = { TEXT("IA_Lock"), TEXT("IA_Switch"), TEXT("IA_Light"), TEXT("IA_Light"), TEXT("IA_Light"), TEXT("IA_Heavy"), TEXT("IA_Roll"), TEXT("IA_Light"), TEXT("IA_Light"),
			TEXT("IA_Jump"), TEXT("IA_Light"), TEXT("IA_Light"), TEXT("IA_Heavy"), TEXT("IA_Fury"), TEXT("IA_Light"), TEXT("IA_Light"), TEXT("IA_Light"), TEXT("IA_Pull"), TEXT("IA_Heavy") };
		constexpr int32 N = UE_ARRAY_COUNT(Script);
		const float Gap = 0.42f;
		if (TapLeft < 0.f && PhaseT > 0.3f + Step * Gap)
		{
			const FName Act = Script[Step % N];
			if (Act == TEXT("IA_Switch")) { FlickLook(FVector2D(1.f, 0.f)); ++Step; return; }
			Tap(Act, Act == TEXT("IA_Heavy") ? 0.14f : Act == TEXT("IA_Jump") ? 0.18f : 0.08f);
			// (the second lap's lock tap would unlock; skip it)
			if (Step >= N && Act == TEXT("IA_Lock")) Queue.Reset();
			++Step;
		}
		if (FMath::Fmod(PhaseT, 2.6f) < Dt && PhaseT > 1.f) Shot(TEXT("fight"));
		if (PhaseT > 22.f) { StopStick(); Next(4); }
		break;
	}
	case 4:
		// the pause button: the pause menu must open (it is a real menu here: the touch bot is not an automated run)
		if (Step == 0 && PhaseT > 0.6f) { Tap(TEXT("IA_Pause"), 0.08f); Step = 1; PhaseT = 0.f; }
		else if (Step == 1 && PhaseT > 0.8f)
		{
			ULGMenuWidget* M = H->GetMenus();
			Note(FString::Printf(TEXT("pause button: menu %s"), M && M->IsOpen() ? TEXT("open") : TEXT("NOT open")));
			if (M && !M->IsOpen()) M->Open(ELGMenuPage::Pause);
			Shot(TEXT("pause-menu"));
			Step = 2; PhaseT = 0.f;
		}
		else if (Step == 2 && PhaseT > 0.8f)
		{
			// tap "Settings"
			ULGMenuWidget* M = H->GetMenus();
			MenuTap(M, M->RowTapPoint(M->FindRow(TEXT("Settings"))));
			Step = 3; PhaseT = 0.f;
		}
		else if (Step == 3 && PhaseT > 0.8f)
		{
			ULGMenuWidget* M = H->GetMenus();
			Note(FString::Printf(TEXT("tap on Settings: page %d (Settings is %d)"), static_cast<int32>(M->GetPage()), static_cast<int32>(ELGMenuPage::Settings)));
			Shot(TEXT("settings-by-tap"));
			Step = 40; PhaseT = 0.f;
		}
		else if (Step == 40 && PhaseT > 0.5f)
		{
			// a tap outside the list goes back
			ULGMenuWidget* M = H->GetMenus();
			MenuTap(M, M->GetCachedGeometry().GetLocalSize() * FVector2D(0.35f, -0.3f));
			Step = 4; PhaseT = 0.f;
		}
		else if (Step == 4 && PhaseT > 0.8f)
		{
			ULGMenuWidget* M = H->GetMenus();
			Note(FString::Printf(TEXT("tap outside: page %d (Pause is %d)"), static_cast<int32>(M->GetPage()), static_cast<int32>(ELGMenuPage::Pause)));
			MenuTap(M, M->RowTapPoint(0));
			Step = 5; PhaseT = 0.f;
		}
		else if (Step == 5 && PhaseT > 1.0f)
		{
			ULGMenuWidget* M = H->GetMenus();
			Note(FString::Printf(TEXT("tap on Resume: menu %s, game %s"), M->IsOpen() ? TEXT("still open") : TEXT("closed"), UGameplayStatics::IsGamePaused(W) ? TEXT("paused") : TEXT("running")));
			Next(5);
		}
		break;
	case 5:
		// the burned stone's menu: only BUY, LEAVE and the stick show, and none of them may sit on its panel
		if (Step == 0 && PhaseT > 0.5f) { H->OpenMenu(); Step = 1; PhaseT = 0.f; }
		else if (Step == 1 && PhaseT > 0.6f)
		{
			// a tap on the third upgrade picks it
			const FVector2D P = W->GetLastGeometry().GetLocalSize() * 0.5f + H->GetWidget()->MenuRowTapPoint(2);
			Touch(0, 6, P); Touch(2, 6, P);
			Step = 10; PhaseT = 0.f;
		}
		else if (Step == 10 && PhaseT > 0.6f)
		{
			Note(FString::Printf(TEXT("tap on the third upgrade: picked row %d"), H->GetWidget()->GetMenuIndex()));
			CheckLayout(TEXT("stone-menu")); Shot(TEXT("stone-menu"));
			Step = 11; PhaseT = 0.f;
		}
		else if (Step == 11 && PhaseT > 0.5f)
		{
			// a tap off the panel leaves
			const FVector2D P = W->GetLastGeometry().GetLocalSize() * FVector2D(0.5f, 0.92f);
			Touch(0, 6, P); Touch(2, 6, P);
			Step = 2; PhaseT = 0.f;
		}
		else if (Step == 2 && PhaseT > 0.6f)
		{
			Note(FString::Printf(TEXT("tap off the panel: stone menu %s"), H->GetWidget()->IsMenuOpen() ? TEXT("still open") : TEXT("closed")));
			Next(8);
		}
		break;
	case 6:
		if (PhaseT > 0.5f) { Finish(); Next(7); }
		break;
	case 8:
		TickHeldThroughScene(A);
		break;
	case 9:
		TickMenus(A);
		break;
	case 10:
		TickR39(A);
		break;
	default:
		break;
	}
	if (T > 150.f && Phase != 6 && Phase != 7) { Note(FString::Printf(TEXT("time cap in phase %d"), Phase)); Next(6); }
}

// GUARD held and the stick pushed past its ring as a scene starts. The layer lifts every finger then, and
// Arin must count neither as held when the scene ends (he kept guarding and running with no finger down)
void FLGTouchBot::TickHeldThroughScene(ALGCharacter* A)
{
	// the guard is DODGE held
	// (Simple: BLOCK is DODGE held; a pushed stick turns it into a roll, so the guard is held alone)
	const bool bSimple = W->IsSimpleLayout();
	const int32 Guard = W->FindControl(bSimple ? TEXT("Dodge") : TEXT("IA_Roll"));
	if (Step == 0 && PhaseT > 0.5f)
	{
		if (Guard >= 0) Touch(0, 7, W->ControlCentre(Guard));
		const FVector2D Rest = W->StickRestCentre();
		if (!bSimple)
		{
			Touch(0, 1, Rest);
			Touch(1, 1, Rest + FVector2D(0.f, -1.f) * W->StickRadius() * 1.7f);
		}
		Step = 1; PhaseT = 0.f;
	}
	else if (Step == 1 && PhaseT > 0.4f)
	{
		HeldBefore = A->HeldButtons();
		A->SetCinematic(true);
		Step = 2; PhaseT = 0.f;
	}
	else if (Step == 2 && PhaseT > 0.6f)
	{
		A->SetCinematic(false);
		Step = 3; PhaseT = 0.f;
	}
	else if (Step == 3 && PhaseT > 0.4f)
	{
		Verdict(TEXT("held-before-scene"), HeldBefore == (bSimple ? TEXT("guard") : TEXT("guard sprint")), HeldBefore);
		Verdict(TEXT("released-by-scene"), A->HeldButtons().IsEmpty() && !A->IsGuarding(), FString::Printf(TEXT("held '%s' guarding %d"), *A->HeldButtons(), A->IsGuarding() ? 1 : 0));
		// (the fingers are already lifted for the layer; these ends are no-ops there)
		if (Guard >= 0) Touch(2, 7, W->ControlCentre(Guard));
		if (!bSimple) Touch(2, 1, W->StickRestCentre());
		bStickDown = false;
		Phase = 9; PhaseT = 0.f; Step = 0;
	}
}

// the pages a phone player reads, and the title menu's New Game with a save present
void FLGTouchBot::TickMenus(ALGCharacter* A)
{
	ULGMenuWidget* M = Menus();
	ULGSaveSubsystem* S = W->GetGameInstance() ? W->GetGameInstance()->GetSubsystem<ULGSaveSubsystem>() : nullptr;
	if (!M || !S) { Verdict(TEXT("menus"), false, TEXT("no menu widget or save subsystem")); Phase = 6; PhaseT = 0.f; Step = 0; return; }
	if (PhaseT < 0.7f) return;
	PhaseT = 0.f;
	const FString Text = M->IsOpen() ? M->PageText() : FString();
	switch (Step++)
	{
	case 0: M->Open(ELGMenuPage::Pause); break;
	case 1: TapRow(TEXT("Move List")); break;
	case 2:
		if (W->IsSimpleLayout())
			Verdict(TEXT("move-list-phone-words"), M->GetPage() == ELGMenuPage::MoveList && Text.Contains(TEXT("\nATTACK ATTACK "), ESearchCase::CaseSensitive) && Text.Contains(TEXT("hold DODGE, rest on FIRE"), ESearchCase::CaseSensitive)
				&& Text.Contains(TEXT("JUMP: its own button"), ESearchCase::CaseSensitive) && !Text.Contains(TEXT("LIGHT"), ESearchCase::CaseSensitive) && !Text.Contains(TEXT("\nL L "), ESearchCase::CaseSensitive), Text.Left(400));
		else
		Verdict(TEXT("move-list-phone-words"), M->GetPage() == ELGMenuPage::MoveList && Text.Contains(TEXT("\nLIGHT LIGHT "), ESearchCase::CaseSensitive) && Text.Contains(TEXT("hold DODGE + FIRE"), ESearchCase::CaseSensitive)
			&& Text.Contains(TEXT("\nPULL: Tether Pull"), ESearchCase::CaseSensitive) && !Text.Contains(TEXT("\nE: "), ESearchCase::CaseSensitive) && !Text.Contains(TEXT("\nL L "), ESearchCase::CaseSensitive), Text.Left(400));
		Shot(TEXT("move-list"));
		break;
	case 3: TapOffList(); break;
	case 4: TapRow(TEXT("Upgrades")); break;
	case 5:
		Verdict(TEXT("upgrades-phone-words"), M->GetPage() == ELGMenuPage::Upgrades && Text.Contains(TEXT("burned stone (USE)"), ESearchCase::CaseSensitive) && !Text.Contains(TEXT("(E)"), ESearchCase::CaseSensitive), Text.Right(120));
		// the bar's maximum is the progress's (a bound Heartwood segment showed 100 again on a new map)
		if (const ULGProgressSubsystem* P = W->GetWorld()->GetSubsystem<ULGProgressSubsystem>())
			Verdict(TEXT("max-health-matches-progress"), A->GetHealth() && FMath::IsNearlyEqual(A->GetHealth()->GetMaxHealth(), P->MaxHealth()), FString::Printf(TEXT("bar %.0f, progress %.0f"), A->GetHealth() ? A->GetHealth()->GetMaxHealth() : -1.f, P->MaxHealth()));
		break;
	case 6: TapOffList(); break;
	case 7: TapRow(TEXT("Settings")); break;
	case 8: TapRow(TEXT("Licences")); break;
	case 9:
		Verdict(TEXT("licences-page"), M->GetPage() == ELGMenuPage::Licences && Text.Contains(TEXT("third-party notices")) && Text.Contains(TEXT("Unreal")) && Text.Contains(TEXT("Next page   (1 / ")), Text.Left(200));
		Shot(TEXT("licences-1"));
		break;
	case 10: case 12: case 14: case 16:
		// the pages in turn until the MIT notice has been shown (four at the most)
		if (bMitSeen) break;
		if (Text.Contains(TEXT("MIT License")) && Text.Contains(TEXT("KawaiiPhysics")) && Text.Contains(TEXT("Permission is hereby granted"))) { bMitSeen = true; Shot(TEXT("licences-mit")); }
		else TapRow(TEXT("Next page"));
		break;
	case 11: case 13: case 15: break;
	case 17:
		Verdict(TEXT("licences-mit-notice"), bMitSeen, Text.Left(200));
		TapRow(TEXT("Back"));
		break;
	case 18:
		Verdict(TEXT("licences-back"), M->GetPage() == ELGMenuPage::Settings, FString::FromInt(static_cast<int32>(M->GetPage())));
		M->Close();
		break;
	case 19:
		// the title menu's rows over this map (the bot's own save slot holds this run's arrival checkpoint)
		SaveBefore = S->HasSave() ? FString::Printf(TEXT("%d %s"), S->GetSave()->Chapter, *S->GetSave()->Checkpoint) : FString(TEXT("none"));
		M->Open(ELGMenuPage::Main);
		break;
	case 20:
		Verdict(TEXT("title-rows"), S->HasSave() && M->FindRow(TEXT("Continue")) == 0 && M->FindRow(TEXT("New Game")) == 1 && !Text.Contains(TEXT("erases")), Text.Left(200));
		TapRow(TEXT("New Game"));
		break;
	case 21:
	{
		const FString Now = S->HasSave() ? FString::Printf(TEXT("%d %s"), S->GetSave()->Chapter, *S->GetSave()->Checkpoint) : FString(TEXT("none"));
		Verdict(TEXT("new-game-asks-first"), M->IsOpen() && M->GetPage() == ELGMenuPage::Main && Text.Contains(TEXT("New Game  (erases your save: choose again)")) && Now == SaveBefore, Text.Left(200) + TEXT(" save ") + Now);
		Shot(TEXT("new-game-armed"));
		break;
	}
	case 22: TapOffList(); break;
	case 23:
		Verdict(TEXT("new-game-back-disarms"), M->IsOpen() && M->GetPage() == ELGMenuPage::Main && !Text.Contains(TEXT("erases")), Text.Left(200));
		TapRow(TEXT("New Game"));
		break;
	case 24: TapRow(TEXT("Settings")); break;
	case 25: TapOffList(); break;
	case 26:
	{
		const FString Now = S->HasSave() ? FString::Printf(TEXT("%d %s"), S->GetSave()->Chapter, *S->GetSave()->Checkpoint) : FString(TEXT("none"));
		Verdict(TEXT("new-game-other-row-disarms"), M->GetPage() == ELGMenuPage::Main && !Text.Contains(TEXT("erases")) && Now == SaveBefore, Text.Left(200) + TEXT(" save ") + Now);
		M->Close();
		break;
	}
	// the pause menu's Controls page, the button size and the layout editor
	case 27: M->Open(ELGMenuPage::Pause); break;
	case 28: TapRow(TEXT("Controls")); break;
	case 29:
		if (W->IsSimpleLayout())
			Verdict(TEXT("controls-page"), M->GetPage() == ELGMenuPage::Controls && Text.Contains(TEXT("swipe up")) && Text.Contains(TEXT("tap an enemy")) && Text.Contains(TEXT("hold: BLOCK")) && !Text.Contains(TEXT("double tap"))
				&& Text.Contains(TEXT("Hand   <")) && Text.Contains(TEXT("Hold time   <")) && Text.Contains(TEXT("Opacity   <")), Text.Left(600));
		else
		Verdict(TEXT("controls-page"), M->GetPage() == ELGMenuPage::Controls && Text.Contains(TEXT("flick up")) && Text.Contains(TEXT("double tap")) && Text.Contains(TEXT("hold")), Text.Left(400));
		Shot(TEXT("controls-page"));
		break;
	case 30: TapRow(TEXT("Button size")); break; // (the row's left half: one step smaller)
	case 31:
	{
		// (Simple: ATTACK, 200 units at 100%)
		const bool bSimple = W->IsSimpleLayout();
		const int32 Li = W->FindControl(bSimple ? TEXT("Attack") : TEXT("IA_Light"));
		// (under an open menu a Simple disc has no diameter yet, ApplyLayout leaves it to the play tick: the one Place will give it)
		float Dm = Li >= 0 ? W->GetControls()[Li].Diameter : -1.f;
		if (bSimple) for (const LGCore::Controls::Placed& P : LGCore::Controls::Place(1920.f, 1080.f, W->GetLayout(), LGCore::Controls::HudState())) if (P.Id == LGCore::Controls::ETouch::Attack) Dm = P.D;
		Verdict(TEXT("button-size-smaller"), S->GetSettings() && FMath::IsNearlyEqual(S->GetSettings()->ButtonScale, 0.9f, 0.01f) && FMath::IsNearlyEqual(Dm, bSimple ? 180.f : 162.f, 1.f),
			FString::Printf(TEXT("scale %.2f, LIGHT %.0f"), S->GetSettings() ? S->GetSettings()->ButtonScale : -1.f, Dm));
		TapRow(TEXT("Customize controls"));
		break;
	}
	case 32:
	{
		const int32 Li = W->FindControl(W->IsSimpleLayout() ? TEXT("Attack") : TEXT("IA_Light"));
		Verdict(TEXT("layout-editor-opens"), W->IsEditing() && !M->IsOpen() && UGameplayStatics::IsGamePaused(W), FString::Printf(TEXT("editing %d menu %d paused %d"), W->IsEditing() ? 1 : 0, M->IsOpen() ? 1 : 0, UGameplayStatics::IsGamePaused(W) ? 1 : 0));
		LightBefore = W->ControlCentre(Li);
		// (Simple: a move the editor allows: 20 right, 40 up stays 40 units clear of DODGE and the context button)
		const FVector2D Drag = W->IsSimpleLayout() ? FVector2D(20.f, -40.f) : FVector2D(-120.f, -60.f);
		Touch(0, 9, LightBefore);
		Touch(1, 9, LightBefore + Drag * 0.5f);
		Touch(1, 9, LightBefore + Drag);
		Touch(2, 9, LightBefore + Drag);
		Shot(TEXT("layout-editor"));
		break;
	}
	case 33:
	{
		if (W->IsSimpleLayout())
		{
			const auto It = W->GetLayout().Move.find(LGCore::Controls::ETouch::Attack);
			const bool bOk = It != W->GetLayout().Move.end() && FMath::IsNearlyEqual(It->second.first, 20.f, 2.f) && FMath::IsNearlyEqual(It->second.second, -40.f, 2.f) && S->GetSettings() && S->GetSettings()->LayoutText.Contains(TEXT("ATTACK="));
			Verdict(TEXT("layout-drag-saved"), bOk, S->GetSettings() ? S->GetSettings()->LayoutText : FString(TEXT("none")));
			Touch(0, 9, W->DoneCentre());
			Touch(2, 9, W->DoneCentre());
			break;
		}
		const FVector2D* Off = S->GetSettings() ? S->GetSettings()->ButtonOffsets.Find(TEXT("IA_Light")) : nullptr;
		Verdict(TEXT("layout-drag-saved"), Off && Off->Equals(FVector2D(-120.f, -60.f), 2.f), Off ? Off->ToString() : FString(TEXT("none")));
		Touch(0, 9, W->DoneCentre());
		Touch(2, 9, W->DoneCentre());
		break;
	}
	case 34:
	{
		const FVector2D Drag = W->IsSimpleLayout() ? FVector2D(20.f, -40.f) : FVector2D(-120.f, -60.f);
		const FVector2D Moved = W->ControlCentre(W->FindControl(W->IsSimpleLayout() ? TEXT("Attack") : TEXT("IA_Light")));
		// (and the page it was opened from is back)
		Verdict(TEXT("layout-done"), !W->IsEditing() && M->GetPage() == ELGMenuPage::Controls && Moved.Equals(LightBefore + Drag, 2.f), FString::Printf(TEXT("editing %d, LIGHT at %s (was %s)"), W->IsEditing() ? 1 : 0, *Moved.ToString(), *LightBefore.ToString()));
		Shot(TEXT("layout-moved"));
		M->Close();
		M->Open(ELGMenuPage::Pause);
		break;
	}
	case 35: TapRow(TEXT("Controls")); break;
	case 36: TapRow(TEXT("Reset button layout")); break;
	case 37:
		Verdict(TEXT("layout-reset"), S->GetSettings() && S->GetSettings()->ButtonOffsets.Num() == 0 && FMath::IsNearlyEqual(S->GetSettings()->ButtonScale, 1.f), FString::Printf(TEXT("%d moved, scale %.2f"), S->GetSettings() ? S->GetSettings()->ButtonOffsets.Num() : -1, S->GetSettings() ? S->GetSettings()->ButtonScale : -1.f));
		if (W->IsSimpleLayout())
			Verdict(TEXT("r39-editor"), W->GetLayout().Move.empty() && W->GetLayout().Size.empty() && FMath::IsNearlyEqual(W->GetLayout().Scale, 1.f, 0.01f),
				S->GetSettings() ? S->GetSettings()->LayoutText : FString());
		M->Close();
		break;
	default:
		// (Simple: then the r39 checks)
		Phase = W->IsSimpleLayout() ? 10 : 6; PhaseT = 0.f; Step = 0;
		break;
	}
}

// ---------------------------------------------------------------------------------------------------------------------

// Simple: the design notes, one check every ~1.2 s through the real layer (r39-latency needs the
// phones' own clocks and is left to the device run)
void FLGTouchBot::TickR39(ALGCharacter* A)
{
	using LGCore::Guides::EMove;
	if (PhaseT < 1.2f) return;
	PhaseT = 0.f;
	ULGComboComponent* Combo = A->GetCombo();
	ULGSaveSubsystem* S = W->GetGameInstance() ? W->GetGameInstance()->GetSubsystem<ULGSaveSubsystem>() : nullptr;
	switch (Step++)
	{
	case 0:
		// the ember awake, the Fury meter empty: the four buttons
		if (!A->HasFire()) A->UnlockFire();
		if (Combo) Combo->ResetQA();
		StopStick();
		break;
	case 1:
		// (the constant buttons: all seven drawn, FURY dim until full; the Classic layer's LIGHT / HEAVY away)
		Verdict(TEXT("r39-four-buttons"), Visible(TEXT("Attack")) && Visible(TEXT("Dodge")) && Visible(TEXT("Fire")) && Visible(TEXT("Jump")) && Visible(TEXT("Pull")) && Visible(TEXT("Fury")) && !Visible(TEXT("Use")) && Visible(TEXT("IA_Pause")) && !Visible(TEXT("IA_Light")) && !Visible(TEXT("IA_Heavy")),
			FString::Printf(TEXT("A%d D%d F%d J%d P%d noU%d FURY%d pause%d LIGHT%d"), Visible(TEXT("Attack")), Visible(TEXT("Dodge")), Visible(TEXT("Fire")), Visible(TEXT("Jump")), Visible(TEXT("Pull")), !Visible(TEXT("Use")), Visible(TEXT("Fury")), Visible(TEXT("IA_Pause")), Visible(TEXT("IA_Light"))));
		Shot(TEXT("r39-four-buttons"));
		RBefore = Uses(A, static_cast<int>(EMove::Attack));
		Hold(TEXT("Attack"), 0.08f);
		break;
	case 2:
		Verdict(TEXT("r39-tap-light"), Uses(A, static_cast<int>(EMove::Attack)) > RBefore, FString::Printf(TEXT("lights %d -> %d"), RBefore, Uses(A, static_cast<int>(EMove::Attack))));
		break;
	case 3:
		RBefore = Uses(A, static_cast<int>(EMove::Heavy));
		Hold(TEXT("Attack"), 0.35f);
		break;
	case 4:
		Verdict(TEXT("r39-hold-heavy"), Uses(A, static_cast<int>(EMove::Heavy)) > RBefore, FString::Printf(TEXT("350 ms: heavies %d -> %d"), RBefore, Uses(A, static_cast<int>(EMove::Heavy))));
		break;
	case 5:
		RBefore = UseOf(A, TEXT("UD"));
		Hold(TEXT("Attack"), 0.65f);
		break;
	case 6:
		Verdict(TEXT("r39-hold-updraft"), UseOf(A, TEXT("UD")) > RBefore, FString::Printf(TEXT("650 ms: Updraft %d -> %d"), RBefore, UseOf(A, TEXT("UD"))));
		break;
	case 7:
	{
		// BLOCK raised on the touch-down frame; a quick lift that blocked nothing rolls back
		RBefore = NoteOf(A, TEXT("roll")) + NoteOf(A, TEXT("sidestep"));
		const int32 I = W->FindControl(TEXT("Dodge"));
		Touch(0, 3, W->ControlCentre(I));
		Verdict(TEXT("r39-guard-instant"), A->IsGuarding(), FString::Printf(TEXT("guarding on the touch-down frame: %d"), A->IsGuarding() ? 1 : 0));
		QueueOn(3, { { T + 0.08f, 2, W->ControlCentre(I) } });
		break;
	}
	case 8:
		Verdict(TEXT("r39-guard-tap-rolls"), NoteOf(A, TEXT("roll")) + NoteOf(A, TEXT("sidestep")) > RBefore, FString::Printf(TEXT("rolls %d -> %d"), RBefore, NoteOf(A, TEXT("roll")) + NoteOf(A, TEXT("sidestep"))));
		break;
	case 9:
	{
		// the stick pushed, then DODGE: a roll that way
		RBefore = NoteOf(A, TEXT("roll")) + NoteOf(A, TEXT("sidestep"));
		const FVector2D Rest = W->StickRestCentre();
		Touch(0, 1, Rest);
		Touch(1, 1, Rest + FVector2D(1.f, 0.f) * W->StickRadius() * 0.9f);
		bStickDown = true;
		Hold(TEXT("Dodge"), 0.08f);
		break;
	}
	case 10:
		StopStick();
		Verdict(TEXT("r39-roll-stick"), NoteOf(A, TEXT("roll")) + NoteOf(A, TEXT("sidestep")) > RBefore, FString::Printf(TEXT("rolls %d -> %d"), RBefore, NoteOf(A, TEXT("roll")) + NoteOf(A, TEXT("sidestep"))));
		break;
	case 11:
	{
		// blocking, the thumb rests on FIRE 0.15 s: Pyreshard
		RBefore = NoteOf(A, TEXT("power_EP"));
		if (Combo) Combo->ResetQA();
		const FVector2D D = W->ControlCentre(W->FindControl(TEXT("Dodge"))), F = W->ControlCentre(W->FindControl(TEXT("Fire")));
		QueueOn(3, { { T, 0, D }, { T + 0.15f, 1, (D + F) * 0.5f }, { T + 0.2f, 1, F }, { T + 0.4f, 2, F } });
		break;
	}
	case 12:
		Verdict(TEXT("r39-slide-power"), NoteOf(A, TEXT("power_EP")) > RBefore, FString::Printf(TEXT("power_EP %d -> %d"), RBefore, NoteOf(A, TEXT("power_EP"))));
		break;
	case 13:
		// a swipe up on the context button: a jump whatever it reads, never a pull
		RBefore = NoteOf(A, TEXT("jump"));
		RBefore2 = A->GetPullsLanded();
		Note(FString::Printf(TEXT("context button reads %s before the swipe"), *W->GetContextWord()));
		SwipeContext();
		break;
	case 14:
		Verdict(TEXT("r39-swipe-jump"), NoteOf(A, TEXT("jump")) > RBefore && A->GetPullsLanded() == RBefore2, FString::Printf(TEXT("jumps %d -> %d, pulls %d -> %d"), RBefore, NoteOf(A, TEXT("jump")), RBefore2, A->GetPullsLanded()));
		break;
	case 15:
	{
		// the word: PULL with a foe in reach (and the chains), else JUMP; USE needs a prompt (not on this path)
		const bool bFoe = A->HasTethers() && A->NearestFoe(1200.f) != nullptr;
		const FString Word = W->GetContextWord();
		Verdict(TEXT("r39-context-words"), Word == (bFoe ? TEXT("PULL") : TEXT("JUMP")), FString::Printf(TEXT("reads %s, foe in reach %d (the Bellward Seal's USE is checked on the device run)"), *Word, bFoe ? 1 : 0));
		RFoe = A->NearestFoe(2000.f);
		TapFoe();
		break;
	}
	case 16:
		Verdict(TEXT("r39-tap-pick"), RFoe && A->GetLockTarget() == RFoe, FString::Printf(TEXT("foe %s, lock %s"), RFoe ? *RFoe->GetDisplayName().ToString() : TEXT("none"), A->GetLockTarget() ? *A->GetLockTarget()->GetName() : TEXT("none")));
		TapFoe();
		break;
	case 17:
		Verdict(TEXT("r39-tap-again-releases"), !RFoe || A->GetLockTarget() == nullptr, A->GetLockTarget() ? A->GetLockTarget()->GetName() : FString(TEXT("none")));
		// hold ATTACK, then the app goes to the background (the deactivate delegate's handler)
		RBefore = Uses(A, static_cast<int>(EMove::Heavy));
		Touch(0, 3, W->ControlCentre(W->FindControl(TEXT("Attack"))));
		W->CancelFingers();
		break;
	case 18:
		Touch(2, 3, W->ControlCentre(W->FindControl(TEXT("Attack"))));
		Verdict(TEXT("r39-background"), A->HeldButtons().IsEmpty() && Uses(A, static_cast<int>(EMove::Heavy)) == RBefore, FString::Printf(TEXT("held '%s', heavies %d -> %d"), *A->HeldButtons(), RBefore, Uses(A, static_cast<int>(EMove::Heavy))));
		// hold DODGE (BLOCK up), then the screen changes size (the resize path: every finger let go, the layout placed again)
		Touch(0, 3, W->ControlCentre(W->FindControl(TEXT("Dodge"))));
		RBefore = A->IsGuarding() ? 1 : 0;
		W->CancelFingers();
		break;
	case 19:
		Touch(2, 3, W->ControlCentre(W->FindControl(TEXT("Dodge"))));
		Verdict(TEXT("r39-resize"), RBefore == 1 && !A->IsGuarding() && A->HeldButtons().IsEmpty(), FString::Printf(TEXT("guard before %d, after %d (the size change itself is the device run's)"), RBefore, A->IsGuarding() ? 1 : 0));
		// Hand: Left
		if (S && S->GetSettings()) { S->GetSettings()->bMirror = true; W->ApplyLayout(); }
		break;
	case 20:
	{
		const float Wd = W->GetLastGeometry().GetLocalSize().X;
		const float Ax = W->ControlCentre(W->FindControl(TEXT("Attack"))).X;
		const FVector2D P = W->GetLastGeometry().GetLocalSize() * FVector2D(0.8f, 0.72f);
		Touch(0, 1, P);
		Touch(1, 1, P + FVector2D(0.f, -W->StickRadius() * 0.9f));
		const bool bMoves = !A->GetMoveInput().IsNearlyZero(0.05f);
		Touch(2, 1, P + FVector2D(0.f, -W->StickRadius() * 0.9f));
		Verdict(TEXT("r39-mirror"), Ax < 0.25f * Wd && bMoves, FString::Printf(TEXT("ATTACK x %.0f of %.0f, a finger at 0.8 W moved Arin: %d"), Ax, Wd, bMoves ? 1 : 0));
		Shot(TEXT("r39-mirror"));
		if (S && S->GetSettings()) { S->GetSettings()->bMirror = false; W->ApplyLayout(); }
		break;
	}
	case 21:
		// FURY: hidden until full, then it pops up; a tap fires Ash Fury and it hides again
		if (Combo) { Combo->ResetQA(); Combo->AddFury(100.f); }
		break;
	case 22:
		Verdict(TEXT("r39-fury-popup"), Visible(TEXT("Fury")), FString::Printf(TEXT("fury %.0f, FURY shown %d"), Combo ? Combo->GetFury() : -1.f, Visible(TEXT("Fury"))));
		Shot(TEXT("r39-fury"));
		Hold(TEXT("Fury"), 0.08f);
		break;
	case 23:
		Verdict(TEXT("r39-fury-used"), Combo && Combo->IsFuryActive() && !Visible(TEXT("Fury")), FString::Printf(TEXT("active %d, shown %d"), Combo && Combo->IsFuryActive() ? 1 : 0, Visible(TEXT("Fury"))));
		break;
	default:
		Phase = 6; PhaseT = 0.f; Step = 0;
		break;
	}
}

UImage* ULGTouchWidget::MakeDisc(UCanvasPanel* Root, FName Name, float Diameter, bool bRing, const FLinearColor& Color)
{
	UImage* I = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), Name);
	I->SetBrush(DiscBrush(Diameter, bRing, Color));
	if (!bRing) I->SetColorAndOpacity(Color);
	I->SetVisibility(ESlateVisibility::HitTestInvisible);
	UCanvasPanelSlot* S = Root->AddChildToCanvas(I);
	S->SetAlignment(FVector2D(0.5f, 0.5f));
	S->SetSize(FVector2D(Diameter, Diameter));
	return I;
}

TSharedRef<SWidget> ULGTouchWidget::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		RootPanel = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("TouchRoot"));
		WidgetTree->RootWidget = RootPanel;
		RootPanel->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		// (players:  nine buttons close together, "the wrong one fires mid-fight"): five, bigger and
		// 60+ units apart, LIGHT under the thumb's rest and the rest in an arc above and left of it; all clear of the
		// bottom 100 units (the boss bar, the spoken lines, the prompt) and of the combo count at the right edge.
		// Jump, guard, Fury and lock-on are gestures (the header); JUMP is a button only if the player asks for it
		// (the layout itself lives in LGCore::TouchButtons, where the engine-free tests check its spacing)
		struct FDef { FString Action; FString Label; FVector2D Anchor, Offset; float D; bool bOptional, bHammer; };
		TArray<FDef> Defs;
		for (const LGCore::TouchButton& B : LGCore::TouchButtons())
			Defs.Add({ UTF8_TO_TCHAR(B.Action.c_str()), UTF8_TO_TCHAR(B.Label.c_str()), FVector2D(B.AnchorX, B.AnchorY), FVector2D(B.OffsetX, B.OffsetY), B.Diameter, B.bOptional, B.bHammer });
		for (const FDef& D : Defs)
		{
			FControl C;
			C.Action = FName(*D.Action);
			C.Label = D.Label;
			C.Anchor = D.Anchor;
			C.Offset = C.BaseOffset = D.Offset;
			C.Diameter = C.BaseDiameter = D.D;
			C.bOptional = D.bOptional;
			C.bHammer = D.bHammer;
			// (grey buttons wash out on snow): a dark disc a little wider than each button, under it
			C.Shade = MakeDisc(RootPanel, *FString::Printf(TEXT("%sShade"), *D.Action), D.D + 14.f, false, FLinearColor(0.f, 0.f, 0.f, 0.38f));
			C.Fill = MakeDisc(RootPanel, *FString::Printf(TEXT("%sFill"), *D.Action), D.D, false, FillIdle);
			C.Ring = MakeDisc(RootPanel, *FString::Printf(TEXT("%sRing"), *D.Action), D.D, true, RingIdle);
			for (UImage* I : { C.Shade, C.Fill, C.Ring })
				if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(I->Slot)) { S->SetAnchors(FAnchors(D.Anchor.X, D.Anchor.Y)); S->SetPosition(D.Offset); }
			if (!D.Label.IsEmpty())
			{
				UTextBlock* T = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), *FString::Printf(TEXT("%sText"), *D.Action));
				FSlateFontInfo F = T->GetFont();
				F.Size = D.D >= 160.f ? 17 : 14;
				F.LetterSpacing = 140;
				T->SetFont(F);
				T->SetText(FText::FromString(D.Label));
				T->SetColorAndOpacity(FSlateColor(BoneInk));
				T->SetShadowOffset(FVector2D(1.f, 1.f));
				T->SetShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.6f));
				T->SetJustification(ETextJustify::Center);
				T->SetVisibility(ESlateVisibility::HitTestInvisible);
				UCanvasPanelSlot* S = RootPanel->AddChildToCanvas(T);
				S->SetAnchors(FAnchors(D.Anchor.X, D.Anchor.Y));
				S->SetAlignment(FVector2D(0.5f, 0.5f));
				S->SetPosition(D.Offset);
				S->SetAutoSize(true);
				C.Text = T;
			}
			Controls.Add(C);
		}
		// Simple (lg.R39Controls): ATTACK, DODGE, FIRE, the context button and FURY from LGCore::Controls::Layout,
		// placed every frame by Controls::Place (the player's moves, sizes, the mirror, what is taught); pause stays the
		// Classic one above. Each disc: its word, a small second line, ATTACK's sword and the context button's chevron,
		// and a hold ring on ATTACK and FIRE
		auto MakeBar = [this](const FString& Name, float Wd, float Ht, float Angle)
		{
			UImage* I = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), *Name);
			I->SetColorAndOpacity(BoneInk);
			I->SetVisibility(ESlateVisibility::Collapsed);
			I->SetRenderTransformAngle(Angle);
			UCanvasPanelSlot* S = RootPanel->AddChildToCanvas(I);
			S->SetAlignment(FVector2D(0.5f, 0.5f));
			S->SetSize(FVector2D(Wd, Ht));
			return I;
		};
		auto Label = [this](const FString& Name, const FString& Text, int32 FontSize, int32 Spacing)
		{
			UTextBlock* T = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), *Name);
			FSlateFontInfo F = T->GetFont();
			F.Size = FontSize;
			F.LetterSpacing = Spacing;
			T->SetFont(F);
			T->SetText(FText::FromString(Text));
			T->SetColorAndOpacity(FSlateColor(BoneInk));
			T->SetShadowOffset(FVector2D(1.f, 1.f));
			T->SetShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.6f));
			T->SetJustification(ETextJustify::Center);
			T->SetVisibility(ESlateVisibility::Collapsed);
			UCanvasPanelSlot* S = RootPanel->AddChildToCanvas(T);
			S->SetAlignment(FVector2D(0.5f, 0.5f));
			S->SetAutoSize(true);
			return T;
		};
		using LGCore::Controls::ETouch;
		for (const LGCore::Controls::ButtonDef& B : LGCore::Controls::Layout())
		{
			if (B.Id == ETouch::Pause) continue;
			// (the optional HEAVY and BLOCK discs after PAUSE's slot, placed only when turned on in Settings)
			// (JUMP, PULL and USE, constant buttons of their own; CONTEXT is never placed now)
			// (EYE, free look while held; its action IA_FreeLook only lights the disc, the layer turns the camera)
			static const TCHAR* Names[] = { TEXT("Attack"), TEXT("Dodge"), TEXT("Fire"), TEXT("Context"), TEXT("Fury"), TEXT("Pause"), TEXT("Heavy"), TEXT("Block"), TEXT("Jump"), TEXT("Pull"), TEXT("Use"), TEXT("Look"), TEXT("Weapon") };
			static const TCHAR* Words[] = { TEXT("ATTACK"), TEXT("DODGE"), TEXT("FIRE"), TEXT("JUMP"), TEXT("FURY"), TEXT(""), TEXT("HEAVY"), TEXT("BLOCK"), TEXT("JUMP"), TEXT("USE"), TEXT("USE"), TEXT("EYE"), TEXT("HAMMER") };
			// (FURY's second line is the seconds its burn has left, set by TickFuryRing; a space makes the label exist)
			static const TCHAR* Subs[] = { TEXT("hold: HEAVY"), TEXT("hold: BLOCK"), TEXT(""), TEXT(""), TEXT(" "), TEXT(""), TEXT(""), TEXT("tap: on / off"), TEXT(""), TEXT(""), TEXT("talk / open"), TEXT("hold: look"), TEXT("swap") };
			static_assert(UE_ARRAY_COUNT(Names) == static_cast<int32>(ETouch::Count), "a name per Simple button");
			const int32 Id = static_cast<int32>(B.Id);
			FControl C;
			C.Action = Names[Id];
			C.Label = Words[Id];
			C.Simple = Id;
			C.Anchor = FVector2D::ZeroVector;
			C.Diameter = C.BaseDiameter = B.Diameter;
			C.Offset = C.BaseOffset = FVector2D(1920.f + B.OffsetX, 1080.f + B.OffsetY);
			C.Shade = MakeDisc(RootPanel, *FString::Printf(TEXT("S%sShade"), Names[Id]), B.Diameter + 14.f, false, FLinearColor(0.f, 0.f, 0.f, 0.38f));
			C.Fill = MakeDisc(RootPanel, *FString::Printf(TEXT("S%sFill"), Names[Id]), B.Diameter, false, FillIdle);
			C.Ring = MakeDisc(RootPanel, *FString::Printf(TEXT("S%sRing"), Names[Id]), B.Diameter, true, RingIdle);
			if (B.Id == ETouch::Fury)
				for (int32 Di = 0; Di < 20; ++Di)
				{
					UImage* Dot = MakeDisc(RootPanel, *FString::Printf(TEXT("SFuryDot%d"), Di), 9.f, false, FLinearColor(1.f, 0.62f, 0.15f, 1.f));
					Dot->SetVisibility(ESlateVisibility::Collapsed);
					FuryDots.Add(Dot);
				}
			if (B.Id == ETouch::Attack || B.Id == ETouch::Fire) C.HoldRing = MakeDisc(RootPanel, *FString::Printf(TEXT("S%sHold"), Names[Id]), B.Diameter + 18.f, true, RingHot);
			for (UImage* I : { C.Shade, C.Fill, C.Ring, C.HoldRing }) if (I) I->SetVisibility(ESlateVisibility::Collapsed);
			C.Text = Label(FString::Printf(TEXT("S%sText"), Names[Id]), Words[Id], B.Diameter >= 190.f ? 18 : 16, 140);
			if (*Subs[Id]) C.Sub = Label(FString::Printf(TEXT("S%sSub"), Names[Id]), Subs[Id], 13, 60);
			if (B.Id == ETouch::Attack)
			{
				// a sword: blade, guard and grip (never an arrow: that is JUMP's chevron)
				C.Icons = { MakeBar(TEXT("SAttackBlade"), 5.f, 34.f, 0.f), MakeBar(TEXT("SAttackGuard"), 24.f, 5.f, 0.f), MakeBar(TEXT("SAttackGrip"), 4.f, 9.f, 0.f) };
				C.IconAt = { FVector2D(0.f, -58.f), FVector2D(0.f, -39.f), FVector2D(0.f, -32.f) };
			}
			else if (B.Id == ETouch::Pull)
			{
				// the interact button's glyph above its word: a diamond for USE, a hook-and-arrow for PULL (TickSimple sets the angles)
				C.Icons = { MakeBar(TEXT("SInteractA"), 24.f, 5.f, 45.f), MakeBar(TEXT("SInteractB"), 24.f, 5.f, -45.f), MakeBar(TEXT("SInteractC"), 5.f, 5.f, 0.f) };
				C.IconAt = { FVector2D(0.f, -62.f), FVector2D(0.f, -62.f), FVector2D(0.f, -62.f) };
			}
			else if (B.Id == ETouch::Look)
			{
				// an eye: two lids meeting at the corners and the pupil between them
				C.Icons = { MakeBar(TEXT("SEyeTopL"), 22.f, 4.f, -22.f), MakeBar(TEXT("SEyeTopR"), 22.f, 4.f, 22.f), MakeBar(TEXT("SEyeLowL"), 22.f, 4.f, 22.f),
					MakeBar(TEXT("SEyeLowR"), 22.f, 4.f, -22.f), MakeBar(TEXT("SEyePupil"), 9.f, 9.f, 45.f) };
				C.IconAt = { FVector2D(-10.f, -40.f), FVector2D(10.f, -40.f), FVector2D(-10.f, -32.f), FVector2D(10.f, -32.f), FVector2D(0.f, -36.f) };
			}
			else if (B.Id == ETouch::Jump)
			{
				// the chevron above JUMP (its own button; a swipe up on the camera side still jumps too)
				C.Icons = { MakeBar(TEXT("SChevronL"), 26.f, 5.f, -40.f), MakeBar(TEXT("SChevronR"), 26.f, 5.f, 40.f) };
				C.IconAt = { FVector2D(-9.5f, -97.f), FVector2D(9.5f, -97.f) };
			}
			Controls.Add(C);
		}
		// the auto-run toggle beside the stick, the lock above the stick and the lock on ATTACK
		{
			const float TD = LGCore::Auto::ToggleDiameter;
			RunToggleFill = MakeDisc(RootPanel, TEXT("RunToggleFill"), TD, false, FillIdle);
			RunToggleRing = MakeDisc(RootPanel, TEXT("RunToggleRing"), TD, true, RingIdle);
			RunToggleText = Label(TEXT("RunToggleText"), TEXT("RUN"), 15, 100);
			for (UImage* I : { RunToggleFill.Get(), RunToggleRing.Get() }) I->SetVisibility(ESlateVisibility::Collapsed);
			// a padlock from bars: a body and a shackle (two uprights and a top)
			auto Padlock = [&](TArray<TObjectPtr<UImage>>& Out, const TCHAR* Tag)
			{
				Out.Add(MakeBar(FString::Printf(TEXT("%sBody"), Tag), 34.f, 24.f, 0.f));
				Out.Add(MakeBar(FString::Printf(TEXT("%sShackleL"), Tag), 5.f, 15.f, 0.f));
				Out.Add(MakeBar(FString::Printf(TEXT("%sShackleR"), Tag), 5.f, 15.f, 0.f));
				Out.Add(MakeBar(FString::Printf(TEXT("%sShackleTop"), Tag), 22.f, 5.f, 0.f));
			};
			Padlock(RunLockBars, TEXT("RunLock"));
			Padlock(AtkLockBars, TEXT("AtkLock"));
			RunLockText = Label(TEXT("RunLockText"), TEXT("AUTO-RUN"), 15, 120);
			AtkLockRing = MakeDisc(RootPanel, TEXT("AtkLockRing"), 230.f, true, RingHot);
			AtkLockRing->SetVisibility(ESlateVisibility::Collapsed);
		}
		// the practice's ghost thumb, and the editor's size chips (- / +)
		GhostThumb = MakeDisc(RootPanel, TEXT("GhostThumb"), 84.f, false, FLinearColor(0.92f, 0.9f, 0.86f, 0.32f));
		GhostThumb->SetVisibility(ESlateVisibility::Collapsed);
		// a lesson's words over its button
		LessonPlate = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("LessonPlate"));
		LessonPlate->SetColorAndOpacity(FLinearColor(0.01f, 0.01f, 0.012f, 0.72f));
		LessonPlate->SetVisibility(ESlateVisibility::Collapsed);
		if (UCanvasPanelSlot* S = RootPanel->AddChildToCanvas(LessonPlate)) S->SetAlignment(FVector2D(0.5f, 0.5f));
		LessonText = Label(TEXT("LessonText"), TEXT(""), LGCore::LessonWords::FontSize, 0);
#if !UE_BUILD_SHIPPING
		// store media capture: -devShowTouches marks every real press (never built into a store build)
		bShowTouches = FParse::Param(LGLaunch::Line(), TEXT("devShowTouches"));
		if (bShowTouches)
			for (int32 I = 0; I < 6; ++I)
			{
				UImage* R = MakeDisc(RootPanel, *FString::Printf(TEXT("TouchRipple%d"), I), 96.f, false, FLinearColor(1.f, 1.f, 1.f, 0.5f));
				R->SetVisibility(ESlateVisibility::Collapsed);
				Ripples.Add({ R, -9.0 });
			}
#endif
		for (int32 I = 0; I < 2; ++I)
		{
			UImage* D = MakeDisc(RootPanel, *FString::Printf(TEXT("Chip%d"), I), 64.f, false, FillDown);
			D->SetVisibility(ESlateVisibility::Collapsed);
			ChipDiscs.Add(D);
			ChipTexts.Add(Label(FString::Printf(TEXT("ChipText%d"), I), I ? TEXT("+") : TEXT("-"), 22, 0));
		}
		// Customize controls: the size and opacity sliders, and RESET
		for (int32 I = 0; I < 2; ++I)
		{
			UImage* Track = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), *FString::Printf(TEXT("SliderTrack%d"), I));
			Track->SetColorAndOpacity(FLinearColor(0.92f, 0.9f, 0.86f, 0.55f));
			Track->SetVisibility(ESlateVisibility::Collapsed);
			if (UCanvasPanelSlot* S = RootPanel->AddChildToCanvas(Track)) { S->SetAlignment(FVector2D(0.f, 0.5f)); S->SetSize(FVector2D(SliderW, 10.f)); }
			SliderTracks.Add(Track);
			UImage* Knob = MakeDisc(RootPanel, *FString::Printf(TEXT("SliderKnob%d"), I), 52.f, false, FillDown);
			Knob->SetVisibility(ESlateVisibility::Collapsed);
			SliderKnobs.Add(Knob);
			SliderTexts.Add(Label(FString::Printf(TEXT("SliderText%d"), I), TEXT(""), 20, 40));
		}
		ResetFill = MakeDisc(RootPanel, TEXT("ResetFill"), 104.f, false, FillIdle);
		ResetFill->SetVisibility(ESlateVisibility::Collapsed);
		ResetText = Label(TEXT("ResetText"), TEXT("RESET"), 14, 120);
		// the pause glyph: two bone bars
		for (int32 I = 0; I < 2; ++I)
		{
			UImage* Bar = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), *FString::Printf(TEXT("PauseBar%d"), I));
			Bar->SetColorAndOpacity(BoneInk);
			Bar->SetVisibility(ESlateVisibility::HitTestInvisible);
			UCanvasPanelSlot* S = RootPanel->AddChildToCanvas(Bar);
			S->SetAnchors(FAnchors(1.f, 0.f));
			S->SetAlignment(FVector2D(0.5f, 0.5f));
			S->SetPosition(FVector2D(-64.f + (I ? 7.f : -7.f), 64.f));
			S->SetSize(FVector2D(5.f, 22.f));
			(I ? PauseBarR : PauseBarL) = Bar;
		}
		// the layout editor's line and its DONE disc (shown only while editing)
		// 1.0.35: a dark panel behind the editor's line, DONE / RESET and the sliders, so they read over a bright scene
		EditBack = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("EditBack"));
		EditBack->SetColorAndOpacity(FLinearColor(0.02f, 0.018f, 0.016f, 0.62f));
		EditBack->SetVisibility(ESlateVisibility::Collapsed);
		if (UCanvasPanelSlot* S = RootPanel->AddChildToCanvas(EditBack)) { S->SetAnchors(FAnchors(0.5f, 0.f)); S->SetAlignment(FVector2D(0.5f, 0.f)); S->SetPosition(FVector2D(0.f, 26.f)); S->SetSize(FVector2D(1240.f, 380.f)); S->SetZOrder(-10); } // (under everything the editor draws: made after the sliders, it covered them)
		EditBanner = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("EditBanner"));
		{
			FSlateFontInfo F = EditBanner->GetFont();
			F.Size = 18;
			EditBanner->SetFont(F);
			EditBanner->SetText(FText::FromString(TEXT("Drag a button to move it.   Tap DONE when it feels right.")));
			EditBanner->SetColorAndOpacity(FSlateColor(BoneInk));
			EditBanner->SetShadowOffset(FVector2D(1.f, 1.f));
			EditBanner->SetJustification(ETextJustify::Center);
			EditBanner->SetVisibility(ESlateVisibility::Collapsed);
			UCanvasPanelSlot* S = RootPanel->AddChildToCanvas(EditBanner);
			S->SetAnchors(FAnchors(0.5f, 0.f));
			S->SetAlignment(FVector2D(0.5f, 0.5f));
			S->SetPosition(FVector2D(0.f, 64.f));
			S->SetAutoSize(true);
		}
		DoneFill = MakeDisc(RootPanel, TEXT("DoneFill"), 120.f, false, FillIdle);
		DoneRing = MakeDisc(RootPanel, TEXT("DoneRing"), 120.f, true, RingHot);
		for (UImage* I : { DoneFill.Get(), DoneRing.Get() })
			if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(I->Slot)) { S->SetAnchors(FAnchors(0.5f, 0.f)); S->SetPosition(FVector2D(0.f, 150.f)); I->SetVisibility(ESlateVisibility::Collapsed); }
		DoneText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("DoneText"));
		{
			FSlateFontInfo F = DoneText->GetFont();
			F.Size = 16;
			F.LetterSpacing = 140;
			DoneText->SetFont(F);
			DoneText->SetText(FText::FromString(TEXT("DONE")));
			DoneText->SetColorAndOpacity(FSlateColor(BoneInk));
			DoneText->SetVisibility(ESlateVisibility::Collapsed);
			UCanvasPanelSlot* S = RootPanel->AddChildToCanvas(DoneText);
			S->SetAnchors(FAnchors(0.5f, 0.f));
			S->SetAlignment(FVector2D(0.5f, 0.5f));
			S->SetPosition(FVector2D(0.f, 150.f));
			S->SetAutoSize(true);
		}
		// the left thumb's stick: a faint base, its ring, the knob
		StickBase = MakeDisc(RootPanel, TEXT("StickBase"), StickR * 2.f, false, FLinearColor(0.02f, 0.018f, 0.016f, 0.14f));
		StickRing = MakeDisc(RootPanel, TEXT("StickRing"), StickR * 2.f, true, RingIdle);
		StickKnob = MakeDisc(RootPanel, TEXT("StickKnob"), 72.f, false, FLinearColor(0.92f, 0.9f, 0.86f, 0.32f));
		for (UImage* I : { StickBase.Get(), StickRing.Get(), StickKnob.Get() })
			if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(I->Slot)) S->SetAnchors(FAnchors(0.f, 0.f));
		FString BotDir;
		if (FParse::Value(LGLaunch::Line(), TEXT("devTouchBot="), BotDir) && !BotDir.IsEmpty()) Bot = MakeShared<FLGTouchBot>(this, BotDir);
		// the app sent to the background lets every finger go (nothing held on return, nothing new fires)
		DeactivateHandle = FCoreDelegates::ApplicationWillDeactivateDelegate.AddUObject(this, &ULGTouchWidget::OnDeactivate);
	}
	return Super::RebuildWidget();
}

void ULGTouchWidget::NativeDestruct()
{
	if (DeactivateHandle.IsValid()) FCoreDelegates::ApplicationWillDeactivateDelegate.Remove(DeactivateHandle);
	DeactivateHandle.Reset();
	ReleaseAll();
	GTouchPullWord.Reset(); // (a HOOK left lit by a map change names nothing on the next screen)
	Super::NativeDestruct();
}

bool ULGTouchWidget::Rings(const FControl& C) const
{
	using LGCore::Controls::ETouch;
	const FName Lit = LitNow();
	if (Lit.IsNone()) return false;
	if (Lit == C.Action) return true;
	if (C.Simple < 0) return false;
	const auto Is = [&C](ETouch T) { return C.Simple == static_cast<int32>(T); };
	// (DODGE on call lights its own disc)
	if (DodgeLit()) return Is(ETouch::Dodge);
	if (Highlight == TEXT("IA_Pull") || Highlight == TEXT("IA_Use") || Highlight == TEXT("Context") || Highlight == TEXT("Use")) return Is(ETouch::Pull);
	if (Highlight == TEXT("IA_Surge")) return Is(ETouch::Fire);
	// (the Drumback's prompts on the Simple discs: a roll and a guard are DODGE and its hold, a light blow is ATTACK and a
	// heavy one its hold)
	if (Highlight == TEXT("IA_Roll") || Highlight == TEXT("IA_Guard")) return Is(ETouch::Dodge);
	if (Highlight == TEXT("IA_Light") || Highlight == TEXT("IA_Heavy")) return Is(ETouch::Attack);
	// (the hammer's lesson with the hammer put away)
	if (Highlight == TEXT("IA_Swap")) return Is(ETouch::Weapon);
	return false;
}

void ULGTouchWidget::AskDodge()
{
	// (never on the war-beast's back: no ground to roll on, DODGE is the block there, as in StickPushed)
	if (const ALGDrumback* Db = ALGDrumback::Find(GetWorld()); Db && Db->HoldsArin()) return;
	if (LGHelp::DodgeCalls()) DodgeAsk.Now(Now());
}

// the word on the pale light DODGE is asked with is dark: bone white on it could not be read, and it is the word he looks for
static void InkOn(UTextBlock* L, bool bDark)
{
	const FLinearColor Ink = bDark ? FLinearColor(0.01f, 0.02f, 0.03f, 1.f) : BoneInk;
	if (L && L->GetColorAndOpacity().GetSpecifiedColor() != Ink) L->SetColorAndOpacity(FSlateColor(Ink));
}

FLinearColor ULGTouchWidget::LitFill(float Pulse) const
{
	// (DODGE on call is up at once and bright: a blow leaves it half a second, not a slow pulse; and never ATTACK's amber)
	if (DodgeLit()) return FMath::Lerp(FillIdle, FLinearColor(0.35f, 0.75f, 1.f, 1.f), 0.7f + 0.3f * Pulse);
	return FMath::Lerp(FillIdle, HighlightTint.A > 0.f ? HighlightTint : FillDown, 0.35f + 0.5f * Pulse);
}

void ULGTouchWidget::StoneTap(const FVector2D& Offset)
{
	const APlayerController* PC = GetOwningPlayer();
	ALGHUD* Hud = PC ? Cast<ALGHUD>(PC->GetHUD()) : nullptr;
	ULGHudWidget* HW = Hud ? Hud->GetWidget() : nullptr;
	if (!HW || !HW->IsMenuOpen()) return;
	const int32 Row = HW->MenuRowAt(Offset);
	if (Row >= 0)
	{
		if (Row == HW->GetMenuIndex()) HW->MenuBuy();
		else HW->MenuStep(Row - HW->GetMenuIndex());
	}
	else if (!HW->IsInMenuPanel(Offset)) Hud->CloseMenu();
	++StoneTaps;
}

void ULGTouchWidget::SetRing(UImage* Ring, float Diameter, bool bHot, float& AppliedAlpha, bool& bAppliedHot)
{
	// a rounded box's outline does not take the parent's render opacity: the ring's own colour carries the fade
	if (!Ring) return;
	FLinearColor C = bHot ? RingHot : RingIdle;
	C.A *= Opacity;
	if (bHot == bAppliedHot && FMath::Abs(C.A - AppliedAlpha) < 0.01f) return;
	bAppliedHot = bHot;
	AppliedAlpha = C.A;
	Ring->SetBrush(DiscBrush(Diameter, true, C));
}

ALGCharacter* ULGTouchWidget::Arin() const
{
	return Cast<ALGCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
}

int32 ULGTouchWidget::FindControl(FName Action) const
{
	return Controls.IndexOfByPredicate([Action](const FControl& C) { return C.Action == Action; });
}

FVector2D ULGTouchWidget::ControlCentre(int32 Index) const
{
	if (!Controls.IsValidIndex(Index)) return FVector2D::ZeroVector;
	const FControl& C = Controls[Index];
	return C.Anchor * Size + C.Offset;
}

bool ULGTouchWidget::UseButton(FVector2D& Centre, float& Radius) const
{
	const int32 I = FindControl(bSimpleNow ? FName(TEXT("Pull")) : FName(TEXT("IA_Pull")));
	if (!bShown || !Controls.IsValidIndex(I) || !Controls[I].Fill || Controls[I].Fill->GetVisibility() == ESlateVisibility::Collapsed) return false;
	Centre = ControlCentre(I);
	Radius = ControlRadius(I);
	return true;
}

void ULGTouchWidget::PlacedDiscs(std::vector<LGCore::PlayWords::Disc>& Out) const
{
	Out.clear();
	if (Size.X < 100.f) return;
	if (bSimpleNow)
	{
		float Wd = 0.f, Ht = 0.f;
		const FVector2D Off = SafeArea(Wd, Ht);
		LGCore::Controls::HudState All;
		const ALGCharacter* A = Cast<ALGCharacter>(GetOwningPlayerPawn());
		All.bHasHammer = A && A->HasHammer();
		for (const LGCore::Controls::Placed& P : LGCore::Controls::Place(Wd, Ht, Layout, All))
			if (P.Id != LGCore::Controls::ETouch::Pause) Out.push_back({ P.X + static_cast<float>(Off.X), P.Y, P.D * 0.5f });
		return;
	}
	for (int32 I = 0; I < Controls.Num(); ++I)
	{
		const FControl& C = Controls[I];
		if (C.Simple >= 0 || C.Action == TEXT("IA_Pause") || !C.Fill || C.Fill->GetVisibility() == ESlateVisibility::Collapsed) continue;
		const FVector2D At = ControlCentre(I);
		Out.push_back({ static_cast<float>(At.X), static_cast<float>(At.Y), C.Diameter * 0.5f });
	}
}

bool ULGTouchWidget::ClearBesideUse(const FBox2D& Box) const
{
	const int32 Use = FindControl(bSimpleNow ? FName(TEXT("Pull")) : FName(TEXT("IA_Pull")));
	for (int32 I = 0; I < Controls.Num(); ++I)
	{
		if (I == Use || !Controls[I].Fill || Controls[I].Fill->GetVisibility() == ESlateVisibility::Collapsed) continue;
		if (Box.ComputeSquaredDistanceToPoint(ControlCentre(I)) < FMath::Square(static_cast<double>(ControlRadius(I)))) return false;
	}
	return true;
}

FVector2D ULGTouchWidget::StickRestCentre() const
{
	// above the health, stamina and Fury bars (their tops are 111 units up, the power line 104); 1.0.31 Simple, left hand:
	// the stick on the right
	return FVector2D(bSimpleNow && Layout.bMirror ? Size.X - 240.f : 240.f, Size.Y - 270.f);
}

bool ULGTouchWidget::InSkipCorner(const FVector2D& Local) const
{
	// the HUD's skip hint sits in the bottom-right corner of the lower letterbox bar
	// (on a 4:3 tablet the hint stands higher, over the subtitle; the darshan and the mandir keep their own corner)
	const ALGGameMode* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<ALGGameMode>() : nullptr;
	return LGCore::SkipHold::InCorner(static_cast<float>(Local.X), static_cast<float>(Local.Y), static_cast<float>(Size.X), static_cast<float>(Size.Y), Mode && Mode->DarshanHolds());
}

double ULGTouchWidget::Now() const
{
	// real seconds: the holds and taps are timed by the finger, not by the game's clock (hit-stop, slow motion, a pause)
	return FPlatformTime::Seconds();
}

bool ULGTouchWidget::StickPushed() const
{
	// (on the war-beast's back there is no ground to roll on: a thumb still pushing the stick from the run there made
	// HOLD DODGE a roll's tap, so the blow the prompt says to block landed. The stick steers by the move input, not by this)
	if (const ALGDrumback* Db = ALGDrumback::Find(GetWorld()); Db && Db->HoldsArin()) return false;
	return StickPointer >= 0 && FVector2D::Distance(StickKnobAt, StickCentre) > StickR * 0.3f;
}

bool ULGTouchWidget::GuardHeld() const
{
	for (const TPair<int32, FFinger>& It : Fingers)
		if (It.Value.Kind == EFinger::Button && It.Value.bHeld && Controls.IsValidIndex(It.Value.Control) && Controls[It.Value.Control].Action == TEXT("IA_Roll")) return true;
	return false;
}

void ULGTouchWidget::Press(int32 Index, bool bDown)
{
	if (!Controls.IsValidIndex(Index)) return;
	FControl& C = Controls[Index];
	if (ALGCharacter* A = Arin())
	{
		if (bDown) A->BotPress(C.Action);
		else A->BotRelease(C.Action);
	}
}

static bool FuryReadyFor(const ALGCharacter* A)
{
	const ULGComboComponent* Combo = A ? A->GetCombo() : nullptr;
	return Combo && Combo->GetFury() >= 100.f && !Combo->IsFuryActive();
}

void ULGTouchWidget::TickHolds()
{
	ALGCharacter* A = Arin();
	if (!A) return;
	const double T = Now();
	for (TPair<int32, FFinger>& It : Fingers)
	{
		FFinger& F = It.Value;
		if (F.Kind != EFinger::Button || F.bFired || F.bHeld || !Controls.IsValidIndex(F.Control)) continue;
		const FName Act = Controls[F.Control].Action;
		// DODGE held 0.18 s: the guard (and with it LIGHT / HEAVY / FIRE: the ember powers)
		if (Act == TEXT("IA_Roll") && T - F.StartT >= 0.18) { A->BotPress(TEXT("IA_Guard")); F.bHeld = true; ++HoldGuards; }
		// FIRE held 0.3 s with Fury full: Ash Fury
		else if (Act == TEXT("IA_Surge") && T - F.StartT >= 0.3) { A->BotPress(TEXT("IA_Fury")); A->BotRelease(TEXT("IA_Fury")); F.bHeld = true; ++HoldFuries; }
	}
}

void ULGTouchWidget::ReleaseAll()
{
	ALGCharacter* A = Arin();
	// Simple: the machine lets go of what it holds (an undecided ATTACK or FIRE is dropped, not tapped)
	Machine.Cancel(Now());
	PumpMachine();
	if (bGuardLatched && A) A->BotRelease(TEXT("IA_Guard"));
	bGuardLatched = false;
	for (const TPair<int32, FFinger>& It : Fingers)
	{
		const FFinger& F = It.Value;
		if (F.Kind == EFinger::Button && Controls.IsValidIndex(F.Control))
		{
			const FName Act = Controls[F.Control].Action;
			if (Act == TEXT("IA_Roll")) { if (F.bHeld && A) A->BotRelease(TEXT("IA_Guard")); }
			else if (Act != TEXT("IA_Surge")) Press(F.Control, false);
		}
		else if (F.Kind == EFinger::Look && F.bJump && A) A->BotRelease(TEXT("IA_Jump"));
		// a finger in the skip corner lets go of the darshan's skip hold as a lift does (a call or Control Center
		// mid-hold dropped it with the hold still on, and the film skipped itself once play came back)
		else if (F.Kind == EFinger::Skip && A) A->SkipFinger(It.Key, false);
	}
	// an EYE finger let go with the rest (a cutscene cancels free look on Arin's side; anything else eases back)
	if (A && A->IsFreeLookHeld()) A->BotRelease(TEXT("IA_FreeLook"));
	Fingers.Reset();
	PendingLook = FVector2D::ZeroVector;
	if (StickPointer >= 0 || bSprinting) SetStick(FVector2D::ZeroVector, false);
	StickPointer = -1;
	Kept.Drop();
}

bool ULGTouchWidget::InStickSpot(const FVector2D& L) const
{
	if (!bSimpleNow) return L.X < Size.X * 0.45f;
	return LGCore::Controls::InStickZone(static_cast<float>(L.X), static_cast<float>(L.Y), static_cast<float>(Size.X), static_cast<float>(Size.Y), Layout.bMirror);
}

// a floating stick: its centre where the thumb lands, kept off the bars below and the screen's edges
// (Simple: 60 under the zone's edge: the auto-run toggle sits over it)
FVector2D ULGTouchWidget::StickCentreFor(const FVector2D& L) const
{
	const bool bRight = bSimpleNow && Layout.bMirror;
	const float Lo = bRight ? Size.X * 0.55f + StickR * 0.5f : StickR + 30.f;
	const float Hi = bRight ? Size.X - StickR - 30.f : Size.X * 0.45f - StickR * 0.5f;
	return FVector2D(FMath::Clamp(L.X, Lo, FMath::Max(Lo, Hi)), FMath::Clamp(L.Y, Size.Y * 0.38f + (bSimpleNow ? 60.f : 0.f), Size.Y - 120.f - StickR));
}

// the controls are his again: a thumb still on the glass is the stick, pushed as far as it is now
void ULGTouchWidget::GiveStickBack()
{
	const LGCore::Controls::StickKept K = Kept;
	Kept.Drop();
	if (StickPointer >= 0) return; // (another finger has it)
	FFinger F;
	F.Kind = EFinger::Stick;
	F.Last = F.Start = FVector2D(K.X, K.Y);
	F.StartT = Now();
	Fingers.Add(K.Finger, F);
	StickPointer = K.Finger;
	StickCentre = FVector2D(K.CentreX, K.CentreY);
	if (AutoRunM.Running()) AutoRunM.Cancel(LGCore::Auto::ECancel::Stick);
	SetStick(F.Last, true);
	UE_LOG(LogLastGod, Log, TEXT("Touch: the thumb that stayed on the glass has the stick back (pushed %.0f%%)"), StickPushNow * 100.f);
}

bool ULGTouchWidget::BackTakes() const
{
	bool bPlays = StickPointer >= 0 || Kept.Has();
	for (const TPair<int32, FFinger>& It : Fingers) bPlays |= It.Value.Kind == EFinger::Simple || It.Value.Kind == EFinger::Button;
	return LGCore::Controls::BackTakes(bPlays, Now() - ControlLiftedAt);
}

void ULGTouchWidget::ApplyLayout()
{
	const ULGSaveSubsystem* Saves = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULGSaveSubsystem>() : nullptr;
	const ULGSettingsSave* Set = Saves ? Saves->GetSettings() : nullptr;
	ApplySimpleSettings();
	// (read after it. A size this screen can't take has become the nearest that fits, and the Classic buttons were drawn
	// at the one asked for until the next map)
	const float Scale = Set ? FMath::Clamp(Set->ButtonScale, LGCore::Controls::ScaleMin, LGCore::Controls::ScaleMax) : 1.f;
	for (FControl& C : Controls)
	{
		// (the Simple discs are placed every frame by LGCore::Controls::Place)
		if (C.Simple >= 0) { C.RingAlpha = -1.f; C.Diameter = -1.f; continue; }
		// (pause stays where every app keeps it)
		const bool bPause = C.Action == TEXT("IA_Pause");
		C.Diameter = bPause ? C.BaseDiameter : C.BaseDiameter * Scale;
		C.Offset = bPause ? C.BaseOffset : C.BaseOffset * Scale + (Set ? Set->ButtonOffsets.FindRef(C.Action) : FVector2D::ZeroVector);
		// (HAMMER comes to layouts players have already moved: clear of their buttons, unless they placed it themselves)
		if (C.bHammer && !(Set && Set->ButtonOffsets.Contains(C.Action))) C.Offset = HammerSpare(C, Scale, Set);
		if (C.Fill) { C.Fill->SetBrush(DiscBrush(C.Diameter, false, FLinearColor::Transparent)); C.Fill->SetColorAndOpacity(FillIdle); }
		for (UWidget* Wd : { (UWidget*)C.Fill, (UWidget*)C.Ring })
			if (UCanvasPanelSlot* S = Wd ? Cast<UCanvasPanelSlot>(Wd->Slot) : nullptr) { S->SetPosition(C.Offset); S->SetSize(FVector2D(C.Diameter, C.Diameter)); }
		if (C.Shade)
		{
			C.Shade->SetBrush(DiscBrush(C.Diameter + 14.f, false, FLinearColor::Transparent));
			C.Shade->SetColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.38f));
			if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(C.Shade->Slot)) { S->SetPosition(C.Offset); S->SetSize(FVector2D(C.Diameter + 14.f, C.Diameter + 14.f)); }
		}
		if (UCanvasPanelSlot* S = C.Text ? Cast<UCanvasPanelSlot>(C.Text->Slot) : nullptr) S->SetPosition(C.Offset);
		C.RingAlpha = -1.f; // the ring's brush is drawn again at the new size on the next tick
	}
	AppliedScale = Scale;
	bLayoutApplied = true;
}

FVector2D ULGTouchWidget::HammerSpare(const FControl& Hammer, float Scale, const ULGSettingsSave* Set) const
{
	const float W = static_cast<float>(FMath::Max(960.0, Size.X)), H = static_cast<float>(FMath::Max(640.0, Size.Y));
	std::vector<LGCore::TouchDisc> Others;
	for (const FControl& O : Controls)
	{
		if (O.Simple >= 0 || O.bHammer || O.Action == TEXT("IA_Pause")) continue;
		// (JUMP counts while it is off too: turned on later, it is not under HAMMER)
		const FVector2D Off = O.BaseOffset * Scale + (Set ? Set->ButtonOffsets.FindRef(O.Action) : FVector2D::ZeroVector);
		Others.push_back({ static_cast<float>(O.Anchor.X * W + Off.X), static_cast<float>(O.Anchor.Y * H + Off.Y), O.BaseDiameter * Scale });
	}
	for (const LGCore::TouchButton& B : LGCore::TouchButtons())
	{
		if (!B.bHammer) continue;
		float X = 0.f, Y = 0.f;
		LGCore::TouchSpare(B, W, H, Scale, Others, X, Y);
		return FVector2D(X - B.AnchorX * W, Y - B.AnchorY * H);
	}
	return Hammer.BaseOffset * Scale;
}

void ULGTouchWidget::BeginEdit()
{
	ReleaseAll();
	bEditing = true;
	UGameplayStatics::SetGamePaused(this, true);
	// (the gamer pass: the objective, toasts and tips drew over the sliders): the play HUD steps aside while editing
	SetPlayHudShown(false);
	UE_LOG(LogLastGod, Log, TEXT("Touch: layout editor open"));
}

void ULGTouchWidget::EndEdit()
{
	if (!bEditing) return;
	bEditing = false;
	Fingers.Reset();
	PinchFinger = PinchOther = -1;
	if (ULGSaveSubsystem* Saves = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULGSaveSubsystem>() : nullptr) Saves->SaveSettings();
	ApplyLayout();
	const APlayerController* PC = GetOwningPlayer();
	const ALGHUD* Hud = PC ? Cast<ALGHUD>(PC->GetHUD()) : nullptr;
	const ULGMenuWidget* M = Hud ? Hud->GetMenus() : nullptr;
	// (a page opened over the editor keeps the pause, and the play HUD away)
	if (!(M && M->HoldsPause()))
	{
		UGameplayStatics::SetGamePaused(this, false);
		SetPlayHudShown(true);
	}
	UE_LOG(LogLastGod, Log, TEXT("Touch: layout editor closed, layout saved"));
}

void ULGTouchWidget::FinishEdit()
{
	EndEdit();
	const APlayerController* PC = GetOwningPlayer();
	const ALGHUD* Hud = PC ? Cast<ALGHUD>(PC->GetHUD()) : nullptr;
	if (ULGMenuWidget* M = Hud ? Hud->GetMenus() : nullptr) M->BackFromEditor();
}

void ULGTouchWidget::SetStick(const FVector2D& Local, bool bActive)
{
	ALGCharacter* A = Arin();
	if (!bActive)
	{
		StickPushNow = 0.f;
		StickAngleNow = 180.f;
		StickCentre = StickKnobAt = StickRestCentre();
		bStickWasPushed = false;
		if (bSprinting && A) A->BotRelease(TEXT("IA_Sprint"));
		bSprinting = false;
		bMenuFlick = false;
		if (A && !A->IsMenuOpen()) A->BotMove(FVector2D::ZeroVector);
		return;
	}
	const FVector2D D = Local - StickCentre;
	const float Len = D.Size();
	const FVector2D Clamped = Len > StickR ? D / Len * StickR : D;
	StickKnobAt = StickCentre + Clamped;
	// Simple: the stick leaving its centre turns a held BLOCK into a roll that way
	if (bSimpleNow)
	{
		const bool bPushed = StickPushed();
		if (bPushed && !bStickWasPushed) { Machine.StickPushed(Now()); PumpMachine(); }
		bStickWasPushed = bPushed;
	}
	FVector2D V(Clamped.X / StickR, -Clamped.Y / StickR);
	const float Mag = V.Size();
	// how far past its ring and how far off straight up (auto-run's lock reads these)
	StickPushNow = Len / StickR;
	StickAngleNow = FMath::RadiansToDegrees(FMath::Atan2(FMath::Abs(static_cast<float>(Clamped.X)), static_cast<float>(-Clamped.Y)));
	V = Mag < 0.12f ? FVector2D::ZeroVector : V / Mag * FMath::Min(1.f, (Mag - 0.12f) / 0.88f);
	if (!A) return;
	if (A->IsMenuOpen())
	{
		// the burned stone's list: a flick up or down picks the row above or below
		if (!bMenuFlick && FMath::Abs(V.Y) > 0.6f) { bMenuFlick = true; A->BotPress(V.Y > 0.f ? TEXT("IA_TapF") : TEXT("IA_TapB")); }
		else if (FMath::Abs(V.Y) < 0.3f) bMenuFlick = false;
		return;
	}
	// pushed well past the ring: a run (the gamepad's stick click)
	if (!bSprinting && Len > StickR * 1.35f) { bSprinting = true; A->BotPress(TEXT("IA_Sprint")); }
	else if (bSprinting && Len < StickR * 1.15f) { bSprinting = false; A->BotRelease(TEXT("IA_Sprint")); }
	A->BotMove(V);
}

FReply ULGTouchWidget::HandleTouch(int32 Phase, const FGeometry& Geometry, const FPointerEvent& Event)
{
	++EventsSeen;
	if (Phase == 0) ++FingersDown;
	const int32 Id = static_cast<int32>(Event.GetPointerIndex());
	const FVector2D L = Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition());
	ALGCharacter* A = Arin();
	const double T = Now();
	// the thumb that stays on the glass through a scene (LGCore::Controls::StickKept)
	if (Phase == 1) Kept.Moved(Id, static_cast<float>(L.X), static_cast<float>(L.Y));
	else if (Kept.Gone(Id)) ControlLiftedAt = T;
	// the Warden's finisher: a finger that goes down while its prompts are up is the prompt's (a tap, a hold, a
	// drag), never a button; fingers already down keep their buttons until they lift
	if (!bEditing && A && A->GetFinisherFoe() && A->GetFinisherFoe()->InFinisher() && (Phase == 0 || !Fingers.Contains(Id)))
	{
		if (bShowTouches && Phase == 0) Ripple(L);
		A->FinisherTouch(Phase, Id, L);
		return FReply::Handled();
	}
	if (Phase == 0)
	{
		if (bShowTouches) Ripple(L);
		FFinger F;
		F.Last = F.Start = L;
		F.StartT = T;
		if (bEditing)
		{
			// the layout editor: DONE, or a button picked up where the finger holds it (Simple: or the - / + chips
			// of the button picked last, its own size)
			int32 Chip = -1;
			for (int32 I = 0; I < ChipDiscs.Num(); ++I)
				if (ChipDiscs[I] && ChipDiscs[I]->GetVisibility() != ESlateVisibility::Collapsed)
					if (const UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(ChipDiscs[I]->Slot); S && FVector2D::Distance(L, S->GetPosition()) < 44.f) Chip = I;
			// a second finger while one is down: a pinch sizes the button picked last
			int32 Other = -1;
			for (const TPair<int32, FFinger>& It : Fingers) if (It.Key != Id && (It.Value.Kind == EFinger::Edit || It.Value.Kind == EFinger::Ignored)) Other = It.Key;
			// a slider (size / opacity), RESET
			int32 Slider = -1;
			for (int32 I = 0; I < SliderTracks.Num(); ++I)
				if (FMath::Abs(L.Y - SliderY(I)) < 34.f && L.X > SliderX0() - 34.f && L.X < SliderX0() + SliderW + 34.f) Slider = I;
			if (Slider >= 0) { F.Kind = EFinger::Slider; F.Control = Slider; SlideTo(Slider, static_cast<float>(L.X)); }
			else if (FVector2D::Distance(L, ResetCentre()) < 60.f) F.Kind = EFinger::Reset;
			else if (Chip >= 0) { F.Kind = EFinger::Chip; F.Control = Chip; }
			else if (FVector2D::Distance(L, DoneCentre()) < 75.f) F.Kind = EFinger::Done;
			else if (bSimpleNow && Other >= 0 && EditSel >= 0)
			{
				F.Kind = EFinger::Pinch;
				PinchOther = Other;
				PinchFinger = Id;
				PinchStartDist = static_cast<float>(FVector2D::Distance(L, Fingers[Other].Last));
				const auto It = Layout.Size.find(static_cast<LGCore::Controls::ETouch>(EditSel));
				PinchStartSize = It == Layout.Size.end() ? 1.f : It->second;
			}
			else
			{
				for (int32 I = 0; I < Controls.Num(); ++I)
				{
					const FControl& C = Controls[I];
					if (C.Action == TEXT("IA_Pause") || !C.Fill || C.Fill->GetVisibility() == ESlateVisibility::Collapsed) continue;
					if (bSimpleNow && C.Simple >= 0 && FVector2D::Distance(L, ControlCentre(I)) <= C.Diameter * 0.5f + 10.f) { F.Kind = EFinger::Edit; F.Control = I; F.Grab = L - ControlCentre(I); EditSel = C.Simple; break; }
					if (FVector2D::Distance(L, ControlCentre(I)) <= C.Diameter * 0.5f + 10.f) { F.Kind = EFinger::Edit; F.Control = I; F.Grab = L - ControlCentre(I); break; }
				}
				// the stick picked, or empty space: the sliders set every control
				if (F.Kind == EFinger::Ignored) EditSel = FVector2D::Distance(L, StickRestCentre()) <= StickR + 12.f ? SelStick : -1;
			}
		}
		else if (!bShown || !A)
		{
			// a cutscene: only the skip corner answers, held (LGCore/LGSkipHold.h)
			if (A && bWasCine && InSkipCorner(L)) { F.Kind = EFinger::Skip; A->SkipFinger(Id, true); }
			// and a thumb put down on the stick's side meanwhile is the stick once the scene is over
			else if (A && bWasCine && !Kept.Has() && InStickSpot(L))
			{
				const FVector2D C = StickCentreFor(L);
				Kept.Keep(Id, static_cast<float>(C.X), static_cast<float>(C.Y), static_cast<float>(L.X), static_cast<float>(L.Y));
			}
		}
		else if (A->IsMenuOpen() && FVector2D::Distance(L, ControlCentre(FindControl(TEXT("IA_Pause")))) > 50.f)
		{
			// the burned stone's menu: a tap picks an upgrade, a tap on the picked one buys it, off the panel leaves
			F.Kind = EFinger::Stone;
		}
		else if (bSimpleNow)
		{
			// Simple: pause as before; a disc LGCore::Controls::Hit finds goes to the touch machine (what it holds
			// and lets go reaches Arin in PumpMachine); the stick's zone on its side; the rest is the camera
			const int32 Pause = FindControl(TEXT("IA_Pause"));
			const int32 Hit = LGCore::Controls::Hit(Placed, static_cast<float>(L.X), static_cast<float>(L.Y));
			const int32 Btn = Hit >= 0 ? static_cast<int32>(Placed[Hit].Id) : -1;
			if (Pause >= 0 && FVector2D::Distance(L, ControlCentre(Pause)) <= LGCore::Controls::PauseReach(Controls[Pause].Diameter, ScreenHeightDp()))
			{
				F.Kind = EFinger::Button;
				F.Control = Pause;
				++Controls[Pause].Presses;
				A->BotPress(TEXT("IA_Pause"));
			}
			else if (bShown && AutoOn(true) && HudRunTaught(this) && FVector2D::Distance(L, ToggleAt) <= LGCore::Auto::ToggleDiameter * 0.5f + 14.f)
			{
				// the auto-run toggle beside the stick
				F.Kind = EFinger::Ignored;
				AutoRunM.Toggle(true);
				LGTouch::Buzz(this, 25, 0.6f);
			}
			else if (Btn >= 0 && Btn != static_cast<int32>(LGCore::Controls::ETouch::Pause))
			{
				F.Kind = EFinger::Simple;
				F.Btn = Btn;
				F.Control = SimpleIndex(Btn);
				if (Controls.IsValidIndex(F.Control)) ++Controls[F.Control].Presses;
				const ULGSaveSubsystem* Saves = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULGSaveSubsystem>() : nullptr;
				const bool bToggle = Saves && Saves->GetSettings() && Saves->GetSettings()->bGuardToggle;
				if (bToggle && bGuardLatched && Btn == static_cast<int32>(LGCore::Controls::ETouch::Dodge) && !RollsAtOnce())
				{
					// Guard: Toggle: the next centred DODGE tap drops the BLOCK it raised
					A->BotRelease(TEXT("IA_Guard"));
					bGuardLatched = false;
					F.Btn = -1;
				}
				else if (Btn == static_cast<int32>(LGCore::Controls::ETouch::Look))
				{
					// EYE: free look while the finger is down; its drag turns the camera (HandleTouch phase 1)
					A->BotPress(TEXT("IA_FreeLook"));
					++EyePresses;
					LGTouch::Buzz(this, 20, 0.4f);
				}
				else if (Btn == static_cast<int32>(LGCore::Controls::ETouch::Attack) && AutoAtk.On())
				{
					// a tap on ATTACK stops auto-attack (and swings nothing)
					AutoAtk.Stop(LGCore::Auto::ECancel::Gesture);
					// (with a foe held up it hurls him too)
					if (bFoeSeized) Machine.Down(Id, LGCore::Controls::ETouch::Attack, T, StickPushed(), A->HasFire(), CtxLabel.Shown());
					else F.Btn = -1;
				}
				else
				{
					if (Btn == static_cast<int32>(LGCore::Controls::ETouch::Dodge))
					{
						AutoRunM.Cancel(LGCore::Auto::ECancel::Dodge);
						AutoAtk.Stop(LGCore::Auto::ECancel::Dodge);
					}
					else if (Btn == static_cast<int32>(LGCore::Controls::ETouch::Pull) && CtxLabel.Shown() != LGCore::Controls::EContext::Jump) AutoRunM.Cancel(LGCore::Auto::ECancel::Interact);
					Machine.Down(Id, static_cast<LGCore::Controls::ETouch>(Btn), T, RollsAtOnce(), A->HasFire(), CtxLabel.Shown());
				}
				PumpMachine();
			}
			else if (LGCore::Controls::InStickZone(static_cast<float>(L.X), static_cast<float>(L.Y), static_cast<float>(Size.X), static_cast<float>(Size.Y), Layout.bMirror) && StickPointer < 0)
			{
				F.Kind = EFinger::Stick;
				StickPointer = Id;
				StickCentre = StickCentreFor(L);
				if (AutoRunM.Running()) AutoRunM.Cancel(LGCore::Auto::ECancel::Stick);
				SetStick(L, true);
			}
			else F.Kind = EFinger::Look;
		}
		else
		{
			// the nearest button by its own size, up to a quarter past its rim (a thumb that lands just off a
			// button meant that button, not the camera)
			int32 Hit = -1;
			float Best = TNumericLimits<float>::Max();
			for (int32 I = 0; I < Controls.Num(); ++I)
			{
				if (!Controls[I].Fill || Controls[I].Fill->GetVisibility() == ESlateVisibility::Collapsed) continue;
				const float R = Controls[I].Diameter * 0.5f;
				const float N = FVector2D::Distance(L, ControlCentre(I)) / R;
				const float Reach = Controls[I].Action == TEXT("IA_Pause") ? FMath::Max(1.25f + 6.f / R, LGCore::Controls::PauseReach(Controls[I].Diameter, ScreenHeightDp()) / R) : 1.25f + 6.f / R;
				if (N <= Reach && N < Best) { Best = N; Hit = I; }
			}
			if (Hit >= 0)
			{
				F.Kind = EFinger::Button;
				F.Control = Hit;
				FControl& C = Controls[Hit];
				++C.Presses;
				if (C.Action == TEXT("IA_Roll"))
				{
					// with the stick pushed the dodge is wanted now (a direction); from a standstill a tap rolls when the
					// finger lifts and a hold guards
					// (or while DODGE is asked for)
					if (RollsAtOnce()) { A->BotPress(TEXT("IA_Roll")); F.bFired = true; }
				}
				else if (C.Action == TEXT("IA_Surge"))
				{
					// before the ember wakes this is Fury; with the guard held it fires the guard's ember power; with Fury
					// full a hold decides (tap: Ember Surge on lift, hold: Fury); otherwise Ember Surge at once
					if (!A->HasFire()) { A->BotPress(TEXT("IA_Fury")); A->BotRelease(TEXT("IA_Fury")); F.bFired = true; }
					else if (GuardHeld() || !FuryReadyFor(A)) { A->BotPress(TEXT("IA_Surge")); F.bFired = true; }
				}
				else A->BotPress(C.Action);
			}
			else if (L.X < Size.X * 0.45f && StickPointer < 0)
			{
				F.Kind = EFinger::Stick;
				StickPointer = Id;
				StickCentre = StickCentreFor(L);
				SetStick(L, true);
			}
			else F.Kind = EFinger::Look;
		}
		Fingers.Add(Id, F);
		return FReply::Handled().CaptureMouse(TakeWidget());
	}
	FFinger* F = Fingers.Find(Id);
	if (!F) return Phase == 2 ? FReply::Handled().ReleaseMouseCapture() : FReply::Handled();
	if (Phase == 2 && (F->Kind == EFinger::Stick || F->Kind == EFinger::Simple || F->Kind == EFinger::Button)) ControlLiftedAt = T;
	if (Phase == 1)
	{
		F->Travel += FVector2D::Distance(L, F->Last);
		if (F->Kind == EFinger::Stick) SetStick(L, true);
		else if (F->Kind == EFinger::Slider) SlideTo(F->Control, static_cast<float>(L.X));
		else if (F->Kind == EFinger::Simple && F->Btn == static_cast<int32>(LGCore::Controls::ETouch::Look))
		{
			// EYE: the finger holding it is the camera's drag (a full turn and more); Arin keeps his way
			if (A) PendingLook += L - F->Last;
		}
		else if (F->Kind == EFinger::Simple && F->Btn >= 0)
		{
			// a finger sliding over another disc (a guarding DODGE resting on ATTACK or FIRE: the ember powers), and a
			// quick swipe up from the context button: always a jump
			// 1.0.39: a swipe up on ATTACK: the finger stops being a blow (no light, no heavy) and locks auto-attack when it lifts
			if (F->Btn == static_cast<int32>(LGCore::Controls::ETouch::Attack) && !F->bSwiped && AutoOn(false) &&
				LGCore::Auto::IsLockSwipe(static_cast<float>(F->Start.Y - L.Y), static_cast<float>(L.X - F->Start.X), T - F->StartT))
			{
				F->bSwiped = true;
				Machine.Abort(Id, T);
				PumpMachine();
			}
			const int32 Over = LGCore::Controls::Hit(Placed, static_cast<float>(L.X), static_cast<float>(L.Y));
			Machine.Over(Id, Over >= 0 && Placed[Over].Id != LGCore::Controls::ETouch::Pause ? static_cast<int32>(Placed[Over].Id) : -1, T);
			if ((F->Btn == static_cast<int32>(LGCore::Controls::ETouch::Context) || F->Btn == static_cast<int32>(LGCore::Controls::ETouch::Jump)) && !F->bSwiped && F->Start.Y - L.Y > 60.f && T - F->StartT <= 0.25)
			{
				Machine.SwipeUp(Id, T);
				F->bSwiped = true;
				++Flicks;
			}
			PumpMachine();
		}
		else if (bSimpleNow && PinchFinger >= 0 && (Id == PinchFinger || Id == PinchOther))
		{
			// two fingers: the picked button's own size follows their spread (LGCore::Controls::PinchSize; refused
			// sizes that would leave the screen or touch another button keep the last good one)
			F->Last = L;
			const FFinger* P0 = Fingers.Find(PinchFinger);
			const FFinger* P1 = Fingers.Find(PinchOther);
			if (P0 && P1 && EditSel >= 0)
			{
				float Wd = 0.f, Ht = 0.f;
				SafeArea(Wd, Ht);
				const float Want = LGCore::Controls::PinchSize(PinchStartSize, PinchStartDist, static_cast<float>(FVector2D::Distance(P0->Last, P1->Last)));
				const LGCore::Controls::ETouch B = static_cast<LGCore::Controls::ETouch>(EditSel);
				const auto It = Layout.Size.find(B);
				if ((It == Layout.Size.end() ? 1.f : It->second) != Want && LGCore::Controls::TrySize(Layout, B, Want, Wd, Ht)) ++Pinches;
			}
		}
		else if (F->Kind == EFinger::Edit && bSimpleNow && Controls.IsValidIndex(F->Control) && Controls[F->Control].Simple >= 0)
		{
			// the editor (Simple): LGCore::Controls::TryMove keeps it on the screen, out of the bottom 100 units and 40 units
			// clear of every other disc; a refused move leaves the disc where it was
			float Wd = 0.f, Ht = 0.f;
			const FVector2D Off = SafeArea(Wd, Ht);
			const FVector2D Want = L - F->Grab - Off;
			LGCore::Controls::TryMove(Layout, static_cast<LGCore::Controls::ETouch>(Controls[F->Control].Simple), static_cast<float>(Want.X), static_cast<float>(Want.Y), Wd, Ht);
		}
		else if (F->Kind == EFinger::Edit && Controls.IsValidIndex(F->Control))
		{
			FControl& C = Controls[F->Control];
			const float R = C.Diameter * 0.5f;
			const FVector2D Centre(FMath::Clamp(L.X - F->Grab.X, R, Size.X - R), FMath::Clamp(L.Y - F->Grab.Y, R + 90.f, Size.Y - R));
			C.Offset = Centre - C.Anchor * Size;
			for (UWidget* Wd : { (UWidget*)C.Shade, (UWidget*)C.Fill, (UWidget*)C.Ring, (UWidget*)C.Text })
				if (UCanvasPanelSlot* S = Wd ? Cast<UCanvasPanelSlot>(Wd->Slot) : nullptr) S->SetPosition(C.Offset);
		}
		else if (F->Kind == EFinger::Look && A)
		{
			const FVector2D Tot = L - F->Start;
			const double Age = T - F->StartT;
			if (!F->bGesture)
			{
				// a quick flick up: jump (the finger kept down keeps jump held: the glide); the camera's pitch from it is
				// given back
				const LGCore::ELookGesture G = LGCore::LookGesture(Age, Tot.X, Tot.Y, A->GetLockTarget() != nullptr);
				// (on the Simple controls no flick-up jump on the camera side: the drag looks up and down now, and JUMP is its own
				// button; the Classic layer keeps its flick)
				if (!bSimpleNow && G == LGCore::ELookGesture::Jump)
				{
					A->BotPress(TEXT("IA_Jump"));
					F->bJump = F->bGesture = true;
					PendingLook.Y -= Tot.Y;
					++Flicks;
				}
				// a quick sideways flick while locked: the lock moves to the next foe that way
				else if (G == LGCore::ELookGesture::Switch)
				{
					F->bGesture = true;
					if (A->SwitchLock(Tot.X)) ++Switches;
				}
			}
			if (!F->bGesture) PendingLook += L - F->Last;
		}
		F->Last = L;
		return FReply::Handled();
	}
	if (F->Kind == EFinger::Simple && F->Btn == static_cast<int32>(LGCore::Controls::ETouch::Look))
	{
		// EYE let go: the camera eases back behind Arin (ALGCharacter::EndFreeLook)
		if (A) A->BotRelease(TEXT("IA_FreeLook"));
	}
	else if (F->Kind == EFinger::Simple)
	{
		bLiftingDodge = F->Btn == static_cast<int32>(LGCore::Controls::ETouch::Dodge);
		if (F->Btn == static_cast<int32>(LGCore::Controls::ETouch::Attack) && F->bSwiped && AutoOn(false))
		{
			AutoAtk.Lock(true);
			LGTouch::Buzz(this, 45, 0.9f);
		}
		if (F->Btn >= 0) Machine.Up(Id, T);
		PumpMachine();
		bLiftingDodge = false;
	}
	else if (Id == PinchFinger || Id == PinchOther)
	{
		// the pinch ends with either finger: the size is kept (saved with the layout at DONE); the finger left down
		// does not drag the button on afterwards
		SetLayout(Layout, false);
		if (FFinger* Rest = Fingers.Find(Id == PinchFinger ? PinchOther : PinchFinger)) Rest->Kind = EFinger::Ignored;
		PinchFinger = PinchOther = -1;
	}
	else if (F->Kind == EFinger::Reset) ResetLayoutToDefault();
	else if (F->Kind == EFinger::Slider) SetLayout(Layout, false);
	else if (F->Kind == EFinger::Chip)
	{
		// - / +: the picked disc's own size in 10% steps (refused when it would leave the screen or touch another)
		if (EditSel >= 0)
		{
			const LGCore::Controls::ETouch B = static_cast<LGCore::Controls::ETouch>(EditSel);
			const auto It = Layout.Size.find(B);
			const float Cur = It == Layout.Size.end() ? 1.f : It->second;
			float Wd = 0.f, Ht = 0.f;
			SafeArea(Wd, Ht);
			const float Next = FMath::RoundToFloat((Cur + (F->Control ? 0.1f : -0.1f)) * 10.f) / 10.f;
			if (!LGCore::Controls::TrySize(Layout, B, Next, Wd, Ht)) LGTouch::Buzz(this, 20, 0.4f);
			SetLayout(Layout, false);
		}
	}
	else if (F->Kind == EFinger::Edit && bSimpleNow && Controls.IsValidIndex(F->Control) && Controls[F->Control].Simple >= 0) SetLayout(Layout, false);
	else if (F->Kind == EFinger::Button && A && Controls.IsValidIndex(F->Control))
	{
		const FName Act = Controls[F->Control].Action;
		if (Act == TEXT("IA_Roll"))
		{
			if (F->bHeld) A->BotRelease(TEXT("IA_Guard"));
			else if (!F->bFired) A->BotPress(TEXT("IA_Roll"));
		}
		else if (Act == TEXT("IA_Surge"))
		{
			if (!F->bHeld && !F->bFired) A->BotPress(TEXT("IA_Surge"));
		}
		else A->BotRelease(Act);
	}
	else if (F->Kind == EFinger::Stick) { SetStick(L, false); StickPointer = -1; }
	else if (F->Kind == EFinger::Skip && A) A->SkipFinger(Id, false);
	else if (F->Kind == EFinger::Stone) StoneTap(L - Size * 0.5f);
	else if (F->Kind == EFinger::Edit && Controls.IsValidIndex(F->Control))
	{
		// the move is kept as the distance from the button's default place at this size
		FControl& C = Controls[F->Control];
		if (ULGSaveSubsystem* Saves = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULGSaveSubsystem>() : nullptr)
			if (ULGSettingsSave* Set = Saves->GetSettings())
				Set->ButtonOffsets.Add(C.Action, C.Offset - C.BaseOffset * FMath::Clamp(Set->ButtonScale, LGCore::Controls::ScaleMin, LGCore::Controls::ScaleMax));
	}
	else if (F->Kind == EFinger::Done && FVector2D::Distance(L, DoneCentre()) < 90.f) { Fingers.Remove(Id); FinishEdit(); return FReply::Handled().ReleaseMouseCapture(); }
	else if (F->Kind == EFinger::Look && A)
	{
		if (F->bJump) A->BotRelease(TEXT("IA_Jump"));
		// Simple: a tap on a foe picks him (again: back to auto); the double-tap lock is gone (it collided)
		else if (bSimpleNow && !F->bGesture && LGCore::IsTap(T - F->StartT, F->Travel)) TapPick(L);
		else if (!F->bGesture && LGCore::IsTap(T - F->StartT, F->Travel))
		{
			// a tap on the camera side; two within 0.35 s: lock on (or off)
			if (LGCore::IsDoubleTap(T - LastTapT, FVector2D::Distance(L, LastTapAt)))
			{
				A->BotPress(TEXT("IA_Lock"));
				A->BotRelease(TEXT("IA_Lock"));
				++DoubleTaps;
				LastTapT = -9.0;
			}
			else { LastTapT = T; LastTapAt = L; }
		}
	}
	Fingers.Remove(Id);
	return FReply::Handled().ReleaseMouseCapture();
}

// Brask and Arin trade blows on the drake (LGCore/LGDrakeBrawl.h): the hammer is put away and its button does nothing
static bool DrakeExchangeOn(const UWorld* World)
{
	const ALGDrakeFight* Drake = World ? ALGDrakeFight::Get(World) : nullptr;
	return Drake && Drake->Rules().Exchange.Active();
}

void ULGTouchWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	LastGeometry = MyGeometry;
	Size = MyGeometry.GetLocalSize();
	if (Size.X < 10.f) Size = FVector2D(1920.f, 1080.f);
#if PLATFORM_IOS
	KeepSafeEdges();
#endif
	if (!bLayoutApplied) ApplyLayout();
	if (bShowTouches) TickRipples();
	// the scheme (lg.R39Controls and Settings > Controls) switched: every finger let go, the other set shown;
	// the screen changed size or turned (Controls::TouchMachine::Cancel: held actions released, the layout placed again)
	if (LGTouch::IsSimple() != bSimpleNow) { ReleaseAll(); bSimpleNow = LGTouch::IsSimple(); }
	if (LastSize.X > 10.f && !Size.Equals(LastSize, 1.f)) CancelFingers();
	LastSize = Size;
	if (Bot) Bot->Tick(FMath::Min(static_cast<float>(FApp::GetDeltaTime()), 0.1f));
	ALGCharacter* A = Arin();
#if !UE_BUILD_SHIPPING
	PollQA(A);
#endif
	APlayerController* PC = GetOwningPlayer();
	const ALGHUD* Hud = PC ? Cast<ALGHUD>(PC->GetHUD()) : nullptr;
	const bool bMenus = Hud && Hud->GetMenus() && Hud->GetMenus()->IsOpen();
	const bool bGate = Hud && Hud->IsLoadingGateUp();
	const ULGSaveSubsystem* Saves = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULGSaveSubsystem>() : nullptr;
	const ULGSettingsSave* Set = Saves ? Saves->GetSettings() : nullptr;
	const float RealDt = FMath::Min(static_cast<float>(FApp::GetDeltaTime()), 0.1f);
	for (UWidget* Wd : { (UWidget*)EditBanner.Get(), (UWidget*)DoneFill.Get(), (UWidget*)DoneRing.Get(), (UWidget*)DoneText.Get() })
		if (Wd) Wd->SetVisibility(bEditing && !bMenus ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	{
		const ESlateVisibility EV = bEditing && !bMenus ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed;
		for (UImage* I : SliderTracks) if (I) I->SetVisibility(EV);
		for (UImage* I : SliderKnobs) if (I) I->SetVisibility(EV);
		for (UTextBlock* T2 : SliderTexts) if (T2) T2->SetVisibility(EV);
		if (ResetFill) ResetFill->SetVisibility(EV);
		if (EditBack) EditBack->SetVisibility(EV);
		if (ResetText) ResetText->SetVisibility(EV);
	}
	if (bEditing && (bMenus || !A)) EndEdit();
#if !UE_BUILD_SHIPPING
	// (QA only, never in a Shipping build: 'ui 0' takes the whole layer off for clean captures, as a menu does, the poll
	// above still running)
	if (bQAHideTouch)
	{
		if (GetVisibility() != ESlateVisibility::HitTestInvisible) { ReleaseAll(); SetVisibility(ESlateVisibility::HitTestInvisible); }
		RootPanel->SetRenderOpacity(0.f);
		Opacity = 0.f;
		for (FControl& C : Controls) SetRing(C.Ring, C.Diameter, false, C.RingAlpha, C.bRingHot);
		SetRing(StickRing, StickR * 2.f, false, StickRingAlpha, bStickRingHot);
		bShown = false;
		return;
	}
#endif
	if (!A || bMenus || bGate)
	{
		// (a menu takes the taps: any finger still down is let go, so no button stays held under it; the layer stays
		// painted but untouchable and see-through, since a collapsed widget is no longer ticked and could not come back)
		if (GetVisibility() != ESlateVisibility::HitTestInvisible) { ReleaseAll(); SetVisibility(ESlateVisibility::HitTestInvisible); }
		RootPanel->SetRenderOpacity(0.f);
		Opacity = 0.f;
		for (FControl& C : Controls) SetRing(C.Ring, C.Diameter, false, C.RingAlpha, C.bRingHot);
		SetRing(StickRing, StickR * 2.f, false, StickRingAlpha, bStickRingHot);
		bShown = false;
		return;
	}
	if (GetVisibility() != ESlateVisibility::Visible) SetVisibility(ESlateVisibility::Visible);
	if (bEditing)
	{
		// the layout editor: every button the player has, full strength, the stick away
		Opacity = 1.f;
		RootPanel->SetRenderOpacity(1.f);
		bShown = false;
		SayLesson(false); // (Simple: every disc the player can ever have, placed by Controls::Place, and the - / + chips)
		if (bSimpleNow)
		{
			LGCore::Controls::HudState All;
			All.bHasFire = All.bFuryFull = All.bHasHammer = true;
			float Wd = 0.f, Ht = 0.f;
			const FVector2D Off = SafeArea(Wd, Ht);
			Placed = LGCore::Controls::Place(Wd, Ht, Layout, All);
			for (LGCore::Controls::Placed& P : Placed) P.X += static_cast<float>(Off.X);
		}
		for (FControl& C : Controls)
		{
			// (a control half off the screen at the top left of Customize controls): a disc the layout does
			// not place, or places hidden (HEAVY / BLOCK while they are off), is hidden here too; it kept its last slot (0, 0)
			bool bPlaced = !bSimpleNow || C.Simple < 0;
			if (bSimpleNow && C.Simple >= 0)
				for (const LGCore::Controls::Placed& P : Placed) bPlaced = bPlaced || (static_cast<int32>(P.Id) == C.Simple && P.bVisible);
			const bool bHide = !bPlaced || (C.bOptional && !C.bHammer && !(Set && Set->bJumpButton)) || (bSimpleNow ? C.Simple < 0 && C.Action != TEXT("IA_Pause") : C.Simple >= 0);
			const ESlateVisibility V = bHide ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible;
			for (UWidget* Wd : { (UWidget*)C.Shade, (UWidget*)C.Fill, (UWidget*)C.Ring, (UWidget*)C.Text, (UWidget*)C.Sub }) if (Wd && Wd->GetVisibility() != V) Wd->SetVisibility(V);
			for (UImage* I : C.Icons) if (I && I->GetVisibility() != V) I->SetVisibility(V);
			if (C.HoldRing) C.HoldRing->SetVisibility(ESlateVisibility::Collapsed);
			if (bSimpleNow && C.Simple >= 0)
				for (const LGCore::Controls::Placed& P : Placed) if (static_cast<int32>(P.Id) == C.Simple) PositionSimple(C, FVector2D(P.X, P.Y), P.D);
			bool bDrag = false;
			for (const TPair<int32, FFinger>& It : Fingers) bDrag = bDrag || (It.Value.Kind == EFinger::Edit && Controls.IsValidIndex(It.Value.Control) && &Controls[It.Value.Control] == &C);
			C.Fill->SetColorAndOpacity(bDrag ? FillDown : FillIdle);
			SetRing(C.Ring, C.Diameter, true, C.RingAlpha, C.bRingHot);
			// each disc at its own opacity, as it will look in play
			if (bSimpleNow && C.Simple >= 0) ApplyControlAlpha(C, LGCore::Controls::AlphaOf(Layout, static_cast<LGCore::Controls::ETouch>(C.Simple), GlobalAlpha()));
		}
		// the stick at its rest place, at its size and opacity, picked with a tap (it floats in play: no drag)
		ApplyStickSize();
		for (UImage* I : { StickBase.Get(), StickRing.Get() })
			if (I)
			{
				I->SetVisibility(ESlateVisibility::HitTestInvisible);
				if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(I->Slot)) S->SetPosition(StickRestCentre());
				I->SetRenderOpacity(LGCore::Controls::StickAlphaOf(Layout, GlobalAlpha()));
			}
		if (StickKnob) StickKnob->SetVisibility(ESlateVisibility::Collapsed);
		SetRing(StickRing, StickR * 2.f, EditSel == SelStick, StickRingAlpha, bStickRingHot);
		for (int32 I = 0; I < SliderTracks.Num(); ++I)
		{
			const float Y = SliderY(I);
			const float Lo = I == 0 ? LGCore::Controls::ScaleMin : LGCore::Controls::AlphaMin, Hi = I == 0 ? LGCore::Controls::ScaleMax : LGCore::Controls::AlphaMax;
			const float Tn = LGCore::Controls::SliderT(SliderValueNow(I), Lo, Hi);
			if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(SliderTracks[I]->Slot)) S->SetPosition(FVector2D(SliderX0(), Y));
			if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(SliderKnobs[I]->Slot)) S->SetPosition(FVector2D(SliderX0() + Tn * SliderW, Y));
			if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(SliderTexts[I]->Slot)) S->SetPosition(FVector2D(Size.X * 0.5f, Y - 32.f));
			SliderTexts[I]->SetText(FText::FromString(SliderLabel(I)));
		}
		if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(ResetFill->Slot)) S->SetPosition(ResetCentre());
		if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(ResetText->Slot)) S->SetPosition(ResetCentre());
		// the - / + chips over the disc picked last
		const int32 Sel = bSimpleNow ? SimpleIndex(EditSel) : -1;
		for (int32 I = 0; I < ChipDiscs.Num(); ++I)
		{
			const ESlateVisibility V = Sel >= 0 ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed;
			ChipDiscs[I]->SetVisibility(V);
			ChipTexts[I]->SetVisibility(V);
			if (Sel < 0) continue;
			const FVector2D At = ControlCentre(Sel) + FVector2D(I ? 48.f : -48.f, -(Controls[Sel].Diameter * 0.5f + 46.f));
			if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(ChipDiscs[I]->Slot)) S->SetPosition(At);
			if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(ChipTexts[I]->Slot)) S->SetPosition(At);
		}
		if (EditBanner) EditBanner->SetText(FText::FromString(bSimpleNow ? TEXT("Drag a control to move it. Tap one (or the stick), then use the sliders. Tap empty space for all controls.") : TEXT("Drag a button to move it. The sliders set every button. Tap DONE when it feels right.")));
		return;
	}
	for (int32 I = 0; I < ChipDiscs.Num(); ++I) { ChipDiscs[I]->SetVisibility(ESlateVisibility::Collapsed); ChipTexts[I]->SetVisibility(ESlateVisibility::Collapsed); }
	const ALGGameMode* Mode = GetWorld()->GetAuthGameMode<ALGGameMode>();
	// (v3: the buttons step back under the Warden's finisher too; its fingers still reach it, FinisherTouch)
	// (the drake fight's own scenes, its finisher's beats and the ride, are played with the buttons: they stay)
	const bool bCine = (A->IsCinematic() && !LGDrakeYard::Active(GetWorld())) || A->IsFinisherScene() || (Mode && Mode->GetDirector() && Mode->GetDirector()->InCutscene());
	if (bCine && !bWasCine)
	{
		// (the thumb on the stick is let go with the rest, and remembered)
		const int32 Thumb = StickPointer;
		const FFinger* On = Thumb >= 0 ? Fingers.Find(Thumb) : nullptr;
		const bool bOn = On != nullptr;
		const FVector2D C = StickCentre, At = bOn ? On->Last : C;
		ReleaseAll();
		if (bOn) Kept.Keep(Thumb, static_cast<float>(C.X), static_cast<float>(C.Y), static_cast<float>(At.X), static_cast<float>(At.Y));
		// (a scene of the story opens on a cut: no rings over its first picture. They faded over a third of a second)
		if (Mode && Mode->GetDirector() && Mode->GetDirector()->InCutscene()) Opacity = 0.f;
	}
	else if (!bCine && Kept.Has()) GiveStickBack();
	bWasCine = bCine;
	bShown = !bCine;
	// (LGCore/LGSceneLens.h, SK-02): in a boss's signature shot the buttons go at once (they faded over a third of a
	// second, over Arin) and are back as play begins: drawn 0.2 s before it, taking a finger only then
	const float SigLeft = SigShotLeft(GetWorld());
	const bool bSigHides = SigLeft > 0.f && LGCore::SceneLens::SigHidesButtons(SigLeft);
	if (bSigHides) Opacity = 0.f;
	TickHolds();
	// the camera drag eased over ~35 ms (the touch samples come in uneven steps: the view stuttered)
	if (!PendingLook.IsNearlyZero(0.01f))
	{
		const FVector2D Step = PendingLook * (1.f - FMath::Exp(-RealDt * 28.f));
		PendingLook -= Step;
		A->TouchLook(Step * LookScale);
	}
	// under the defeat's fade to black, as the HUD
	float Unfaded = 1.f;
	if (PC && PC->PlayerCameraManager) Unfaded = 1.f - FMath::Clamp(PC->PlayerCameraManager->FadeAmount, 0.f, 1.f);
	// (Settings > Controls > Opacity, 40 .. 100%)
	const float Strength = Set ? FMath::Clamp(bSimpleNow ? Set->ButtonOpacity : Set->ButtonOpacity / 0.85f, LGCore::Controls::AlphaMin, 1.f) : 1.f;
	// (SK-14: a card whose picture fills the screen has no button over it; the fingers work on)
	// (nor the first play's while it gives way to the raid's scene: in the one picture between the two the buttons
	// came up over the village, all the stronger the slower the phone)
	const bool bCard = (Mode && Mode->GetDirector() && Mode->GetDirector()->FullCardUp()) || (Hud && Hud->ShowsWaitStory());
	Opacity = FMath::FInterpTo(Opacity, !bCard && !bSigHides && (bShown || SigLeft > 0.f) ? Unfaded * Strength : 0.f, FMath::Min(InDeltaTime, 0.1f), 10.f);
	RootPanel->SetRenderOpacity(Opacity);

	// the burned stone's menu: the stick picks, LIGHT buys, PULL (or DODGE) leaves; the rest steps aside off its panel
	const bool bStone = A->IsMenuOpen();
	const bool bFuryReady = FuryReadyFor(A);
	// (the prompt read once per tick; TickSimple reads its phone word from the same string)
	PromptNow = Mode ? Mode->GetPrompt().ToString() : FString();
	// (the mandir draws a mark and no words: USE lights as for a "touch" line)
	const bool bPrompt = !PromptNow.IsEmpty() || (Mode && Mode->MandirOffers());
	// part 13: the word of the one button, asked once a frame
	if (const FLGCoast* Coast = FLGCoast::Of(GetWorld()))
	{
		CoastWord = Coast->Word();
		SetPullWord(Coast->WordText());
		const ULGCarry* Cy = ULGCarry::Of(A);
		CoastBars = Cy && Cy->IsCarrying() && LGCore::Carry::RowOf(Cy->Load()).bStripes ? FString::ChrN(Cy->Quarters(), TEXT('|')) : FString();
	}
	const bool bCoastDark = CoastWord == LGCore::Coast::EWord::Dark, bCoastFire = LGWater::FireShines(A);
	const bool bGuarding = GuardHeld();
	const float Pulse = 0.5f + 0.5f * static_cast<float>(FMath::Sin(FPlatformTime::Seconds() * 6.0));
	// a button that goes away under a thumb (Mahadev's court, ULGMandir::TouchShows) lets go of what it held and does nothing
	// more until the thumb lifts: no blow, roll, block or free look is left on. The stick, the camera and USE keep theirs
	bool bLetGo = false;
	for (TPair<int32, FFinger>& It : Fingers)
	{
		FFinger& F = It.Value;
		if ((F.Kind != EFinger::Button && F.Kind != EFinger::Simple) || !Controls.IsValidIndex(F.Control) || ULGMandir::TouchShows(GetWorld(), Controls[F.Control].Action)) continue;
		bLetGo = true;
		if (F.Kind == EFinger::Simple) Machine.Abort(It.Key, Now());
		else if (Controls[F.Control].Action == TEXT("IA_Roll")) { if (F.bHeld) A->BotRelease(TEXT("IA_Guard")); }
		else if (Controls[F.Control].Action != TEXT("IA_Surge")) Press(F.Control, false);
		if (A->IsFreeLookHeld()) A->BotRelease(TEXT("IA_FreeLook"));
		F.Kind = EFinger::Ignored;
	}
	if ((bGuardLatched || Machine.BlockLatched() || AutoAtk.On()) && !ULGMandir::TouchShows(GetWorld(), TEXT("IA_Guard")))
	{
		// (a BLOCK or an auto-attack left on by a tap: its button is away too)
		if (Machine.BlockLatched()) Machine.Cancel(Now());
		if (bGuardLatched) A->BotRelease(TEXT("IA_Guard"));
		bGuardLatched = false;
		AutoAtk.Stop(LGCore::Auto::ECancel::Gesture);
		bLetGo = true;
	}
	if (bLetGo) PumpMachine();
	TSet<int32> Held;
	for (const TPair<int32, FFinger>& It : Fingers) if (It.Value.Kind == EFinger::Button) Held.Add(It.Value.Control);
	for (int32 Ci = 0; Ci < Controls.Num(); ++Ci)
	{
		FControl& C = Controls[Ci];
		// (the Simple discs are TickSimple's)
		if (C.Simple >= 0) continue;
		const bool bDown = Held.Contains(Ci) || ActionShown(A, C.Action);
		if (ShownLast.Num() < Controls.Num()) ShownLast.SetNumZeroed(Controls.Num());
		if (bShowTouches && bDown && !ShownLast[Ci] && !Held.Contains(Ci)) Ripple(ControlCentre(Ci));
		ShownLast[Ci] = bDown;
		// (the burned stone's menu is played by tapping its own rows: only pause stays, off its panel at any aspect)
		const bool bStoneKeep = C.Action == TEXT("IA_Pause");
		// (HAMMER is there from the day the hammer is his, as the Simple layout's disc is)
		const bool bOptionalAway = C.bHammer ? !LGCore::Controls::HammerShown(A->HasHammer(), DrakeExchangeOn(GetWorld())) : C.bOptional && !(Set && Set->bJumpButton);
		const bool bHide = (bStone && !bStoneKeep) || bOptionalAway || (bSimpleNow && C.Action != TEXT("IA_Pause")) || !ULGMandir::TouchShows(GetWorld(), C.Action);
		// and in the ride on the drake, which takes the stick, FIRE and PAUSE alone (LGCore/LGRideButtons.h). Asked every
		// frame, nothing is switched off: the button is back the moment the ride is over or the fight is gone
		const bool bRideAway = !ALGDrakeFight::RideShowsButton(GetWorld(), C.Action);
		const ESlateVisibility V = bHide || bRideAway ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible;
		for (UWidget* Wd : { (UWidget*)C.Shade, (UWidget*)C.Fill, (UWidget*)C.Ring, (UWidget*)C.Text }) if (Wd && Wd->GetVisibility() != V) Wd->SetVisibility(V);
		const bool bTaught = LitNow() == C.Action;
		const bool bHot = (C.Action == TEXT("IA_Surge") && bFuryReady) || (C.Action == TEXT("IA_Pull") && (bPrompt || bStone || (ALGPuzzleActor::FindUsable(A) != nullptr && !bCoastDark) || (CoastWord != LGCore::Coast::EWord::Own && !bCoastDark))) || (C.Action == TEXT("IA_Surge") && bCoastFire) || (bTaught && Pulse > 0.4f && !DodgeLit());
		FLinearColor Fill = bDown ? FillDown : FillIdle;
		if (C.Action == TEXT("IA_Surge") && bFuryReady && !bDown) Fill = FMath::Lerp(FillIdle, FillEmber, 0.6f + 0.4f * Pulse);
		if (!bDown && ((C.Action == TEXT("IA_Surge") && bCoastFire) || (C.Action == TEXT("IA_Pull") && CoastShines()))) Fill = CoastFill(Pulse);
		if (bTaught && !bDown) Fill = LitFill(Pulse);
		C.Fill->SetColorAndOpacity(Fill);
		InkOn(C.Text, bTaught && !bDown && DodgeLit());
		SetRing(C.Ring, C.Diameter, bHot, C.RingAlpha, C.bRingHot);
		if (C.Text)
		{
			FString Label = C.Label;
			// (the word the prompt over it names, as on Simple: "Cut the net · PULL" stood over a button reading USE)
			if (C.Action == TEXT("IA_Pull")) Label = CoastWord != LGCore::Coast::EWord::Own || !CoastBars.IsEmpty() ? CoastLabel() : !PullWord.IsEmpty() ? PullWord : bPrompt && !A->PrefersPull() && LGCore::PhoneButtonForE(TCHAR_TO_UTF8(*(PromptNow.IsEmpty() ? FString(TEXT("touch")) : PromptNow.ToLower()))) == "USE" ? TEXT("USE") : TEXT("PULL");
			else if (C.Action == TEXT("IA_Roll") && bGuarding) Label = TEXT("GUARD");
			else if (C.Action == TEXT("IA_Surge")) Label = !A->HasFire() ? TEXT("FURY") : bFuryReady ? TEXT("FIRE\nhold: FURY") : TEXT("FIRE");
			if (!C.Text->GetText().ToString().Equals(Label)) C.Text->SetText(FText::FromString(Label));
		}
	}
	TickSimple(A, bStone, Pulse, bPrompt);
	TickAuto(A, bCine, bMenus);
	// an existing player's first play after the update: the "new controls" card, once (Simple preselected)
	if (bShown && LGTouch::IsOn() && LGTouch::SimpleAllowed() && Set && !Set->bNewControlsSeen && !Bot && !ULGTutorialSubsystem::IsAutomatedRun() && Hud && Hud->GetMenus() && !A->IsMenuOpen())
	{
		ReleaseAll();
		Hud->GetMenus()->Open(ELGMenuPage::NewControls);
	}
	for (UImage* Bar : { PauseBarL.Get(), PauseBarR.Get() }) if (Bar) Bar->SetVisibility(ESlateVisibility::HitTestInvisible);
	// the stick: at rest above the bars, under the thumb while held
	if (StickPointer < 0) StickCentre = StickKnobAt = StickRestCentre();
	const bool bStickHeld = StickPointer >= 0;
	SetRing(StickRing, StickR * 2.f, bStickHeld || Highlight == TEXT("Stick"), StickRingAlpha, bStickRingHot);
	for (UImage* I : { StickBase.Get(), StickRing.Get(), StickKnob.Get() })
		if (I) I->SetVisibility(bStone ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	// the stick's own size and opacity (Customize controls)
	ApplyStickSize();
	for (UImage* I : { StickBase.Get(), StickRing.Get(), StickKnob.Get() })
		if (I) I->SetRenderOpacity(LGCore::Controls::StickAlphaOf(Layout, GlobalAlpha()) / FMath::Max(0.05f, GlobalAlpha()));
	if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(StickBase->Slot)) S->SetPosition(StickCentre);
	if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(StickRing->Slot)) S->SetPosition(StickCentre);
	if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(StickKnob->Slot)) S->SetPosition(StickKnobAt);
	StickKnob->SetColorAndOpacity(bSprinting ? FLinearColor(1.f, 0.6f, 0.2f, 0.7f) : bStickHeld ? FLinearColor(0.92f, 0.9f, 0.86f, 0.5f) : FLinearColor(0.92f, 0.9f, 0.86f, 0.16f));
	// a desktop -devTouch run: the mouse is a finger (Slate fakes touch events from it), so the cursor shows
	if (LGTouch::IsDesktopTest() && !Bot && PC && !PC->bShowMouseCursor) PC->bShowMouseCursor = true;
}

// ---------------------------------------------------------------------------------------------------------------------
// 1.0.31 Simple controls: the layer keeps no copy of the rules.
// LGCore::Controls::Place places the discs, Hit finds the one under a finger, TouchMachine turns fingers into IA_*
// presses (drained into Arin here), ResolveContext + ContextLabel give the context button its word, Targeting picks
// the soft target and keeps a tapped foe; LGCore::Wire::Migrate takes a 1.0.30 settings file over.

void ULGTouchWidget::ApplySimpleSettings()
{
	ULGSaveSubsystem* Saves = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULGSaveSubsystem>() : nullptr;
	ULGSettingsSave* Set = Saves ? Saves->GetSettings() : nullptr;
	if (!Set) return;
	if (Set->LayoutVersion < 2 || Set->ControlScheme < 0)
	{
		LGCore::Wire::SettingsIn In;
		In.LayoutVersion = Set->LayoutVersion;
		In.LayoutText = TCHAR_TO_UTF8(*Set->LayoutText);
		In.Scheme = Set->ControlScheme;
		In.ButtonScale = Set->ButtonScale;
		In.bTutorialDone = Set->bTutorialDone;
		In.bHasSave = Saves->HasSave();
		In.bCardSeen = Set->bNewControlsSeen;
		const LGCore::Wire::SettingsOut Out = LGCore::Wire::Migrate(In);
		Set->LayoutVersion = Out.LayoutVersion;
		Set->LayoutText = UTF8_TO_TCHAR(Out.LayoutText.c_str());
		Set->ControlScheme = Out.Scheme;
		// (a new install has nothing to compare: no card)
		if (!Out.bShowCard) Set->bNewControlsSeen = true;
		if (Out.bChanged) Saves->SaveSettings();
		UE_LOG(LogLastGod, Log, TEXT("Touch: settings taken to layout v2 (scheme %d, card %d)"), Out.Scheme, Out.bShowCard ? 1 : 0);
	}
	Layout = LGCore::Wire::LayoutOf(TCHAR_TO_UTF8(*Set->LayoutText));
	// no control under 48 dp on this screen, whatever its sizes
	Layout.MinUnits = LGCore::Controls::MinUnitsFor(ScreenHeightDp());
	// (the global size and the hand are their own settings rows: they win over the text)
	Layout.Scale = FMath::Clamp(Set->ButtonScale, LGCore::Controls::ScaleMin, LGCore::Controls::ScaleMax);
	Layout.bMirror = Set->bMirror;
	// Settings > Controls > Extra HEAVY / Extra BLOCK; turned on into a crowded layout, they find a spare place
	Layout.bExtraHeavy = Set->bExtraHeavy;
	Layout.bExtraBlock = Set->bExtraBlock;
	// a saved layout that does not fit this screen is changed until it does, so no button sits off the screen and the
	// editor is never stuck refusing every drag (only on the real screen size). as little as it takes; the default
	// places are the last way out
	if (LastGeometry.GetLocalSize().X > 100.f && Size.X > 100.f)
	{
		float Wd = 0.f, Ht = 0.f;
		SafeArea(Wd, Ht);
		if (LGCore::Controls::RepairLayout(Layout, Wd, Ht))
		{
			SetLayout(Layout, true);
			UE_LOG(LogLastGod, Warning, TEXT("Touch: the saved button layout did not fit %.0f x %.0f: changed to fit, now %s"), Wd, Ht, *Set->LayoutText);
		}
	}
	if ((Layout.bExtraHeavy || Layout.bExtraBlock) && Size.X > 100.f)
	{
		float Wd = 0.f, Ht = 0.f;
		SafeArea(Wd, Ht);
		const std::string Before = LGCore::Controls::SaveLayout(Layout);
		if (!LGCore::Controls::FitExtras(Layout, Wd, Ht)) UE_LOG(LogLastGod, Warning, TEXT("Touch: no spare place for the extra buttons on this layout"));
		if (LGCore::Controls::SaveLayout(Layout) != Before) Set->LayoutText = UTF8_TO_TCHAR(LGCore::Controls::SaveLayout(Layout).c_str());
	}
	Machine.K.Hold = FMath::Clamp(Set->HoldTime, 0.2f, 0.4f);
	LGTouch::SetSchemeSimple(Set->ControlScheme != static_cast<int32>(LGCore::Wire::EScheme::Classic));
}

void ULGTouchWidget::SetLayout(const LGCore::Controls::Custom& C, bool bSave)
{
	Layout = C;
	ULGSaveSubsystem* Saves = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULGSaveSubsystem>() : nullptr;
	ULGSettingsSave* Set = Saves ? Saves->GetSettings() : nullptr;
	if (!Set) return;
	Set->LayoutVersion = 2;
	Set->LayoutText = UTF8_TO_TCHAR(LGCore::Controls::SaveLayout(Layout).c_str());
	Set->bMirror = Layout.bMirror;
	Set->ButtonScale = Layout.Scale;
	Set->ButtonSizes.Reset();
	for (const auto& It : Layout.Size) Set->ButtonSizes.Add(FName(UTF8_TO_TCHAR(LGCore::Controls::ButtonName(It.first))), It.second);
	if (bSave) Saves->SaveSettings();
}

int32 ULGTouchWidget::SimpleIndex(int32 Btn) const
{
	if (Btn < 0) return -1;
	return Controls.IndexOfByPredicate([Btn](const FControl& C) { return C.Simple == Btn; });
}

unsigned ULGTouchWidget::TaughtNow() const
{
	const ULGTutorialSubsystem* Tut = GetWorld() ? GetWorld()->GetSubsystem<ULGTutorialSubsystem>() : nullptr;
	return Tut ? Tut->GetTaughtMask() : ~0u;
}

FVector2D ULGTouchWidget::SafeArea(float& OutW, float& OutH) const
{
	// the offsets are from the safe area's corner (a display cutout, the gesture bar), not the raw screen's
	float Left = 0.f, Right = 0.f, Bottom = 0.f;
	if (FSlateApplication::IsInitialized())
	{
		FDisplayMetrics M;
		FSlateApplication::Get().GetCachedDisplayMetrics(M);
		const float Scale = FMath::Max(0.01f, LastGeometry.GetAccumulatedLayoutTransform().GetScale());
		// (the iPhone 16's island is 162.3 units in landscape, 160 cut it short; capped in dp like the pages,
		// LGCore::MenuLayout::HudSideInset, so an Android's native-pixel insets can't push the controls 240 units in)
		const float Upd = LGCore::MenuLayout::UnitsPerDpFor(static_cast<float>(FMath::Min(Size.X, Size.Y)), ScreenHeightDp());
		Left = LGCore::MenuLayout::HudSideInset(static_cast<float>(M.TitleSafePaddingSize.X) / Scale, Upd);
		Right = LGCore::MenuLayout::HudSideInset(static_cast<float>(M.TitleSafePaddingSize.Z) / Scale, Upd);
		Bottom = LGCore::MenuLayout::HudEdgeInset(static_cast<float>(M.TitleSafePaddingSize.W) / Scale, Upd);
	}
	OutW = FMath::Max(640.f, static_cast<float>(Size.X) - Left - Right);
	OutH = FMath::Max(480.f, static_cast<float>(Size.Y) - Bottom);
	return FVector2D(Left, 0.f);
}

// ---------------------------------------------------------------------------------------------------------------------
// 1.0.39 (the touch assists of the big mobile shooters): auto-run and auto-attack. The rules are LGCore/LGAutoplay.h (Tests/LGAutoplayTests.cpp); this
// feeds them the stick, the buttons and the world, and does what they say
bool ULGTouchWidget::AutoOn(bool bRun) const
{
	if (!bSimpleNow) return false;
	const ULGSaveSubsystem* Saves = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULGSaveSubsystem>() : nullptr;
	const ULGSettingsSave* Set = Saves ? Saves->GetSettings() : nullptr;
	return !Set || (bRun ? Set->bAutoRun : Set->bAutoAttack);
}

// the ground ahead of a run: a wall, a ledge or no floor, a kill volume or the edge of the play area. True = stop (Why says why)
bool ULGTouchWidget::RunProbe(ALGCharacter* A, LGCore::Auto::ECancel& Why, float YawDeg, float AheadCm) const
{
	Why = LGCore::Auto::ECancel::None;
	UWorld* World = A ? A->GetWorld() : nullptr;
	if (!World) return false;
	const FVector Loc = A->GetActorLocation();
	const float HalfH = A->GetCapsuleComponent() ? A->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 90.f;
	const FVector Fwd = FRotator(0.f, YawDeg < -900.f ? A->GetMoveBasisYaw() : YawDeg, 0.f).Vector(); // (the run's own way under free look)
	FCollisionQueryParams Q(SCENE_QUERY_STAT(LGAutoRunProbe), false, A);
	FHitResult Hit;
	// (tablet run: a sphere at the knee on the visibility channel read lane props and drifts as walls at once.) A pawn-
	// channel capsule, raised a step (StepCm) so curbs and snow drifts Arin steps over are not walls: what it hits would stop him
	const float R = A->GetCapsuleComponent() ? A->GetCapsuleComponent()->GetScaledCapsuleRadius() : 34.f;
	const float CapHalf = FMath::Max(R + 1.f, HalfH - LGCore::Auto::StepCm * 0.5f);
	const FVector Mid(Loc.X, Loc.Y, Loc.Z + LGCore::Auto::StepCm * 0.5f);
	// A start-penetrating or zero-distance hit is an overlap with a box he stands beside, not a wall ahead; every hit
	// takes the same normal rule
	FHitResult WallHit;
	const bool bWall = World->SweepSingleByChannel(WallHit, Mid, Mid + Fwd * LGCore::Auto::WallCm, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(R, CapHalf), Q)
		&& !WallHit.bStartPenetrating && WallHit.Distance > 1.f && WallHit.ImpactNormal.Z < 0.5f;
	const FVector Ahead = Loc + Fwd * (AheadCm > 0.f ? AheadCm : LGCore::Auto::ProbeAheadCm);
	const bool bGround = World->LineTraceSingleByChannel(Hit, FVector(Ahead.X, Ahead.Y, Loc.Z + 120.f), FVector(Ahead.X, Ahead.Y, Loc.Z - 800.f), ECC_Visibility, Q);
	const float Drop = bGround ? (Loc.Z - HalfH) - static_cast<float>(Hit.ImpactPoint.Z) : 0.f;
	bool bKill = false;
	if (const ALGPlayBounds* PB = ALGPlayBounds::Get(World)) bKill = PB->HasArea() && PB->OutsideBy(Ahead) > 0.f;
	for (TActorIterator<APainCausingVolume> It(World); It && !bKill; ++It)
		if (It->bPainCausing && It->EncompassesPoint(Ahead)) bKill = true;
	Why = LGCore::Auto::RunStop(bGround, Drop, bWall, bKill);
	if (Why != LGCore::Auto::ECancel::None && YawDeg < -900.f)
		LastRunWhy = FString::Printf(TEXT("%s ground=%d drop=%.0f wall=%d kill=%d hit=%s dist=%.0f nz=%.2f"), UTF8_TO_TCHAR(LGCore::Auto::CancelName(Why)), bGround, Drop, bWall, bKill,
			(bWall ? WallHit.GetActor() : Hit.GetActor()) ? *(bWall ? WallHit.GetActor() : Hit.GetActor())->GetName() : TEXT("-"), bWall ? WallHit.Distance : Hit.Distance, bWall ? WallHit.ImpactNormal.Z : Hit.ImpactNormal.Z);
	return Why != LGCore::Auto::ECancel::None;
}

void ULGTouchWidget::LockBars(const TArray<TObjectPtr<UImage>>& Bars, const FVector2D& Centre, float Scale, bool bShow, const FLinearColor& Col)
{
	static const FVector2D At[4] = { FVector2D(0.f, 6.f), FVector2D(-9.f, -11.f), FVector2D(9.f, -11.f), FVector2D(0.f, -18.f) };
	for (int32 I = 0; I < Bars.Num() && I < 4; ++I)
	{
		UImage* B = Bars[I];
		if (!B) continue;
		const ESlateVisibility V = bShow ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed;
		if (B->GetVisibility() != V) B->SetVisibility(V);
		if (!bShow) continue;
		B->SetColorAndOpacity(Col);
		if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(B->Slot)) S->SetPosition(Centre + At[I] * Scale);
	}
}

void ULGTouchWidget::TickAuto(ALGCharacter* A, bool bCine, bool bMenus)
{
	using namespace LGCore::Auto;
	const double T = Now();
	const bool bRunOn = AutoOn(true), bAtkOn = AutoOn(false);
	const bool bFinger = StickPointer >= 0;
	const bool bDead = !A || !A->GetHealth() || A->GetHealth()->IsDead();
	const bool bBusy = !A || bCine || bMenus || A->IsMenuOpen() || A->IsCinematic();
	// ---- auto-run
	if (A)
	{
		if (bDead) AutoRunM.Cancel(ECancel::Died);
		else if (bBusy) AutoRunM.Cancel(bCine || A->IsCinematic() ? ECancel::Scene : ECancel::Menu);
		AutoRunM.Tick(T, bFinger && !bBusy, StickPushNow, StickAngleNow, bRunOn);
		if (AutoRunM.Running())
		{
			ECancel Why = ECancel::None;
			if (bFinger) AutoRunM.Cancel(ECancel::Stick);
			else if (T >= AutoProbeAt)
			{
				AutoProbeAt = T + 0.05;
				if (A->IsGrounded() && RunProbe(A, Why)) AutoRunM.Cancel(Why);
			}
			// pushing against something the probe did not name (a prop, a fence): no progress is a wall too, but only once he has got
			// up to speed (LGCore::Auto::RunProgress), never during a montage or a root-motion lock
			if (AutoRunM.Running())
			{
				if (!bWasAutoRunning) { RunProg.Start(T); RunStartAt = T; }
				const bool bLocked = !A->IsFreeToAttack() || (A->GetMesh() && A->GetMesh()->GetAnimInstance() && A->GetMesh()->GetAnimInstance()->IsAnyMontagePlaying());
				const float RunSpeed = A->GetCharacterMovement() ? A->GetCharacterMovement()->MaxWalkSpeed : 600.f;
				if (RunProg.Tick(T, static_cast<float>(A->GetActorLocation().X), static_cast<float>(A->GetActorLocation().Y), A->GetVelocity().Size2D(), RunSpeed, bLocked))
				{
					LastRunWhy = FString::Printf(TEXT("no progress (armed %d) speed %.0f of %.0f, input %.1f,%.1f"), RunProg.Armed(), A->GetVelocity().Size2D(), RunSpeed, A->GetMoveInput().X, A->GetMoveInput().Y);
					AutoRunM.Cancel(ECancel::Wall);
				}
			}
			if (AutoRunM.Running())
			{
				A->BotMove(FVector2D(0.f, 1.f));
				if (!bAutoRunSprint) { A->BotPress(TEXT("IA_Sprint")); bAutoRunSprint = true; }
			}
		}
		if (!AutoRunM.Running() && bWasAutoRunning)
		{
			if (!bFinger) A->BotMove(FVector2D::ZeroVector);
			if (bAutoRunSprint) A->BotRelease(TEXT("IA_Sprint"));
			bAutoRunSprint = false;
		}
		bWasAutoRunning = AutoRunM.Running();
	}
	// ---- auto-attack: the light chain at the soft-locked foe, and nothing else
	if (A && AutoAtk.On())
	{
		if (!bAtkOn) AutoAtk.Stop(ECancel::Disabled);
		else
		{
			AttackIn In;
			ALGEnemy* Tgt = A->GetLockTarget() ? Cast<ALGEnemy>(A->GetLockTarget()) : GetSoftTarget();
			In.bTargetAlive = Tgt && !Tgt->IsDead();
			if (In.bTargetAlive) In.TargetM = static_cast<float>(FVector::Dist2D(Tgt->GetActorLocation(), A->GetActorLocation()) / 100.0);
			if (const ALGEnemy* Near = A->NearestFoe(100000.f)) In.NearestFoeM = static_cast<float>(FVector::Dist2D(Near->GetActorLocation(), A->GetActorLocation()) / 100.0);
			if (In.bTargetAlive && StickPushed())
			{
				const FVector Way = A->GetWorldMoveInput();
				const FVector To = (Tgt->GetActorLocation() - A->GetActorLocation()) * FVector(1, 1, 0);
				if (!Way.IsNearlyZero(0.05f) && !To.IsNearlyZero()) In.StickAwayDeg = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(static_cast<float>(FVector::DotProduct(Way.GetSafeNormal2D(), To.GetSafeNormal2D())), -1.f, 1.f)));
			}
			In.bScene = bCine || A->IsCinematic();
			In.bMenu = bMenus || A->IsMenuOpen();
			In.bDead = bDead;
			AttackOut Out = AutoAtk.Tick(T, In);
#if !UE_BUILD_SHIPPING
			if (bQAKeepAttack && !AutoAtk.On() && Out.Stop == ECancel::NoFoes) { AutoAtk.Lock(true); Out.Stop = ECancel::None; }
#endif
			if (Out.bSwing && A->IsFreeToAttack() && !(ULGCarry::Of(A) && ULGCarry::Of(A)->HoldsBack())) // (part 13: it would throw the water out of the pot)
			{
				A->BotPress(AutoAttack::Action());
				A->BotRelease(AutoAttack::Action());
				++AutoSwingsSent;
			}
		}
	}
	// ---- the other assists (Settings > Controls): loot within 2 m, the lock passing on, the Story auto-dodge, auto-interact
	if (A && !bDead)
	{
		const ULGSaveSubsystem* Saves = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULGSaveSubsystem>() : nullptr;
		const ULGSettingsSave* Set = Saves ? Saves->GetSettings() : nullptr;
		UWorld* World = GetWorld();
		const bool bAnyBusy = bBusy;
		if (Set && Set->bAutoLoot && !bAnyBusy && T >= LootAt)
		{
			LootAt = T + 0.4;
			if (ULGProgressSubsystem* P = World->GetSubsystem<ULGProgressSubsystem>())
				if (ALGChest* C = Cast<ALGChest>(P->NearestInteractable(A)))
				{
					const ALGEnemy* Foe = A->NearestFoe(100000.f);
					const float FoeM = Foe ? static_cast<float>(FVector::Dist2D(Foe->GetActorLocation(), A->GetActorLocation()) / 100.0) : 1e9f;
					const float DistM = static_cast<float>(FVector::Dist2D(C->GetActorLocation(), A->GetActorLocation()) / 100.0);
					if (LootWants(true, DistM, C->IsOpened(), A->IsGrounded(), false, FoeM) && A->IsFreeToAttack() && A->GetCombo() && !A->GetCombo()->IsAttacking()) { C->Open(A); ++AutoLoots; }
				}
		}
		ALGEnemy* Lk = Cast<ALGEnemy>(A->GetLockTarget());
		if (Lk) LastLocked = Lk;
		else if (LastLocked.IsValid() && LastLocked->IsDead())
		{
			const int32 DeadId = static_cast<int32>(LastLocked->GetUniqueID() & 0x7fffffff);
			LastLocked.Reset();
			if (Set && Set->bAutoTarget && !bAnyBusy)
				if (const ULGAttackTokenSubsystem* Foes = World->GetSubsystem<ULGAttackTokenSubsystem>())
				{
					TArray<Cand> Cs;
					TMap<int32, ALGEnemy*> ById;
					for (ALGEnemy* E : Foes->GetAlive())
					{
						if (!E || E->IsHidden() || E->IsOutOfAim()) continue;
						Cand C2;
						C2.Id = static_cast<int32>(E->GetUniqueID() & 0x7fffffff);
						C2.DistM = static_cast<float>(FVector::Dist2D(E->GetActorLocation(), A->GetActorLocation()) / 100.0);
						C2.bAlive = !E->IsDead();
						Cs.Add(C2);
						ById.Add(C2.Id, E);
					}
					const int32 Next = NextTarget(Cs.GetData(), Cs.Num(), DeadId);
					if (Next >= 0 && ById.Contains(Next)) { A->BotLockOn(ById[Next]); LastLocked = ById[Next]; ++AutoTargets; }
				}
		}
		if (Set && Set->bAutoDodge && !bAnyBusy && ULGSaveSubsystem::Difficulty(this) == LGCore::Difficulty::EMode::Story && A->IsFreeToAttack() && !A->IsGuarding())
			if (const ULGAttackTokenSubsystem* Foes = World->GetSubsystem<ULGAttackTokenSubsystem>())
				for (const ALGEnemy* E : Foes->GetAlive())
				{
					if (!E || E->IsDead() || E->IsDummy() || E->GetFoeState() != ELGFoeState::Windup) continue;
					DodgeIn In;
					In.bEnabled = In.bStory = true;
					const FVector ToMe = (A->GetActorLocation() - E->GetActorLocation()) * FVector(1, 1, 0);
					In.FoeM = static_cast<float>(ToMe.Size() / 100.0);
					In.WindupLeftS = E->GetStateTimer();
					In.bFoeFacesMe = !ToMe.IsNearlyZero() && FVector::DotProduct(E->GetActorForwardVector().GetSafeNormal2D(), ToMe.GetSafeNormal()) > 0.5f;
					In.SinceLast = T - LastDodgeAssistAt;
					if (DodgeAssist(In)) { A->BotPress(TEXT("IA_Roll")); A->BotRelease(TEXT("IA_Roll")); LastDodgeAssistAt = T; ++AutoDodges; break; }
				}
		{
			const bool bStill = !StickPushed() && A->GetVelocity().Size2D() < 60.f;
			const bool bStonePrompt = PromptNow.ToLower().Contains(TEXT("stone"));
			if (AutoInt.Tick(T, Set && Set->bAutoInteract && !bStonePrompt && !LGCore::Coast::ThumbOnly(CoastWord), !PromptNow.IsEmpty(), bStill, bAnyBusy || A->NearestFoe(900.f) != nullptr))
			{
				A->BotPress(CtxLabel.Shown() == LGCore::Controls::EContext::Use ? TEXT("IA_Use") : TEXT("IA_Tether"));
				A->BotRelease(CtxLabel.Shown() == LGCore::Controls::EContext::Use ? TEXT("IA_Use") : TEXT("IA_Tether"));
				++AutoInteracts;
			}
		}
	}
	// ---- what it looks like
	float Wd = 0.f, Ht = 0.f;
	const FVector2D Off = SafeArea(Wd, Ht);
	const Spot Sp = ToggleSpot(Wd, Ht, Layout.bMirror);
	ToggleAt = FVector2D(Sp.X + Off.X, Sp.Y);
	// (a new player gets the RUN toggle with the auto-run card, not before)
	const bool bShowToggle = bShown && bRunOn && !bBusy && HudRunTaught(this);
	const ESlateVisibility TV = bShowToggle ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed;
	const bool bRunning = AutoRunM.Running();
	for (UWidget* W2 : { (UWidget*)RunToggleFill.Get(), (UWidget*)RunToggleRing.Get(), (UWidget*)RunToggleText.Get() })
		if (W2)
		{
			if (W2->GetVisibility() != TV) W2->SetVisibility(TV);
			if (bShowToggle) if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(W2->Slot)) S->SetPosition(ToggleAt);
		}
	if (bShowToggle)
	{
		RunToggleFill->SetColorAndOpacity(bRunning ? FillDown : FillIdle);
		// (an outline does not take the panel's opacity, SetRing: the ring stood alone over a scene, a card and the black)
		FLinearColor RC = bRunning ? RingHot : RingIdle;
		RC.A *= Opacity;
		FSlateBrush B = DiscBrush(Sp.D, true, RC);
		RunToggleRing->SetBrush(B);
		const FString Word = bRunning ? TEXT("STOP") : TEXT("RUN");
		if (!RunToggleText->GetText().ToString().Equals(Word)) RunToggleText->SetText(FText::FromString(Word));
	}
	// the lock above the stick: gold while armed (let go to keep running), bone while it runs
	const bool bLock = bShown && AutoRunM.LockShown() && !bBusy;
	const FVector2D StickAt = (bFinger ? StickCentre : StickRestCentre()) + FVector2D(0.f, -StickR - 54.f);
	LockBars(RunLockBars, StickAt, 1.f, bLock, AutoRunM.State() == ERunState::Armed ? FLinearColor(1.f, 0.82f, 0.3f, 1.f) : FLinearColor(0.92f, 0.9f, 0.86f, 0.95f));
	if (RunLockText)
	{
		const ESlateVisibility LV = bLock ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed;
		if (RunLockText->GetVisibility() != LV) RunLockText->SetVisibility(LV);
		if (bLock) if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(RunLockText->Slot)) S->SetPosition(StickAt + FVector2D(0.f, 34.f));
	}
	// the lock and the ring on ATTACK while auto-attack runs
	const int32 Ai = SimpleIndex(static_cast<int32>(LGCore::Controls::ETouch::Attack));
	const bool bAtkLock = bShown && AutoAtk.On() && Controls.IsValidIndex(Ai) && Controls[Ai].Fill && Controls[Ai].Fill->GetVisibility() != ESlateVisibility::Collapsed;
	if (bAtkLock)
	{
		const FControl& C = Controls[Ai];
		const float Pulse = 0.6f + 0.4f * FMath::Sin(static_cast<float>(FPlatformTime::Seconds()) * 6.f);
		LockBars(AtkLockBars, C.Offset + FVector2D(C.Diameter * 0.30f, -C.Diameter * 0.40f), 1.f, true, FLinearColor(1.f, 0.82f, 0.3f, 1.f));
		FSlateBrush B = DiscBrush(C.Diameter + 30.f, true, FLinearColor(1.f, 0.82f, 0.3f, 0.35f + 0.55f * Pulse));
		AtkLockRing->SetBrush(B);
		if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(AtkLockRing->Slot)) { S->SetPosition(C.Offset); S->SetSize(FVector2D(C.Diameter + 30.f, C.Diameter + 30.f)); }
		if (AtkLockRing->GetVisibility() != ESlateVisibility::HitTestInvisible) AtkLockRing->SetVisibility(ESlateVisibility::HitTestInvisible);
	}
	else
	{
		LockBars(AtkLockBars, FVector2D::ZeroVector, 1.f, false, FLinearColor::White);
		if (AtkLockRing && AtkLockRing->GetVisibility() != ESlateVisibility::Collapsed) AtkLockRing->SetVisibility(ESlateVisibility::Collapsed);
	}
	if (Controls.IsValidIndex(Ai) && Controls[Ai].Sub)
	{
		const FString Word = AutoAtk.On() ? TEXT("AUTO: tap to stop") : TEXT("hold: HEAVY");
		if (!Controls[Ai].Sub->GetText().ToString().Equals(Word)) Controls[Ai].Sub->SetText(FText::FromString(Word));
	}
}

// (nobody can tell what FURY does): the button wears a timer ring. While Ash Fury burns it is bright and
// runs down with the seconds left (the number under the word says them); before that it shows how full the meter is (dim,
// gold and pulsing once it is full and the button glows)
void ULGTouchWidget::TickFuryRing(ALGCharacter* A, const FControl& C, bool bVis)
{
	const ULGComboComponent* Combo = A ? A->GetCombo() : nullptr;
	const ULGProgressSubsystem* Prog = GetWorld() ? GetWorld()->GetSubsystem<ULGProgressSubsystem>() : nullptr;
	const float FuryMax = Prog ? FMath::Max(1.f, Prog->FuryMax()) : 100.f;
	const bool bBurn = Combo && Combo->IsFuryActive();
	const float Frac = !Combo ? 0.f : bBurn ? FMath::Clamp(Combo->GetFuryTime() / static_cast<float>(LGCore::Wire::FuryMaxSeconds), 0.f, 1.f) : FMath::Clamp(Combo->GetFury() / FuryMax, 0.f, 1.f);
	const int32 N = FuryDots.Num();
	const int32 Lit = Frac <= 0.001f ? 0 : FMath::Clamp(FMath::CeilToInt(Frac * N), 1, N);
	FuryDotsLit = bVis ? Lit : 0;
	bFuryRingBurn = bBurn;
	const bool bFull = !bBurn && Frac >= 0.999f;
	const float Pulse01 = 0.6f + 0.4f * FMath::Sin(static_cast<float>(FPlatformTime::Seconds()) * 7.f);
	const FLinearColor Col = bBurn ? FLinearColor(1.f, 0.62f, 0.15f, 1.f) : bFull ? FLinearColor(1.f, 0.82f, 0.3f, Pulse01) : FLinearColor(1.f, 0.5f, 0.2f, 0.5f);
	const float R = C.Diameter * 0.5f + 13.f;
	for (int32 I = 0; I < N; ++I)
	{
		UImage* Dot = FuryDots[I];
		if (!Dot) continue;
		const bool bOn = bVis && I < Lit;
		const ESlateVisibility V = bOn ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed;
		if (Dot->GetVisibility() != V) Dot->SetVisibility(V);
		if (!bOn) continue;
		// clockwise from the top; the burn runs down the ring from its end
		const float Ang = -HALF_PI + 2.f * PI * (static_cast<float>(I) + 0.5f) / static_cast<float>(N);
		if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(Dot->Slot)) S->SetPosition(C.Offset + FVector2D(FMath::Cos(Ang), FMath::Sin(Ang)) * R);
		Dot->SetColorAndOpacity(Col);
	}
	if (C.Sub)
	{
		const FString Word = bBurn && bVis ? FString::Printf(TEXT("%d s"), FMath::CeilToInt(Combo->GetFuryTime())) : FString(TEXT(" "));
		if (!C.Sub->GetText().ToString().Equals(Word)) C.Sub->SetText(FText::FromString(Word));
	}
}

void ULGTouchWidget::PositionSimple(FControl& C, const FVector2D& Centre, float D)
{
	if (C.Offset.Equals(Centre, 0.25f) && FMath::Abs(C.Diameter - D) < 0.25f) return;
	C.Offset = Centre;
	C.Diameter = D;
	const float K = D / FMath::Max(1.f, C.BaseDiameter);
	if (C.Fill) { C.Fill->SetBrush(DiscBrush(D, false, FLinearColor::Transparent)); C.Fill->SetColorAndOpacity(FillIdle); }
	if (C.Shade) { C.Shade->SetBrush(DiscBrush(D + 14.f, false, FLinearColor::Transparent)); C.Shade->SetColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.38f)); }
	auto Put = [](UWidget* Wd, const FVector2D& P, float Sz)
	{
		if (UCanvasPanelSlot* S = Wd ? Cast<UCanvasPanelSlot>(Wd->Slot) : nullptr) { S->SetPosition(P); if (Sz > 0.f) S->SetSize(FVector2D(Sz, Sz)); }
	};
	Put(C.Shade, Centre, D + 14.f);
	Put(C.Fill, Centre, D);
	Put(C.Ring, Centre, D);
	Put(C.HoldRing, Centre, D + 18.f);
	// the word a little above the middle when a second line sits under it
	Put(C.Text, Centre + FVector2D(0.f, C.Sub ? -6.f * K : 4.f * K), 0.f);
	Put(C.Sub, Centre + FVector2D(0.f, 30.f * K), 0.f);
	for (int32 I = 0; I < C.Icons.Num() && I < C.IconAt.Num(); ++I)
		if (UCanvasPanelSlot* S = C.Icons[I] ? Cast<UCanvasPanelSlot>(C.Icons[I]->Slot) : nullptr) S->SetPosition(Centre + C.IconAt[I] * K);
	C.RingAlpha = -1.f;
	C.HoldAlpha = -1.f;
}

bool ULGTouchWidget::ActionShown(const ALGCharacter* A, FName Action) const
{
	if (!A || Action.IsNone()) return false;
	const double* At = A->GetActionPressedAt().Find(Action);
	return LGCore::Controls::PressVisible(FPlatformTime::Seconds(), At ? *At : -9.0, A->GetActionsHeld().Contains(Action));
}

bool ULGTouchWidget::SimpleShown(const ALGCharacter* A, int32 Simple, bool bHeavyDisc, bool bBlockDisc) const
{
	if (!A || Simple < 0) return false;
	const double T = FPlatformTime::Seconds();
	for (const TPair<FName, double>& It : A->GetActionPressedAt())
	{
		const FTCHARToUTF8 Name(*It.Key.ToString());
		if (!LGCore::Controls::DiscShowsAction(static_cast<LGCore::Controls::ETouch>(Simple), Name.Get(), bHeavyDisc, bBlockDisc)) continue;
		if (LGCore::Controls::PressVisible(T, It.Value, A->GetActionsHeld().Contains(It.Key))) return true;
	}
	return false;
}

void ULGTouchWidget::Ripple(const FVector2D& At)
{
#if !UE_BUILD_SHIPPING
	if (!bShowTouches || Ripples.Num() == 0) return;
	FRipple* Best = &Ripples[0];
	for (FRipple& R : Ripples) if (R.StartT < Best->StartT) Best = &R; // the oldest one is reused
	Best->StartT = FPlatformTime::Seconds();
	if (UCanvasPanelSlot* S = Best->I ? Cast<UCanvasPanelSlot>(Best->I->Slot) : nullptr) S->SetPosition(At);
#endif
}

void ULGTouchWidget::TickRipples()
{
#if !UE_BUILD_SHIPPING
	const double T = FPlatformTime::Seconds();
	for (FRipple& R : Ripples)
	{
		if (!R.I) continue;
		const float Age = static_cast<float>(T - R.StartT);
		const bool bOn = Age >= 0.f && Age < 0.25f;
		const ESlateVisibility V = bOn ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed;
		if (R.I->GetVisibility() != V) R.I->SetVisibility(V);
		if (!bOn) continue;
		const float K = Age / 0.25f;
		R.I->SetRenderScale(FVector2D(0.6f + 0.65f * K, 0.6f + 0.65f * K));
		R.I->SetColorAndOpacity(FLinearColor(1.f, 1.f, 1.f, 0.55f * (1.f - K)));
	}
#endif
}

void ULGTouchWidget::PumpMachine()
{
	ALGCharacter* A = Arin();
	const ULGSaveSubsystem* Saves = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULGSaveSubsystem>() : nullptr;
	const bool bToggle = Saves && Saves->GetSettings() && Saves->GetSettings()->bGuardToggle;
	for (const LGCore::Controls::Event& E : Machine.Drain())
	{
		++MachineEvents;
		const FName Act(UTF8_TO_TCHAR(E.Action.c_str()));
		// Guard: Toggle: the BLOCK a centred DODGE raised stays up when the finger lifts (and the panic roll is not sent)
		if (bToggle && bLiftingDodge && Act == TEXT("IA_Guard") && !E.bPressed) { bGuardLatched = true; continue; }
		if (bToggle && bLiftingDodge && Act == TEXT("IA_Roll") && bGuardLatched) continue;
		if (!A) continue;
		if (E.bPressed) A->BotPress(Act);
		else A->BotRelease(Act);
		if (Act == TEXT("IA_Guard") && E.bPressed) ++HoldGuards;
	}
}

void ULGTouchWidget::CancelFingers()
{
	ReleaseAll();
	bLayoutApplied = false;
}

void ULGTouchWidget::OnDeactivate()
{
	CancelFingers();
}

void ULGTouchWidget::BuildFoes(std::vector<LGCore::Controls::Foe>& Out) const
{
	Out.clear();
	const ALGCharacter* A = Arin();
	APlayerController* PC = GetOwningPlayer();
	const ULGAttackTokenSubsystem* Foes = GetWorld() ? GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>() : nullptr;
	if (!A || !PC || !Foes) return;
	FVector CamLoc; FRotator CamRot;
	PC->GetPlayerViewPoint(CamLoc, CamRot);
	const float ViewYaw = static_cast<float>(PC->GetControlRotation().Yaw);
	const float Scale = FMath::Max(0.01f, UWidgetLayoutLibrary::GetViewportScale(this));
	ULGTouchWidget* Self = const_cast<ULGTouchWidget*>(this);
	Self->FoeById.Reset();
	for (ALGEnemy* E : Foes->GetAlive())
	{
		if (!E || E->IsHidden() || E->IsOutOfAim()) continue;
		LGCore::Controls::Foe F;
		F.Id = static_cast<int>(E->GetUniqueID() & 0x7fffffff);
		const FVector D = E->GetActorLocation() - A->GetActorLocation();
		F.AngleDeg = FMath::FindDeltaAngleDegrees(ViewYaw, static_cast<float>(D.Rotation().Yaw));
		F.Dist = static_cast<float>(D.Size2D() / 100.0);
		F.bThreat = E->GetFoeState() == ELGFoeState::Windup;
		F.bAlive = !E->IsDead();
		FVector2D S;
		const FVector At = E->GetActorLocation() + FVector(0.f, 0.f, 40.f);
		const bool bFront = FVector::DotProduct(CamRot.Vector(), At - CamLoc) > 50.f;
		if (bFront && PC->ProjectWorldLocationToScreen(At, S, true)) { F.ScreenX = static_cast<float>(S.X / Scale); F.ScreenY = static_cast<float>(S.Y / Scale); }
		else { F.ScreenX = F.ScreenY = -99999.f; }
		// the foe's outline on the screen, roughly: a body 1.9 m tall seen from the lens
		F.ScreenR = FMath::Clamp(70.f * 700.f / FMath::Max(100.f, static_cast<float>(FVector::Dist(CamLoc, At))) * (E->IsBoss() ? 1.6f : 1.f), 24.f, 160.f);
		Out.push_back(F);
		Self->FoeById.Add(F.Id, E);
	}
}

bool ULGTouchWidget::TapPick(const FVector2D& Local)
{
	ALGCharacter* A = Arin();
	if (!A) return false;
	std::vector<LGCore::Controls::Foe> Foes;
	BuildFoes(Foes);
	if (!Targets.Tap(Foes, static_cast<float>(Local.X), static_cast<float>(Local.Y))) return false;
	ALGEnemy* E = Targets.IsHard() ? FoeById.FindRef(Targets.Current()).Get() : nullptr;
	A->BotLockOn(E);
	bPicked = E != nullptr;
	if (E) { ++TapPicks; LGTouch::Buzz(this, 18, 0.5f); }
	UE_LOG(LogLastGod, Log, TEXT("Touch: tap %s"), E ? *FString::Printf(TEXT("picked %s"), *E->GetDisplayName().ToString()) : TEXT("let go: back to auto-target"));
	return true;
}

ALGEnemy* ULGTouchWidget::GetSoftTarget() const
{
	if (!bSimpleNow || Targets.IsHard() || Targets.Current() < 0) return nullptr;
	ALGEnemy* E = FoeById.FindRef(Targets.Current()).Get();
	return E && !E->IsDead() ? E : nullptr;
}

FString ULGTouchWidget::GetContextWord() const
{
	return UTF8_TO_TCHAR(LGCore::Controls::ContextWord(CtxLabel.Shown()));
}

#if !UE_BUILD_SHIPPING
// a lens on a circle round Arin's head: Yaw from his front (0 = facing him, 90 = at his right hand, so his right profile,
// -90 = his left profile, 180 = behind), Dist cm out, Up cm above the head's middle
void ULGTouchWidget::QAHeadCam(ALGCharacter* A, float Yaw, float Dist, float Up, float Fov)
{
	APlayerController* Pc = A ? Cast<APlayerController>(A->GetController()) : nullptr;
	if (!Pc) return;
	const FVector Head = A->GetMesh() ? A->GetMesh()->GetSocketLocation(bQABodyCam ? TEXT("neck_01") : TEXT("head")) : A->GetActorLocation() + FVector(0.f, 0.f, 150.f);
	// (the face's own heading: the way the body faces, turned as the head bone is turned from its reference pose, so
	// "front" is square on his face whatever the idle has his head doing; the mesh faces +Y in its own space)
	FVector Face = A->GetActorForwardVector(), HeadUp = FVector::UpVector;
	if (USkeletalMeshComponent* M = bQABodyCam ? nullptr : A->GetMesh())
	{
		const int32 Bi = M->GetBoneIndex(TEXT("head"));
		if (Bi != INDEX_NONE && M->GetSkeletalMeshAsset())
		{
			const FQuat Ref = FAnimationRuntime::GetComponentSpaceTransformRefPose(M->GetSkeletalMeshAsset()->GetRefSkeleton(), Bi).GetRotation();
			const FQuat Cur = M->GetSocketTransform(TEXT("head"), RTS_Component).GetRotation();
			Face = M->GetComponentTransform().TransformVectorNoScale((Cur * Ref.Inverse()).RotateVector(FVector::RightVector));
			HeadUp = M->GetComponentTransform().TransformVectorNoScale((Cur * Ref.Inverse()).RotateVector(FVector::UpVector));
		}
	}
	// (and tipped as his face is tipped, in front of him; level again at his side)
	const FRotator FaceRot = Face.Rotation();
	const FVector Dir = FRotator(FMath::Clamp(FaceRot.Pitch * 0.6f, -22.f, 22.f) * FMath::Cos(FMath::DegreesToRadians(Yaw)), FaceRot.Yaw + Yaw, 0.f).Vector();
	// (the head bone sits at the back of the jaw: the lens looks at a point 8 cm on toward the face and the asked height
	// up the head, both along the head's own axes, so a bowed head keeps its face in the middle of the frame)
	const FVector Aim = Head + Face.GetSafeNormal() * 8.f + HeadUp.GetSafeNormal() * (QAAimZ + 2.f);
	const FVector From = Aim + Dir * Dist + FVector(0.f, 0.f, Up);
	const FRotator Rot = (Aim - From).Rotation();
	ACameraActor* Cam = QACam.Get();
	if (!Cam) { Cam = A->GetWorld()->SpawnActor<ACameraActor>(From, Rot); QACam = Cam; }
	if (!Cam) return;
	Cam->SetActorLocationAndRotation(From, Rot);
	Cam->GetCameraComponent()->SetFieldOfView(Fov);
	Cam->GetCameraComponent()->SetConstraintAspectRatio(false);
	Cam->GetCameraComponent()->bOverrideAspectRatioAxisConstraint = false;
	if (Pc->GetViewTarget() != Cam) Pc->SetViewTarget(Cam);
}

// the lens of one of the head asset's own renders: its place, the way it looks and its up, in the asset's space (metres,
// right-handed, front = -Y: an FBX into the engine is that with Y turned over, in centimetres), carried from the head
// bone's reference pose to where the bone is now. The field of view is the frame's horizontal one
void ULGTouchWidget::QARefCam(ALGCharacter* A)
{
	APlayerController* Pc = A ? Cast<APlayerController>(A->GetController()) : nullptr;
	USkeletalMeshComponent* M = A ? A->GetMesh() : nullptr;
	if (!Pc || !M || !M->GetSkeletalMeshAsset()) return;
	const int32 Bi = M->GetBoneIndex(TEXT("head"));
	if (Bi == INDEX_NONE) return;
	auto ToUE = [](const FVector& V) { return FVector(V.X, -V.Y, V.Z); };
	const FTransform RefCam(FRotationMatrix::MakeFromXZ(ToUE(QARefDir).GetSafeNormal(), ToUE(QARefUp).GetSafeNormal()).ToQuat(), ToUE(QARefPos) * 100.0);
	// (the head bone's reference pose as the HEAD's own mesh has it, the one its vertices are bound in: the head asset's
	// armature rests with the head a few degrees off the body mesh's own reference pose)
	FTransform RefHead = FAnimationRuntime::GetComponentSpaceTransformRefPose(M->GetSkeletalMeshAsset()->GetRefSkeleton(), Bi);
	const TArray<UActorComponent*> Faces = A->GetComponentsByTag(USkeletalMeshComponent::StaticClass(), TEXT("MetaFace"));
	if (const USkeletalMeshComponent* Fm = Faces.Num() > 0 ? Cast<USkeletalMeshComponent>(Faces[0]) : nullptr)
	{
		const USkeletalMesh* Fa = Fm->GetSkeletalMeshAsset();
		const int32 Fi = Fa ? Fa->GetRefSkeleton().FindBoneIndex(TEXT("head")) : INDEX_NONE;
		if (Fi != INDEX_NONE && QARefOwnPose) RefHead = FAnimationRuntime::GetComponentSpaceTransformRefPose(Fa->GetRefSkeleton(), Fi);
	}
	// (his body's mesh is scaled 1.12, 1.12, 1.07 in the game, wider than tall: the lens keeps the asset's own view of the
	// head at ONE scale, the vertical one, so the head is as tall in the frame as in the asset's render and whatever the
	// game adds to its width shows as it is, not as a squashed frame)
	const FTransform HeadW = M->GetSocketTransform(TEXT("head"), RTS_World);
	const FTransform Local = RefCam * RefHead.Inverse();
	const double Uni = M->GetComponentTransform().GetScale3D().Z;
	const FTransform W(HeadW.GetRotation() * Local.GetRotation(), HeadW.GetLocation() + HeadW.GetRotation().RotateVector(Local.GetLocation() * Uni));
	ACameraActor* Cam = QACam.Get();
	if (!Cam) { Cam = A->GetWorld()->SpawnActor<ACameraActor>(W.GetLocation(), W.Rotator()); QACam = Cam; }
	if (!Cam) return;
	Cam->SetActorLocationAndRotation(W.GetLocation(), W.GetRotation());
	Cam->GetCameraComponent()->SetFieldOfView(QARefFov);
	Cam->GetCameraComponent()->SetConstraintAspectRatio(false);
	Cam->GetCameraComponent()->SetAspectRatioAxisConstraint(AspectRatio_MaintainXFOV);
	Cam->GetCameraComponent()->bOverrideAspectRatioAxisConstraint = true;
	if (Pc->GetViewTarget() != Cam) Pc->SetViewTarget(Cam);
	// (the camera manager takes every view's roll off unless a scene asks for it this frame; this lens has to keep the
	// head's own tilt, or a head leaning in its stance is drawn leaning. QA builds only, asked again each frame)
	LGUE3::GSceneRollAllowed = true;
}

namespace
{
	// person_cam <name> [cm] [yaw] [up]: a still lens on a scene person's face (the people's own heads), held each frame
	// over the scene's own cameras until person_cam off
	FString GQAPerson;
	float GQAPersonDist = 80.f, GQAPersonYaw = 0.f, GQAPersonUp = 0.f;
	TWeakObjectPtr<ACameraActor> GQAPersonCam;
	bool QAPersonCam(ALGCharacter* A)
	{
		if (GQAPerson.IsEmpty() || !A || !A->GetWorld()) return false;
		AActor* Body = LGUE3::SpeakerBody(A->GetWorld(), GQAPerson);
		// (the body itself, not the first skinned part found: the hood, the cowl and the head ride on it as their own components)
		USkeletalMeshComponent* M = Body ? Cast<USkeletalMeshComponent>(Body->GetRootComponent()) : nullptr;
		if (const ACharacter* Ch = Cast<ACharacter>(Body)) M = Ch->GetMesh();
		if (!M && Body) M = Body->FindComponentByClass<USkeletalMeshComponent>();
		APlayerController* Pc = Cast<APlayerController>(A->GetController());
		if (!M || !Pc) return false;
		// (a person the scene's own lens hides, standing in front of it, shows for the still: its parts the lens guard hid)
		TArray<UPrimitiveComponent*> Parts; Body->GetComponents(Parts);
		for (UPrimitiveComponent* Pt : Parts) if (Pt && Pt->bHiddenInGame && Pt->IsVisible()) Pt->SetHiddenInGame(false);
		FVector Aim = M->GetSocketLocation(TEXT("head")) + FVector(0.f, 0.f, 6.f);
		FRotator Face(0.f, M->GetComponentRotation().Yaw + 90.f + GQAPersonYaw, 0.f);
		// (the scene cameras' own eye point and facing where the body has one: the people stand at any yaw to their mesh)
		FVector Eye, FaceDir; float Sc = 1.f;
		if (LGUE3::EyePoint(Body, Eye, FaceDir, Sc) && FaceDir.Size2D() > 0.2f) { Aim = Eye; Face = FRotator(0.f, FaceDir.Rotation().Yaw + GQAPersonYaw, 0.f); }
		const FVector From = Aim + Face.Vector() * GQAPersonDist + FVector(0.f, 0.f, GQAPersonUp);
		ACameraActor* Cam = GQAPersonCam.Get();
		if (!Cam) { Cam = A->GetWorld()->SpawnActor<ACameraActor>(From, (Aim - From).Rotation()); GQAPersonCam = Cam; if (Cam) Cam->Tags.Add(TEXT("LGQAStill")); }
		if (!Cam) return false;
		Cam->SetActorLocationAndRotation(From, (Aim - From).Rotation());
		Cam->GetCameraComponent()->SetFieldOfView(30.f);
		Cam->GetCameraComponent()->SetConstraintAspectRatio(false);
		if (Pc->GetViewTarget() != Cam) Pc->SetViewTarget(Cam);
		return true;
	}
}

void ULGTouchWidget::PollQA(ALGCharacter* A)
{
	QAPersonCam(A);
	const double T = FPlatformTime::Seconds();
	const FString CmdFile = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("TouchUxQA.cmd")), AckFile = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("TouchUxQA.ack"));
	auto Ack = [&](const FString& Line) { FFileHelper::SaveStringToFile(Line + TEXT("\n"), *AckFile, FFileHelper::EEncodingOptions::AutoDetect, &IFileManager::Get(), FILEWRITE_Append); };
	// the head shots' orbit (world time, so a fixed time step gives the same turn every run) and the clip's frames
	// (a still lens keeps its place on the head from frame to frame: the idle sways him out of a fixed frame)
	if (bQAFollow && QAOrbitT0 < 0.0 && A && QACam.IsValid()) QAHeadCam(A, QAFollowYaw, QAOrbitDist, QAOrbitUp, QACam->GetCameraComponent()->FieldOfView);
	if (bQARefCam && A && QACam.IsValid()) QARefCam(A);
	if (QAOrbitT0 >= 0.0 && A && A->GetWorld())
	{
		const float K = QAOrbitSecs > 0.f ? FMath::Clamp(static_cast<float>((A->GetWorld()->GetTimeSeconds() - QAOrbitT0) / QAOrbitSecs), 0.f, 1.f) : 1.f;
		QAHeadCam(A, QAOrbitYaw0 + QAOrbitTurn * K, QAOrbitDist, QAOrbitUp, QACam.IsValid() ? QACam->GetCameraComponent()->FieldOfView : 35.f);
		if (K >= 1.f) QAOrbitT0 = -1.0;
	}
	// where his head is on screen (pixels) and how tall, for cropping it out of a shot at the size a player sees it
	auto HeadPx = [&]() -> FString
	{
		const APlayerController* P0 = GetOwningPlayer();
		FVector2D S0, S1;
		if (!A || !A->GetMesh() || !P0) return TEXT("head_px=-1,-1 head_h=0");
		const FVector H0 = A->GetMesh()->GetSocketLocation(TEXT("head"));
		const bool bOk = P0->ProjectWorldLocationToScreen(H0 + FVector(0.f, 0.f, 9.f), S0) && P0->ProjectWorldLocationToScreen(H0 + FVector(0.f, 0.f, 33.f), S1);
		return bOk ? FString::Printf(TEXT("head_px=%.0f,%.0f head_h=%.0f"), S0.X, S0.Y, FMath::Abs(S0.Y - S1.Y)) : FString(TEXT("head_px=-1,-1 head_h=0"));
	};
	if (!QAShotSpeaker.IsEmpty() && A && A->GetWorld())
	{
		const ALGGameMode* GM = Cast<ALGGameMode>(A->GetWorld()->GetAuthGameMode());
		const ALGChapterDirector* Dir = GM ? GM->GetDirector() : nullptr;
		const FLGLine* L = Dir ? Dir->CurrentLine() : nullptr;
		const double Now = A->GetWorld()->GetTimeSeconds();
		if (L && L->Speaker == QAShotSpeaker) { if (QAShotSince < 0.0) QAShotSince = Now; }
		else if (QAShotSince >= 0.0 && Now - QAShotSince < QAShotDelay) QAShotSince = -1.0;
		if (QAShotSince >= 0.0 && Now - QAShotSince >= QAShotDelay && !FScreenshotRequest::IsScreenshotRequested() && QAClipLeft == 0)
		{
			FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("QAShots"), QAShotName + TEXT(".png")), false, false);
			Ack(FString::Printf(TEXT("shot_on done %s speaker=%s %s"), *QAShotName, *QAShotSpeaker, *HeadPx()));
			QAShotSpeaker.Reset();
			QAShotSince = -1.0;
		}
	}
	if (QAClipLeft > 0 && ++QAClipTick >= QAClipEvery && !FScreenshotRequest::IsScreenshotRequested())
	{
		QAClipTick = 0;
		FScreenshotRequest::RequestScreenshot(FPaths::Combine(QAClipDir, FString::Printf(TEXT("f_%04d.png"), ++QAClipN)), true, false);
		if (--QAClipLeft == 0) Ack(FString::Printf(TEXT("clip done frames=%d dir=%s"), QAClipN, *QAClipDir));
	}
	// 'head_motion': one sample a frame, then the numbers (all rotations as turns from one frame to the next, degrees):
	// step = how far it turned in a frame (mean, 95th percentile, most); jerk = how much that turn changed from the frame
	// before (a smooth sway keeps it small beside its step, a shake does not); range = the furthest it stood from its
	// middle. apart = the head mesh's own head, neck_01, neck_02 and spine_05 against the body's, cm and degrees
	if (QAMotionLeft > 0 && A && A->GetMesh() && (!bQAMotionFoe || QAMotionWho.IsValid()))
	{
		ACharacter* Who = bQAMotionFoe ? QAMotionWho.Get() : A;
		USkeletalMeshComponent* Body = Who->GetMesh();
		USkeletalMeshComponent* FaceMesh = nullptr;
		if (!bQAMotionFoe)
			for (UActorComponent* AC : A->GetComponentsByTag(USkeletalMeshComponent::StaticClass(), TEXT("MetaFace"))) if ((FaceMesh = Cast<USkeletalMeshComponent>(AC)) != nullptr) break;
		const FTransform HeadCS = Body->GetSocketTransform(TEXT("head"), RTS_Component), ChestCS = Body->GetSocketTransform(TEXT("spine_04"), RTS_Component), HeadW = Body->GetSocketTransform(TEXT("head"), RTS_World);
		QAMoHeadChest.Add((ChestCS.GetRotation().Inverse() * HeadCS.GetRotation()).GetNormalized());
		QAMoHeadCS.Add(HeadCS.GetRotation());
		QAMoHeadW.Add(HeadW.GetRotation());
		QAMoHeadLoc.Add(HeadW.GetLocation());
		QAMoActor.Add(Who->GetActorQuat());
		const APlayerController* P0 = GetOwningPlayer();
		QAMoCam.Add(P0 && P0->PlayerCameraManager ? P0->PlayerCameraManager->GetCameraRotation().Quaternion() : FQuat::Identity);
		QAMoCamLoc.Add(P0 && P0->PlayerCameraManager ? P0->PlayerCameraManager->GetCameraLocation() : FVector::ZeroVector);
		QAMoDt.Add(A->GetWorld() ? A->GetWorld()->GetDeltaSeconds() : 0.f);
		{
			// (what plays: the montage on top, if any, and how fast he moves)
			const UAnimInstance* BodyAnim = Body->GetAnimInstance();
			const UAnimMontage* Mo = BodyAnim ? BodyAnim->GetCurrentActiveMontage() : nullptr;
			QAMoWhat.Add(FString::Printf(TEXT("%s,%.0f"), Mo ? *Mo->GetName() : TEXT("-"), Who->GetVelocity().Size2D()));
		}
		float Cm = 0.f, Deg = 0.f;
		if (FaceMesh && Cast<ULGHeadAnimInstance>(FaceMesh->GetAnimInstance()))
			for (const TCHAR* Shared : { TEXT("head"), TEXT("neck_01"), TEXT("neck_02"), TEXT("spine_05") })
				if (FaceMesh->GetBoneIndex(Shared) != INDEX_NONE)
				{
					const FTransform Fw = FaceMesh->GetSocketTransform(Shared, RTS_World), Bw = Body->GetSocketTransform(Shared, RTS_World);
					Cm = FMath::Max(Cm, static_cast<float>(FVector::Dist(Fw.GetLocation(), Bw.GetLocation())));
					Deg = FMath::Max(Deg, static_cast<float>(FMath::RadiansToDegrees(Fw.GetRotation().AngularDistance(Bw.GetRotation()))));
				}
		QAMoApartCm.Add(Cm);
		QAMoApartDeg.Add(Deg);
		QAMoBeard.Add(FaceMesh && FaceMesh->GetBoneIndex(TEXT("beard_03")) != INDEX_NONE ? HeadW.InverseTransformPositionNoScale(FaceMesh->GetSocketLocation(TEXT("beard_03"))) : FVector::ZeroVector);
		if (--QAMotionLeft == 0)
		{
			const auto Pct = [](TArray<double> V, double P) { if (V.Num() == 0) return 0.0; V.Sort(); return V[FMath::Clamp(FMath::RoundToInt32(P * (V.Num() - 1)), 0, V.Num() - 1)]; };
			const auto Mean = [](const TArray<double>& V) { double S = 0.0; for (const double X : V) S += X; return V.Num() ? S / V.Num() : 0.0; };
			const auto Turns = [&](const TArray<FQuat>& Q) -> FString
			{
				TArray<double> Step, Jerk, Off;
				FVector Was = FVector::ZeroVector;
				FQuat Mid = Q.Num() ? Q[0] : FQuat::Identity;
				FVector4 Sum(0, 0, 0, 0);
				for (const FQuat& X : Q) { const double S = (X | Mid) < 0.0 ? -1.0 : 1.0; Sum += FVector4(X.X * S, X.Y * S, X.Z * S, X.W * S); }
				Mid = FQuat(Sum.X, Sum.Y, Sum.Z, Sum.W).GetNormalized();
				for (int32 I = 0; I < Q.Num(); ++I)
				{
					Off.Add(FMath::RadiansToDegrees(Q[I].AngularDistance(Mid)));
					if (I == 0) continue;
					FQuat D = (Q[I - 1].Inverse() * Q[I]).GetNormalized();
					if (D.W < 0.0) D = FQuat(-D.X, -D.Y, -D.Z, -D.W);
					const FVector W = D.ToRotationVector() * (180.0 / UE_DOUBLE_PI);
					Step.Add(W.Size());
					if (I > 1) Jerk.Add((W - Was).Size());
					Was = W;
				}
				return FString::Printf(TEXT("step %.3f/%.3f/%.3f jerk %.3f/%.3f range %.2f"), Mean(Step), Pct(Step, 0.95), Pct(Step, 1.0), Mean(Jerk), Pct(Jerk, 0.95), Pct(Off, 1.0));
			};
			const auto Moves = [&](const TArray<FVector>& V) -> FString
			{
				TArray<double> Step, Jerk, Off;
				FVector Mid = FVector::ZeroVector, Was = FVector::ZeroVector;
				for (const FVector& X : V) Mid += X;
				if (V.Num()) Mid /= V.Num();
				for (int32 I = 0; I < V.Num(); ++I)
				{
					Off.Add(FVector::Dist(V[I], Mid));
					if (I == 0) continue;
					const FVector D = V[I] - V[I - 1];
					Step.Add(D.Size());
					if (I > 1) Jerk.Add((D - Was).Size());
					Was = D;
				}
				return FString::Printf(TEXT("step %.3f/%.3f/%.3f jerk %.3f/%.3f range %.2f"), Mean(Step), Pct(Step, 0.95), Pct(Step, 1.0), Mean(Jerk), Pct(Jerk, 0.95), Pct(Off, 1.0));
			};
			// (and every frame to Saved/QAShots/head_motion_<name>.csv: the head against the actor and against the chest
			// as yaw, pitch, roll from the first frame, its height, the beard's last bone in the head's frame)
			{
				FString Csv = TEXT("frame,head_actor_yaw,head_actor_pitch,head_actor_roll,head_chest_yaw,head_chest_pitch,head_chest_roll,head_x,head_y,head_z,beard_x,beard_y,beard_z,montage,speed\n");
				for (int32 I = 0; I < QAMoHeadCS.Num(); ++I)
				{
					const FRotator Ra = (QAMoHeadCS[0].Inverse() * QAMoHeadCS[I]).Rotator(), Rc = (QAMoHeadChest[0].Inverse() * QAMoHeadChest[I]).Rotator();
					const FVector Hl = QAMoHeadLoc[I] - QAMoHeadLoc[0];
					Csv += FString::Printf(TEXT("%d,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%s\n"), I, Ra.Yaw, Ra.Pitch, Ra.Roll, Rc.Yaw, Rc.Pitch, Rc.Roll, Hl.X, Hl.Y, Hl.Z, QAMoBeard[I].X, QAMoBeard[I].Y, QAMoBeard[I].Z, *QAMoWhat[I]);
				}
				FFileHelper::SaveStringToFile(Csv, *FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("QAShots"), FString::Printf(TEXT("head_motion_%s.csv"), *QAMotionName)));
			}
			TArray<double> Cms, Degs, Dts;
			for (const float X : QAMoApartCm) Cms.Add(X);
			for (const float X : QAMoApartDeg) Degs.Add(X);
			for (const float X : QAMoDt) Dts.Add(X);
			Ack(FString::Printf(TEXT("head_motion done name=%s frames=%d dt=%.4f own_pose=%d | head_from_chest deg: %s | head_in_actor deg: %s | head_world deg: %s | actor deg: %s | camera deg: %s | camera cm: %s | head cm: %s | beard_03_in_head cm: %s | apart cm mean %.4f max %.4f deg max %.4f"),
				*QAMotionName, QAMoHeadCS.Num(), Mean(Dts), FaceMesh && Cast<ULGHeadAnimInstance>(FaceMesh->GetAnimInstance()) != nullptr,
				*Turns(QAMoHeadChest), *Turns(QAMoHeadCS), *Turns(QAMoHeadW), *Turns(QAMoActor), *Turns(QAMoCam), *Moves(QAMoCamLoc), *Moves(QAMoHeadLoc), *Moves(QAMoBeard), Mean(Cms), Pct(Cms, 1.0), Pct(Degs, 1.0)));
		}
	}
	// EYE watch ('eye_watch'): every frame for 5 s Arin walks on (the stick forward, as a player would hold it) while
	// the gate drags the real EYE button over adb: how far the camera turned from his way while EYE was held, how far his
	// running heading strayed from that way, and how long after the lift the camera was home (within 2 degrees)
	if (EyeWatchUntil > 0.0 && A)
	{
		const LGCore::FreeLook::Orbit& O = A->GetFreeLook();
		const float CtlYaw = A->GetController() ? static_cast<float>(A->GetController()->GetControlRotation().Yaw) : 0.f;
		if (O.Held())
		{
			++EyeHeldFrames;
			EyeWay = O.MoveYaw();
			EyeMaxOff = FMath::Max(EyeMaxOff, FMath::Abs(LGCore::FreeLook::Wrap(CtlYaw - EyeWay)));
			EyeTurned += FMath::Abs(LGCore::FreeLook::Wrap(CtlYaw - EyeLastYaw));
			const FVector V = A->GetVelocity();
			if (V.Size2D() > 150.f)
			{
				++EyeMovingFrames;
				const FVector2D MI = A->GetMoveInput();
				const float Want = EyeWay + (MI.IsNearlyZero(0.1f) ? 0.f : FMath::RadiansToDegrees(FMath::Atan2(static_cast<float>(MI.X), static_cast<float>(MI.Y))));
				EyeHeadingErr = FMath::Max(EyeHeadingErr, FMath::Abs(LGCore::FreeLook::Wrap(static_cast<float>(V.Rotation().Yaw) - Want)));
			}
			bEyeWasHeld = true;
		}
		else if (bEyeWasHeld && EyeReleasedAt < 0.0) EyeReleasedAt = T;
		if (EyeReleasedAt > 0.0 && EyeHomeAt < 0.0 && !O.Active() && FMath::Abs(LGCore::FreeLook::Wrap(CtlYaw - EyeWay)) < 2.f) EyeHomeAt = T;
		EyeLastYaw = CtlYaw;
		if (T >= EyeWatchUntil)
		{
			EyeWatchUntil = -1.0;
			A->BotMove(FVector2D::ZeroVector);
			Ack(FString::Printf(TEXT("eye_watch held_frames=%d max_off=%.1f turned=%.0f moving_frames=%d heading_err=%.1f released=%d return_s=%.2f home_off=%.1f presses=%d active=%d"),
				EyeHeldFrames, EyeMaxOff, EyeTurned, EyeMovingFrames, EyeHeadingErr, EyeReleasedAt > 0.0 ? 1 : 0, EyeHomeAt > 0.0 && EyeReleasedAt > 0.0 ? EyeHomeAt - EyeReleasedAt : -1.0,
				FMath::Abs(LGCore::FreeLook::Wrap(CtlYaw - EyeWay)), EyePresses, O.Active() ? 1 : 0));
		}
		else A->BotMove(FVector2D(0.f, 1.f));
	}
	// a command that waits for its result (the close burn: the wall's state a second after FIRE)
	if (QAPending > 0.0 && T >= QAPending && A)
	{
		QAPending = -1.0;
		if (QAPendingCmd == TEXT("closeburn"))
		{
			int32 Burnt = 0, Scorched = 0, Tiles = 0;
			for (TActorIterator<ALGThornSeal> It(A->GetWorld()); It; ++It) { ++Tiles; Burnt += It->IsDone(); Scorched += It->IsScorched(); }
			Ack(FString::Printf(TEXT("closeburn walls=%d burnt=%d scorched=%d surges=%d"), Tiles, Burnt, Scorched, A->GetSurgeFlames()));
		}
		// (the slowed FIRE back to full speed)
		if (QAPendingCmd == TEXT("fire_slow")) { UGameplayStatics::SetGlobalTimeDilation(A->GetWorld(), 1.f); Ack(TEXT("fire_slow done")); }
		else if (QAPendingCmd == TEXT("autorun_wall"))
		{
			float Dist = -1.f;
			{ TActorIterator<ALGThornSeal> It(A->GetWorld()); if (It) Dist = static_cast<float>(FVector::Dist2D(It->GetActorLocation(), A->GetActorLocation())); }
			Ack(FString::Printf(TEXT("autorun_wall dist_cm=%.0f running=%d cancel=%s"), Dist, AutoRunM.Running(), UTF8_TO_TCHAR(LGCore::Auto::CancelName(AutoRunM.LastCancel()))));
		}
		return;
	}
	if (T < QANextPoll) return;
	QANextPoll = T + 0.4;
	FString Cmd;
	if (!A || !FPaths::FileExists(CmdFile) || !FFileHelper::LoadFileToString(Cmd, *CmdFile)) return;
	IFileManager::Get().Delete(*CmdFile);
	Cmd = Cmd.TrimStartAndEnd();
	const APlayerController* PC = GetOwningPlayer();
	ALGHUD* Hud = PC ? Cast<ALGHUD>(PC->GetHUD()) : nullptr;
	ULGProgressSubsystem* Prog = GetWorld() ? GetWorld()->GetSubsystem<ULGProgressSubsystem>() : nullptr;
	ULGComboComponent* Combo = A->GetCombo();
	if (Cmd == TEXT("face_open"))
	{
		// the gate stage spawns Arin about 1 m in front of the briar wall facing it: turn him (and the camera) 180 degrees from
		// the wall, onto the open lane, so a run has room (the auto-run bots start from here)
		ALGThornSeal* Wall = nullptr;
		{ TActorIterator<ALGThornSeal> It(A->GetWorld()); if (It) Wall = *It; }
		if (!Wall) { Ack(TEXT("face_open no wall in this map")); return; }
		// the clearest way: every 30 degrees, how far the run's own probe stays clear (240 .. 1440 cm ahead); the longest wins
		float BestYaw = 0.f, BestClear = -1.f;
		FString Why0;
		for (int32 K = 0; K < 12; ++K)
		{
			const float Yaw = K * 30.f;
			float Clear = 0.f;
			for (float D = 240.f; D <= 1440.f; D += 240.f)
			{
				LGCore::Auto::ECancel W2;
				if (RunProbe(A, W2, Yaw, D)) { if (Clear == 0.f) Why0 += FString::Printf(TEXT("%d:%s "), static_cast<int32>(Yaw), UTF8_TO_TCHAR(LGCore::Auto::CancelName(W2))); break; }
				Clear = D;
			}
			if (Clear > BestClear) { BestClear = Clear; BestYaw = Yaw; }
		}
		const FRotator Face(0.f, BestYaw, 0.f);
		A->SetActorRotation(Face);
		if (AController* Ctl = A->GetController()) Ctl->SetControlRotation(Face);
		Ack(FString::Printf(TEXT("face_open yaw=%.0f ctl_yaw=%.0f clear_cm=%.0f wall_cm=%.0f blocked_at_240=%s"), Face.Yaw, A->GetController() ? A->GetController()->GetControlRotation().Yaw : -999.f, BestClear, FVector::Dist2D(Wall->GetActorLocation(), A->GetActorLocation()), *Why0.Replace(TEXT(" "), TEXT("_"))));
	}
	else if (Cmd == TEXT("attack_keep")) { bQAKeepAttack = true; Ack(TEXT("attack_keep")); }
	else if (Cmd == TEXT("attack_unlock")) { bQAKeepAttack = false; AutoAtk.Stop(LGCore::Auto::ECancel::Gesture); Ack(TEXT("attack_unlock")); }
	else if (Cmd == TEXT("ember")) { A->UnlockFire(); A->ResetFireCooldown(); Ack(TEXT("ember fire unlocked")); }
	// every move the stones sell open, as for the move bot (the showcase needs the Ember Cyclone in Chapter One)
	// slot <name> 0|1: a material slot of his body hidden or shown (which slot a hole or a patch belongs to)
	else if (Cmd.StartsWith(TEXT("slot ")))
	{
		TArray<FString> P;
		Cmd.ParseIntoArrayWS(P);
		const bool bOn = P.IsValidIndex(2) && FCString::Atoi(*P[2]) != 0;
		const int32 N = P.IsValidIndex(1) && A->GetMesh() ? LG::ShowSlots(A->GetMesh(), { P[1] }, bOn) : 0;
		Ack(FString::Printf(TEXT("slot %s %d sections=%d"), P.IsValidIndex(1) ? *P[1] : TEXT("?"), bOn, N));
	}
	else if (Cmd == TEXT("unlock_all") && Prog) { Prog->UnlockAll(); Ack(TEXT("unlock_all done")); }
	else if (Cmd == TEXT("fury_full") && Combo) { Combo->AddFury(Prog ? Prog->FuryMax() : 100.f); Ack(FString::Printf(TEXT("fury_full meter=%.0f"), Combo->GetFury())); }
	else if (Cmd == TEXT("fury") && Combo) { const bool bOk = Combo->ActivateFury(); Ack(FString::Printf(TEXT("fury activated=%d time=%.1f toasts=%d"), bOk, Combo->GetFuryTime(), Prog ? Prog->Toasts.Num() : -1)); }
	// FIRE, then the world at 5 % speed for 5 s of real time, so the 0.6 s flame stays on screen for the gate's
	// frames (an adb screenshot lands a second after the press)
	else if (Cmd == TEXT("fire_slow"))
	{
		A->ResetFireCooldown(); A->BotPress(TEXT("IA_Surge")); A->BotRelease(TEXT("IA_Surge"));
		UGameplayStatics::SetGlobalTimeDilation(A->GetWorld(), 0.05f);
		Ack(FString::Printf(TEXT("fire_slow surges=%d edge_flash=%.2f"), A->GetSurgeFlames(), Prog ? Prog->Flash[3] : -1.f));
		QAPending = T + 5.0;
		QAPendingCmd = Cmd;
		return;
	}
	else if (Cmd == TEXT("fire")) { A->ResetFireCooldown(); A->BotPress(TEXT("IA_Surge")); A->BotRelease(TEXT("IA_Surge")); Ack(FString::Printf(TEXT("fire surges=%d edge_flash=%.2f"), A->GetSurgeFlames(), Prog ? Prog->Flash[3] : -1.f)); }
	else if (Cmd == TEXT("stone"))
	{
		if (Prog) Prog->AddSap(120);
		if (Hud) Hud->OpenMenu();
		Ack(FString::Printf(TEXT("stone open=%d"), Hud && Hud->GetWidget() ? Hud->GetWidget()->IsMenuOpen() : -1));
	}
	else if (Cmd == TEXT("stone_close")) { if (Hud) Hud->CloseMenu(); Ack(TEXT("stone_close")); }
	// evidence on a Mac or a phone: a screenshot with the UI (Saved/QAShots/<name>.png), free look held at an angle
	// (the EYE disc shows pressed: the same action a finger sends), the warp, and a close lens on Arin's face
	else if (Cmd == TEXT("view"))
	{
		// what the lens is on: the view target and the camera's place (QA of person_cam)
		const APlayerController* Pc = A ? Cast<APlayerController>(A->GetController()) : nullptr;
		const APlayerCameraManager* Cm = Pc ? Pc->PlayerCameraManager : nullptr;
		Ack(FString::Printf(TEXT("view target=%s cam=%s rot=%s"), Pc ? *GetNameSafe(Pc->GetViewTarget()) : TEXT("-"), Cm ? *Cm->GetCameraLocation().ToCompactString() : TEXT("-"), Cm ? *Cm->GetCameraRotation().ToCompactString() : TEXT("-")));
	}
	else if (Cmd.StartsWith(TEXT("shot ")))
	{
		const FString Path = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("QAShots"), Cmd.Mid(5).TrimStartAndEnd() + TEXT(".png"));
		FScreenshotRequest::RequestScreenshot(Path, true, false);
		Ack(FString::Printf(TEXT("shot %s %s"), *Path, *HeadPx()));
	}
	// the head's fixed shots (feat/arin-v7)
	else if (Cmd.StartsWith(TEXT("shotc ")))
	{
		const FString Path = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("QAShots"), Cmd.Mid(6).TrimStartAndEnd() + TEXT(".png"));
		FScreenshotRequest::RequestScreenshot(Path, false, false);
		Ack(FString::Printf(TEXT("shotc %s %s"), *Path, *HeadPx()));
	}
	else if (Cmd.StartsWith(TEXT("person_cam ")))
	{
		TArray<FString> P;
		Cmd.ParseIntoArrayWS(P);
		GQAPerson = P.IsValidIndex(1) && P[1] != TEXT("off") ? P[1] : FString();
		GQAPersonDist = P.IsValidIndex(2) ? FCString::Atof(*P[2]) : 80.f; GQAPersonYaw = P.IsValidIndex(3) ? FCString::Atof(*P[3]) : 0.f; GQAPersonUp = P.IsValidIndex(4) ? FCString::Atof(*P[4]) : 0.f;
		const bool bOk = QAPersonCam(A);
		if (GQAPerson.IsEmpty())
			if (APlayerController* Pc = A ? Cast<APlayerController>(A->GetController()) : nullptr) Pc->SetViewTarget(A);
		{ const AActor* B = GQAPerson.IsEmpty() ? nullptr : LGUE3::SpeakerBody(A->GetWorld(), GQAPerson); FVector E(0), F(0); float Sc = 1.f; const bool bEye = B && LGUE3::EyePoint(B, E, F, Sc);
			Ack(FString::Printf(TEXT("person_cam %s ok=%d body=%s at %s eye=%d %s face %s"), *GQAPerson, bOk, *GetNameSafe(B), B ? *B->GetActorLocation().ToCompactString() : TEXT("-"), bEye, *E.ToCompactString(), *F.ToCompactString())); }
	}
	else if (Cmd.StartsWith(TEXT("shot_on ")))
	{
		TArray<FString> P;
		Cmd.ParseIntoArrayWS(P);
		if (P.Num() >= 4) { QAShotSpeaker = P[1]; QAShotDelay = FCString::Atof(*P[2]); QAShotName = P[3]; QAShotSince = -1.0; }
		Ack(FString::Printf(TEXT("shot_on armed speaker=%s after=%.1f name=%s"), *QAShotSpeaker, QAShotDelay, *QAShotName));
		return;
	}
	else if (Cmd.StartsWith(TEXT("head_cam")) || Cmd.StartsWith(TEXT("head_orbit")) || Cmd.StartsWith(TEXT("body_cam")))
	{
		// (body_cam: the same lens held to his body, the base of the neck and the way the actor faces, not to his head: a
		// nod or a turn of the head then shows against the chest and the mantle instead of taking the lens with it)
		TArray<FString> P;
		Cmd.ParseIntoArrayWS(P);
		auto Num = [&P](int32 I, float D) { return P.IsValidIndex(I) ? FCString::Atof(*P[I]) : D; };
		bQABodyCam = P[0] == TEXT("body_cam");
		bQARefCam = false;
		const bool bStill = P[0] == TEXT("head_cam") || bQABodyCam;
		QAAimZ = Num(bStill ? 5 : 7, 2.f);
		if (bStill)
		{
			QAOrbitT0 = -1.0;
			QAFollowYaw = Num(1, 0.f); QAOrbitDist = Num(2, 70.f); QAOrbitUp = Num(3, 0.f);
			bQAFollow = true;
			QAHeadCam(A, QAFollowYaw, QAOrbitDist, QAOrbitUp, Num(4, 35.f));
		}
		else
		{
			QAOrbitSecs = Num(1, 10.f); QAOrbitDist = Num(2, 70.f); QAOrbitUp = Num(3, 0.f); QAOrbitYaw0 = Num(5, 0.f); QAOrbitTurn = Num(6, 360.f);
			bQAFollow = false;
			QAHeadCam(A, QAOrbitYaw0, QAOrbitDist, QAOrbitUp, Num(4, 35.f));
			QAOrbitT0 = A->GetWorld()->GetTimeSeconds();
		}
		Ack(FString::Printf(TEXT("%s cam=%d head=%s"), *P[0], QACam.IsValid(), A->GetMesh() ? *A->GetMesh()->GetSocketLocation(TEXT("head")).ToCompactString() : TEXT("?")));
	}
	else if (Cmd.StartsWith(TEXT("ref_cam ")))
	{
		// ref_cam <px py pz> <dx dy dz> <ux uy uz> <horizontal fov>: see QARefCam
		TArray<FString> P;
		Cmd.ParseIntoArrayWS(P);
		auto Num = [&P](int32 I, float D) { return P.IsValidIndex(I) ? FCString::Atof(*P[I]) : D; };
		QARefPos = FVector(Num(1, 0.f), Num(2, -2.f), Num(3, 1.6f));
		QARefDir = FVector(Num(4, 0.f), Num(5, 1.f), Num(6, 0.f));
		QARefUp = FVector(Num(7, 0.f), Num(8, 0.f), Num(9, 1.f));
		QARefFov = Num(10, 35.f);
		QARefOwnPose = Num(11, 1.f) > 0.5f;
		QAOrbitT0 = -1.0; bQAFollow = false; bQABodyCam = false; bQARefCam = true;
		QARefCam(A);
		FString Poses;
		if (USkeletalMeshComponent* Bm = A->GetMesh())
		{
			const int32 Bi = Bm->GetBoneIndex(TEXT("head"));
			if (Bi != INDEX_NONE && Bm->GetSkeletalMeshAsset())
			{
				const FTransform Rb = FAnimationRuntime::GetComponentSpaceTransformRefPose(Bm->GetSkeletalMeshAsset()->GetRefSkeleton(), Bi);
				Poses = FString::Printf(TEXT(" body_ref=%s/%s"), *Rb.GetLocation().ToCompactString(), *Rb.Rotator().ToCompactString());
			}
			const TArray<UActorComponent*> Faces = A->GetComponentsByTag(USkeletalMeshComponent::StaticClass(), TEXT("MetaFace"));
			if (const USkeletalMeshComponent* Fm = Faces.Num() > 0 ? Cast<USkeletalMeshComponent>(Faces[0]) : nullptr)
			{
				const USkeletalMesh* Fa = Fm->GetSkeletalMeshAsset();
				const int32 Fi = Fa ? Fa->GetRefSkeleton().FindBoneIndex(TEXT("head")) : INDEX_NONE;
				if (Fi != INDEX_NONE)
				{
					const FTransform Rf = FAnimationRuntime::GetComponentSpaceTransformRefPose(Fa->GetRefSkeleton(), Fi);
					Poses += FString::Printf(TEXT(" head_ref=%s/%s"), *Rf.GetLocation().ToCompactString(), *Rf.Rotator().ToCompactString());
				}
			}
		}
		Ack(FString::Printf(TEXT("ref_cam cam=%d fov=%.2f own_pose=%d at=%s%s"), QACam.IsValid(), QARefFov, QARefOwnPose, QACam.IsValid() ? *QACam->GetActorLocation().ToCompactString() : TEXT("?"), *Poses));
	}
	else if (Cmd.StartsWith(TEXT("mark")))
	{
		// mark <0..1>: hold the forehead mark's glow there (mark -1 lets the game drive it again); mark_stat: what it is
		// now and what lights it; mark_hp <share>: his health set to that share of its most (the slow pulse runs under 0.3);
		// mark_shrine [m]: he is stood that far (3.5 m) from the nearest shrine's ember, facing it
		TArray<FString> P;
		Cmd.ParseIntoArrayWS(P);
		float Nearest = -1.f;
		FVector NearestAt = FVector::ZeroVector;
		for (const FVector& At : A->GetMarkShrines())
			if (Nearest < 0.f || FVector::Dist(At, A->GetActorLocation()) < Nearest) { Nearest = FVector::Dist(At, A->GetActorLocation()); NearestAt = At; }
		if (P[0] == TEXT("mark_shrine") && Nearest >= 0.f)
		{
			const float Off = (P.IsValidIndex(1) ? FCString::Atof(*P[1]) : 3.5f) * 100.f;
			FVector Dir = (A->GetActorLocation() - NearestAt).GetSafeNormal2D();
			if (Dir.IsNearlyZero()) Dir = FVector(1.f, 0.f, 0.f);
			FVector To = NearestAt + Dir * Off;
			FHitResult Hit;
			if (A->GetWorld()->LineTraceSingleByChannel(Hit, To + FVector(0.f, 0.f, 300.f), To - FVector(0.f, 0.f, 1500.f), ECC_WorldStatic, FCollisionQueryParams(TEXT("QAMark"), false, A))) To.Z = Hit.ImpactPoint.Z;
			To.Z += A->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 4.f;
			A->SetActorLocationAndRotation(To, FRotator(0.f, (-Dir).Rotation().Yaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
			if (AController* Ctl = A->GetController()) Ctl->SetControlRotation(FRotator(-10.f, (-Dir).Rotation().Yaw, 0.f));
			Nearest = FVector::Dist(NearestAt, A->GetActorLocation());
		}
		if (P[0] == TEXT("mark") && P.IsValidIndex(1)) A->MarkGlowForce = FCString::Atof(*P[1]);
		if (P[0] == TEXT("mark_hp") && P.IsValidIndex(1) && A->GetHealth())
		{
			const float Want = FMath::Clamp(FCString::Atof(*P[1]), 0.02f, 1.f) * A->GetHealth()->GetMaxHealth();
			if (Want < A->GetHealth()->GetHealth()) A->GetHealth()->ApplyDamage(A->GetHealth()->GetHealth() - Want); else A->GetHealth()->Heal(Want - A->GetHealth()->GetHealth());
		}
		USkeletalMeshComponent* Fm = nullptr;
		for (UActorComponent* AC : A->GetComponentsByTag(USkeletalMeshComponent::StaticClass(), TEXT("MetaFace"))) if ((Fm = Cast<USkeletalMeshComponent>(AC)) != nullptr) break;
		float OnMaterial = -1.f;
		for (int32 I = 0; Fm && I < Fm->GetNumMaterials(); ++I)
			if (UMaterialInterface* Mat = Fm->GetMaterial(I)) { float Vv = 0.f; if (Mat->GetScalarParameterValue(FHashedMaterialParameterInfo(FName(TEXT("MarkGlow"))), Vv)) OnMaterial = FMath::Max(OnMaterial, Vv); }
		Ack(FString::Printf(TEXT("%s glow=%.3f on_material=%.3f why=[%s] force=%.2f health=%.2f shrines=%d nearest=%.1fm"), *P[0], A->GetMarkGlow(), OnMaterial, *A->MarkGlowWhy().TrimEnd(), A->MarkGlowForce,
			A->GetHealth() ? A->GetHealth()->GetFraction() : -1.f, A->GetMarkShrines().Num(), Nearest / 100.f));
	}
	else if (Cmd.StartsWith(TEXT("clip_closes ")))
	{
		// clip_closes <asset path>: does that clip end where it begins (LGAnim::ClipCloses; the log has its numbers)
		const FString Path = Cmd.Mid(12).TrimStartAndEnd();
		Ack(FString::Printf(TEXT("clip_closes %s = %d"), *Path, LGAnim::ClipCloses(Path)));
	}
	else if (Cmd.StartsWith(TEXT("foe_cam")))
	{
		// foe_cam [cm]: a still lens that far in front of the nearest living foe that stands in an idle (any living foe if
		// none does), level with its chest, for a clip of its stance
		TArray<FString> P;
		Cmd.ParseIntoArrayWS(P);
		const float Dist = P.IsValidIndex(1) ? FCString::Atof(*P[1]) : 320.f;
		ALGEnemy* Pick = nullptr;
		bool bPickIdle = false;
		float Near = 0.f;
		for (TActorIterator<ALGEnemy> It(A->GetWorld()); It; ++It)
		{
			if (It->IsDead() || !It->GetMesh()) continue;
			const UAnimInstance* Fa = It->GetMesh()->GetAnimInstance();
			const UAnimMontage* Fm = Fa ? Fa->GetCurrentActiveMontage() : nullptr;
			const UAnimSequenceBase* Fs = Fm && Fm->SlotAnimTracks.Num() && Fm->SlotAnimTracks[0].AnimTrack.AnimSegments.Num() ? Fm->SlotAnimTracks[0].AnimTrack.AnimSegments[0].GetAnimReference() : nullptr;
			const bool bIdle = Fs && Fs->GetName().Contains(TEXT("Idle"));
			const float D = static_cast<float>(FVector::Dist(It->GetActorLocation(), A->GetActorLocation()));
			if (!Pick || (bIdle && !bPickIdle) || (bIdle == bPickIdle && D < Near)) { Pick = *It; bPickIdle = bIdle; Near = D; }
		}
		APlayerController* Pc = Cast<APlayerController>(A->GetController());
		if (!Pick || !Pc) { Ack(TEXT("foe_cam no foe")); return; }
		const FVector Aim = Pick->GetActorLocation() + FVector(0.f, 0.f, 25.f);
		const FVector From = Aim + Pick->GetActorForwardVector() * Dist + Pick->GetActorRightVector() * (Dist * 0.25f) + FVector(0.f, 0.f, 20.f);
		ACameraActor* Cam = QACam.Get();
		if (!Cam) { Cam = A->GetWorld()->SpawnActor<ACameraActor>(From, (Aim - From).Rotation()); QACam = Cam; }
		if (!Cam) { Ack(TEXT("foe_cam no camera")); return; }
		QAOrbitT0 = -1.0; bQAFollow = false; bQARefCam = false;
		Cam->SetActorLocationAndRotation(From, (Aim - From).Rotation());
		Cam->GetCameraComponent()->SetFieldOfView(35.f);
		Cam->GetCameraComponent()->SetConstraintAspectRatio(false);
		if (Pc->GetViewTarget() != Cam) Pc->SetViewTarget(Cam);
		Ack(FString::Printf(TEXT("foe_cam on %s body=%s idle=%d at %.0f cm"), *Pick->GetName(), Pick->GetMesh()->GetSkeletalMeshAsset() ? *Pick->GetMesh()->GetSkeletalMeshAsset()->GetName() : TEXT("-"), bPickIdle, Near));
	}
	else if (Cmd == TEXT("foes"))
	{
		// every living foe within 80 m: its body, its state, how fast it moves, and the clip on top of its animation with
		// that clip's own length and the rate it is played at (a hero body's idle under the stance's key: is it sped up?)
		FString Line = TEXT("foes");
		int32 N = 0;
		for (TActorIterator<ALGEnemy> It(A->GetWorld()); It; ++It)
		{
			if (It->IsDead() || !It->GetMesh() || FVector::Dist(It->GetActorLocation(), A->GetActorLocation()) > 8000.f) continue;
			const UAnimInstance* Fa = It->GetMesh()->GetAnimInstance();
			const UAnimMontage* Fm = Fa ? Fa->GetCurrentActiveMontage() : nullptr;
			const UAnimSequenceBase* Fs = Fm && Fm->SlotAnimTracks.Num() && Fm->SlotAnimTracks[0].AnimTrack.AnimSegments.Num() ? Fm->SlotAnimTracks[0].AnimTrack.AnimSegments[0].GetAnimReference() : nullptr;
			Line += FString::Printf(TEXT(" | %s body=%s state=%d speed=%.0f at=%.0fcm clip=%s clip_s=%.2f rate=%.2f pos=%.2f loops=%d"), *It->GetName(),
				It->GetMesh()->GetSkeletalMeshAsset() ? *It->GetMesh()->GetSkeletalMeshAsset()->GetName() : TEXT("-"), static_cast<int32>(It->GetFoeState()), It->GetVelocity().Size2D(),
				FVector::Dist(It->GetActorLocation(), A->GetActorLocation()), Fs ? *Fs->GetName() : TEXT("-"), Fs ? Fs->GetPlayLength() : 0.f, Fm ? Fa->Montage_GetPlayRate(Fm) : 0.f, Fm ? Fa->Montage_GetPosition(Fm) : 0.f,
				Fm && Fm->SlotAnimTracks.Num() && Fm->SlotAnimTracks[0].AnimTrack.AnimSegments.Num() ? Fm->SlotAnimTracks[0].AnimTrack.AnimSegments[0].LoopingCount : 0);
			++N;
		}
		Ack(Line + FString::Printf(TEXT(" | count=%d"), N));
	}
	else if (Cmd.StartsWith(TEXT("head_motion ")))
	{
		TArray<FString> P;
		Cmd.ParseIntoArrayWS(P);
		QAMotionLeft = FMath::Clamp(P.IsValidIndex(1) ? FCString::Atoi(*P[1]) : 240, 2, 3000);
		QAMotionName = P.IsValidIndex(2) ? P[2] : FString(TEXT("-"));
		bQAMotionFoe = P.IsValidIndex(3) && P[3] == TEXT("foe");
		QAMotionWho.Reset();
		float Near = 0.f;
		if (bQAMotionFoe)
		{
			// (the nearest living foe that stands still: its ready stance is what is being looked at)
			for (TActorIterator<ALGEnemy> It(A->GetWorld()); It; ++It)
			{
				// (one that is in the stance's capture now, on a body with the mannequin's head bone)
				const UAnimInstance* Fa = It->GetMesh() ? It->GetMesh()->GetAnimInstance() : nullptr;
				const UAnimMontage* Fm = Fa ? Fa->GetCurrentActiveMontage() : nullptr;
				const UAnimSequenceBase* Fs = Fm && Fm->SlotAnimTracks.Num() && Fm->SlotAnimTracks[0].AnimTrack.AnimSegments.Num() ? Fm->SlotAnimTracks[0].AnimTrack.AnimSegments[0].GetAnimReference() : nullptr;
				if (!Fs || !Fs->GetName().Contains(TEXT("Idle")) || It->GetMesh()->GetBoneIndex(TEXT("head")) == INDEX_NONE) continue;
				if (!It->IsDead() && It->GetMesh() && It->GetVelocity().Size2D() < 30.f && (!QAMotionWho.IsValid() || FVector::Dist(It->GetActorLocation(), A->GetActorLocation()) < Near))
				{
					QAMotionWho = *It;
					Near = static_cast<float>(FVector::Dist(It->GetActorLocation(), A->GetActorLocation()));
				}
			}
			if (!QAMotionWho.IsValid()) { QAMotionLeft = 0; Ack(TEXT("head_motion no foe in the ready stance")); return; }
		}
		QAMoHeadChest.Reset(); QAMoHeadCS.Reset(); QAMoHeadW.Reset(); QAMoActor.Reset(); QAMoCam.Reset(); QAMoBeard.Reset(); QAMoCamLoc.Reset(); QAMoHeadLoc.Reset(); QAMoApartCm.Reset(); QAMoApartDeg.Reset(); QAMoDt.Reset(); QAMoWhat.Reset();
		Ack(FString::Printf(TEXT("head_motion started frames=%d name=%s who=%s at %.0f cm mesh=%s"), QAMotionLeft, *QAMotionName, bQAMotionFoe ? *QAMotionWho->GetName() : TEXT("Arin"), Near,
			bQAMotionFoe && QAMotionWho->GetMesh()->GetSkeletalMeshAsset() ? *QAMotionWho->GetMesh()->GetSkeletalMeshAsset()->GetName() : TEXT("-")));
		return;
	}
	else if (Cmd.StartsWith(TEXT("clip ")))
	{
		TArray<FString> P;
		Cmd.ParseIntoArrayWS(P);
		QAClipDir = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("QAShots"), P.IsValidIndex(1) ? P[1] : FString(TEXT("clip")));
		IFileManager::Get().MakeDirectory(*QAClipDir, true);
		QAClipLeft = P.IsValidIndex(2) ? FCString::Atoi(*P[2]) : 300;
		QAClipEvery = FMath::Max(1, P.IsValidIndex(3) ? FCString::Atoi(*P[3]) : 1);
		QAClipN = QAClipTick = 0;
		Ack(FString::Printf(TEXT("clip started frames=%d every=%d dir=%s"), QAClipLeft, QAClipEvery, *QAClipDir));
		return;
	}
	else if (Cmd.StartsWith(TEXT("ui ")))
	{
		// every widget on screen seen through (they keep ticking: this poll lives in one) and the HUD's canvas off
		const bool bOn = FCString::Atoi(*Cmd.Mid(3)) != 0;
		int32 N = 0;
		for (TObjectIterator<UUserWidget> It; It; ++It)
			if (It->GetWorld() == GetWorld() && It->IsInViewport()) { It->SetRenderOpacity(bOn ? 1.f : 0.f); ++N; }
		if (Hud) Hud->bShowHUD = bOn;
		// (the touch layer's rings are drawn at their own alpha: it goes see-through as under a menu, and keeps polling)
		bQAHideTouch = !bOn;
		Ack(FString::Printf(TEXT("ui on=%d widgets=%d"), bOn, N));
	}
	else if (Cmd.StartsWith(TEXT("mat ")))
	{
		// mat face|body <parameter> <value> [g b]: a scalar (one number) or a colour (three) on the head's materials or the
		// body's skin, through dynamic instances, for finding a tint without another import
		TArray<FString> P;
		Cmd.ParseIntoArrayWS(P);
		int32 N = 0;
		if (P.Num() >= 4 && A->GetMesh())
		{
			TArray<USkeletalMeshComponent*> Meshes;
			if (P[1] == TEXT("body")) Meshes.Add(A->GetMesh());
			else for (UActorComponent* AC : A->GetComponentsByTag(USkeletalMeshComponent::StaticClass(), TEXT("MetaFace"))) Meshes.Add(Cast<USkeletalMeshComponent>(AC));
			for (USkeletalMeshComponent* M : Meshes)
			{
				if (!M) continue;
				const TArray<FName> Slots = M->GetMaterialSlotNames();
				for (int32 I = 0; I < M->GetNumMaterials(); ++I)
				{
					if (P[1] == TEXT("body") && !(Slots.IsValidIndex(I) && Slots[I] == TEXT("Skin"))) continue;
					// (face:<part> picks the slots whose name holds <part>: face:Eye, face:Hair, face:FaceSkin)
					if (P[1].StartsWith(TEXT("face:")) && !(Slots.IsValidIndex(I) && Slots[I].ToString().Contains(P[1].Mid(5)))) continue;
					UMaterialInstanceDynamic* D = Cast<UMaterialInstanceDynamic>(M->GetMaterial(I));
					if (!D) D = M->CreateDynamicMaterialInstance(I);
					if (!D) continue;
					if (P.Num() >= 6) D->SetVectorParameterValue(FName(*P[2]), FLinearColor(FCString::Atof(*P[3]), FCString::Atof(*P[4]), FCString::Atof(*P[5]), 1.f));
					else D->SetScalarParameterValue(FName(*P[2]), FCString::Atof(*P[3]));
					++N;
				}
			}
		}
		Ack(FString::Printf(TEXT("mat set=%d"), N));
	}
	else if (Cmd.StartsWith(TEXT("exec ")))
	{
		// a console command
		if (GEngine) GEngine->Exec(A->GetWorld(), *Cmd.Mid(5));
		Ack(FString::Printf(TEXT("exec %s"), *Cmd.Mid(5)));
	}
	else if (Cmd.StartsWith(TEXT("cast ")))
	{
		// cast body|face 0|1: that mesh's shadow off or on (which of the two throws a shadow seen on the other)
		TArray<FString> P;
		Cmd.ParseIntoArrayWS(P);
		const bool bOn = P.IsValidIndex(2) && FCString::Atoi(*P[2]) != 0;
		if (P.IsValidIndex(1) && P[1] == TEXT("body")) { if (A->GetMesh()) A->GetMesh()->SetCastShadow(bOn); }
		else for (UActorComponent* AC : A->GetComponentsByTag(USkeletalMeshComponent::StaticClass(), TEXT("MetaFace"))) if (USkeletalMeshComponent* F = Cast<USkeletalMeshComponent>(AC)) F->SetCastShadow(bOn);
		Ack(FString::Printf(TEXT("cast %s %d"), P.IsValidIndex(1) ? *P[1] : TEXT("?"), bOn));
	}
	else if (Cmd.StartsWith(TEXT("face_show ")))
	{
		// the head drawn (1) or not what the body alone looks like at the cut
		const bool bOn = FCString::Atoi(*Cmd.Mid(10)) != 0;
		for (UActorComponent* AC : A->GetComponentsByTag(USkeletalMeshComponent::StaticClass(), TEXT("MetaFace"))) if (USkeletalMeshComponent* F = Cast<USkeletalMeshComponent>(AC)) F->SetVisibility(bOn);
		Ack(FString::Printf(TEXT("face_show %d"), bOn));
	}
	else if (Cmd.StartsWith(TEXT("fx ")))
	{
		const bool bOn = FCString::Atoi(*Cmd.Mid(3)) != 0;
		int32 N = 0;
		TArray<UActorComponent*> Fx;
		A->GetComponents(UFXSystemComponent::StaticClass(), Fx);
		for (UActorComponent* C : Fx) if (UFXSystemComponent* F = Cast<UFXSystemComponent>(C)) { F->SetVisibility(bOn, true); ++N; }
		Ack(FString::Printf(TEXT("fx on=%d systems=%d"), bOn, N));
	}
	else if (Cmd.StartsWith(TEXT("anim_pause ")))
	{
		const bool bPause = FCString::Atoi(*Cmd.Mid(11)) != 0;
		if (A->GetMesh()) A->GetMesh()->bPauseAnims = bPause;
		Ack(FString::Printf(TEXT("anim_pause %d"), bPause));
	}
	else if (Cmd.StartsWith(TEXT("head_pose ")))
	{
		// head_pose <down> <turn>: his head nodded down and turned by these degrees on top of whatever plays (0 0 lets go)
		TArray<FString> P;
		Cmd.ParseIntoArrayWS(P);
		ULGAnimInstance* Body = A->GetMesh() ? Cast<ULGAnimInstance>(A->GetMesh()->GetAnimInstance()) : nullptr;
		if (Body)
		{
			Body->QaHeadPitch = P.IsValidIndex(1) ? FCString::Atof(*P[1]) : 0.f;
			Body->QaHeadYaw = P.IsValidIndex(2) ? FCString::Atof(*P[2]) : 0.f;
		}
		Ack(FString::Printf(TEXT("head_pose ok=%d down=%.0f turn=%.0f"), Body != nullptr, Body ? Body->QaHeadPitch : 0.f, Body ? Body->QaHeadYaw : 0.f));
	}
	else if (Cmd.StartsWith(TEXT("hold ")) || Cmd.StartsWith(TEXT("release ")))
	{
		// hold <IA_Light|...>: the input pressed and kept down; release <IA_...>: let go (a held light is the Ember Cyclone)
		const bool bHold = Cmd.StartsWith(TEXT("hold "));
		const FName Action(*Cmd.Mid(bHold ? 5 : 8).TrimStartAndEnd());
		if (bHold) A->BotPress(Action); else A->BotRelease(Action);
		Ack(FString::Printf(TEXT("%s %s move=%s"), bHold ? TEXT("hold") : TEXT("release"), *Action.ToString(), Combo ? *Combo->GetCurrentMoveId().ToString() : TEXT("-")));
	}
	else if (Cmd.StartsWith(TEXT("press ")))
	{
		// press <IA_Light|IA_Heavy|...>: one press and release of an input action
		const FName Action(*Cmd.Mid(6).TrimStartAndEnd());
		A->BotPress(Action);
		A->BotRelease(Action);
		Ack(FString::Printf(TEXT("press %s"), *Action.ToString()));
	}
	else if (Cmd.StartsWith(TEXT("move ")))
	{
		// move <x> <y>: the stick held there (0 0 lets go); "move 0 1" walks him forward
		TArray<FString> P;
		Cmd.ParseIntoArrayWS(P);
		A->BotMove(FVector2D(P.IsValidIndex(1) ? FCString::Atof(*P[1]) : 0.f, P.IsValidIndex(2) ? FCString::Atof(*P[2]) : 0.f));
		Ack(FString::Printf(TEXT("move %s"), *Cmd.Mid(5)));
	}
	else if (Cmd.StartsWith(TEXT("arin_back ")))
	{
		// arin_back <cm>: Arin set down that far straight away from the nearest foe (a player stepping out of reach; the
		// touch layer's stick takes "move" back to 0 every frame), on the ground, nothing in the way checked
		const float Cm = FCString::Atof(*Cmd.Mid(10));
		const ALGEnemy* E = A->NearestFoe(4000.f);
		const FVector Away = E ? (A->GetActorLocation() - E->GetActorLocation()).GetSafeNormal2D() : -A->GetActorForwardVector();
		const FVector From = A->GetActorLocation();
		const bool bMoved = A->SetActorLocation(From + Away * Cm, false, nullptr, ETeleportType::TeleportPhysics);
		Ack(FString::Printf(TEXT("arin_back %.0f from %s moved=%d by=%.0fcm foe_at=%.0fcm"), Cm, E ? *E->GetName() : TEXT("-"), bMoved ? 1 : 0,
			FVector::Dist2D(From, A->GetActorLocation()), E ? FVector::Dist2D(E->GetActorLocation(), A->GetActorLocation()) : 0.f));
	}
	else if (Cmd == TEXT("face_stat"))
	{
		// the face driver on Arin now: is it there, is it setting morphs, the lids and jaw it shows, and what the head's mesh
		// holds for them (a head whose face never moves in a scene: which link is broken)
		const ULGFaceComponent* F = A->FindComponentByClass<ULGFaceComponent>();
		USkeletalMeshComponent* FM = nullptr;
		for (UActorComponent* AC : A->GetComponentsByTag(USkeletalMeshComponent::StaticClass(), TEXT("MetaFace"))) if ((FM = Cast<USkeletalMeshComponent>(AC)) != nullptr) break;
		const ALGGameMode* GM = A->GetWorld() ? Cast<ALGGameMode>(A->GetWorld()->GetAuthGameMode()) : nullptr;
		const ALGChapterDirector* Dir = GM ? GM->GetDirector() : nullptr;
		Ack(FString::Printf(TEXT("face_stat comp=%d driving=%d lids=%.2f jaw=%.2f mesh_lids=%.2f mesh_jaw=%.2f head_has_blink=%d rendered=%d in_cut=%d scene_view=%d cut_frames=%d play_frames=%d t=%.2f beard_morphs=%d down=%.1f right=%.1f fwd=%.2f swingL=%.2f swingR=%.2f"),
			F != nullptr, F && F->IsDriving(), F ? F->GetShown()[LGCore::Face::EMorph::Blink_L] : -1.f, F ? F->GetShown()[LGCore::Face::EMorph::JawOpen] : -1.f,
			FM ? FM->GetMorphTarget(TEXT("Blink_L")) : -1.f, FM ? FM->GetMorphTarget(TEXT("JawOpen")) : -1.f,
			FM && FM->GetSkeletalMeshAsset() && FM->GetSkeletalMeshAsset()->FindMorphTarget(TEXT("Blink_L")) != nullptr, FM && FM->WasRecentlyRendered(0.25f),
			Dir && Dir->InCutscene(), ULGFaceComponent::SceneView(A->GetWorld()), ULGFaceComponent::MorphCutFrames, ULGFaceComponent::MorphPlayFrames, A->GetWorld() ? A->GetWorld()->GetTimeSeconds() : 0.0,
			F && F->HasBeardMorphs(), F ? F->GetBeardDown() : 0.f, F ? F->GetBeardRight() : 0.f, F ? F->GetBeard().Fwd : 0.f, F ? F->GetBeard().SwingL : 0.f, F ? F->GetBeard().SwingR : 0.f));
		// (v7t: the head's own pose and the beard's chain. apart: how far the head's copies of the body's bones stand
		// from the body's own this frame, cm, the largest of head, neck_01, neck_02 and spine_05: 0 or the neck's join opens)
		if (const ULGHeadAnimInstance* HP = FM ? Cast<ULGHeadAnimInstance>(FM->GetAnimInstance()) : nullptr)
		{
			double Apart = 0.0;
			for (const TCHAR* Shared : { TEXT("head"), TEXT("neck_01"), TEXT("neck_02"), TEXT("spine_05") })
				if (A->GetMesh() && FM->GetBoneIndex(Shared) != INDEX_NONE)
					Apart = FMath::Max(Apart, FVector::Dist(FM->GetSocketLocation(Shared), A->GetMesh()->GetSocketLocation(Shared)));
			Ack(FString::Printf(TEXT("head_pose_stat own_pose=1 beard_bones=%d hung=%d apart=%.4f clear=%.2f (chest %.2f, left shoulder %.2f, right %.2f) arms=%.2f arm_low=%.2f (in a swing %s) head_from_chest=%.1f down=%.1f lean=%.1f swing=%.1f chest_frame: chin=%s j1=%s j2=%s tip=%s lengths=%.2f,%.2f,%.2f turns=%.0f,%.0f,%.0f"), HP->HasBeardBones(), HP->IsBeardHung(), Apart, HP->BeardClear, HP->BeardClearOf[0], HP->BeardClearOf[1], HP->BeardClearOf[2], HP->BeardArms, const_cast<ULGHeadAnimInstance*>(HP)->ArmLowTake(), *const_cast<ULGHeadAnimInstance*>(HP)->ArmInTake(), HP->BeardTurnDeg, HP->BeardDown, HP->BeardLean, HP->BeardSwing,
				*HP->BeardJoint[0].ToCompactString(), *HP->BeardJoint[1].ToCompactString(), *HP->BeardJoint[2].ToCompactString(), *HP->BeardJoint[3].ToCompactString(),
				FVector::Dist(HP->BeardJoint[0], HP->BeardJoint[1]), FVector::Dist(HP->BeardJoint[1], HP->BeardJoint[2]), FVector::Dist(HP->BeardJoint[2], HP->BeardJoint[3]),
				HP->BeardBoneTurn[0], HP->BeardBoneTurn[1], HP->BeardBoneTurn[2]));
		}
		else if (FM) Ack(TEXT("head_pose_stat own_pose=0 (a leader-pose follower)"));
		// (the chain's bones as the head's mesh has them now, component space)
		if (FM && FM->GetBoneIndex(TEXT("beard_03")) != INDEX_NONE)
		{
			FString Line = TEXT("beard_bones_cs");
			for (const TCHAR* Bn : { TEXT("head"), TEXT("beard_01"), TEXT("beard_02"), TEXT("beard_03") })
			{
				const FTransform BoneCS = FM->GetSocketTransform(Bn, RTS_Component);
				Line += FString::Printf(TEXT(" %s at %s rot %s scale %s;"), Bn, *BoneCS.GetLocation().ToCompactString(), *BoneCS.Rotator().ToCompactString(), *BoneCS.GetScale3D().ToCompactString());
			}
			Ack(Line);
		}
	}
	else if (Cmd == TEXT("scene"))
	{
		// the cutscene now: its name, the line on screen and who says it
		const ALGGameMode* GM = A->GetWorld() ? Cast<ALGGameMode>(A->GetWorld()->GetAuthGameMode()) : nullptr;
		const ALGChapterDirector* Dir = GM ? GM->GetDirector() : nullptr;
		const FLGLine* L = Dir ? Dir->CurrentLine() : nullptr;
		int32 Faces = 0;
		for (UActorComponent* AC : A->GetComponentsByTag(USkeletalMeshComponent::StaticClass(), TEXT("MetaFace"))) if (const USkeletalMeshComponent* F = Cast<USkeletalMeshComponent>(AC)) Faces += F->GetSkeletalMeshAsset() != nullptr;
		Ack(FString::Printf(TEXT("scene in_cut=%d cut=%s speaker=%s head=%d faces=%d lod=%d"), Dir && Dir->InCutscene(), Dir ? *Dir->GetCutName() : TEXT("-"), L ? *L->Speaker.Replace(TEXT(" "), TEXT("_")) : TEXT("-"), LG::ArinHead(), Faces,
			A->GetMesh() ? A->GetMesh()->GetPredictedLODLevel() : -1));
	}
	else if (Cmd.StartsWith(TEXT("stage ")))
	{
		// Chapter I from a named stage (the console's lg.Start): attack = the father's scene, gate = the open lane
		if (GEngine) GEngine->Exec(A->GetWorld(), *FString::Printf(TEXT("lg.Start %s"), *Cmd.Mid(6).TrimStartAndEnd()));
		Ack(FString::Printf(TEXT("stage %s"), *Cmd.Mid(6).TrimStartAndEnd()));
	}
	else if (Cmd.StartsWith(TEXT("eye_hold ")))
	{
		const float Deg = FCString::Atof(*Cmd.Mid(9));
		A->BotPress(TEXT("IA_FreeLook"));
		if (AController* Ctl = A->GetController()) { FRotator R = Ctl->GetControlRotation(); R.Yaw += Deg; Ctl->SetControlRotation(R); }
		Ack(FString::Printf(TEXT("eye_hold held=%d way=%.0f ctl_yaw=%.0f"), A->IsFreeLookHeld(), A->GetMoveBasisYaw(), A->GetController() ? A->GetController()->GetControlRotation().Yaw : -999.f));
	}
	else if (Cmd == TEXT("eye_release")) { A->BotRelease(TEXT("IA_FreeLook")); Ack(FString::Printf(TEXT("eye_release active=%d"), A->IsFreeLooking())); }
	else if (Cmd.StartsWith(TEXT("warp")))
	{
		LGWarp::Play(2.5, Cmd.Contains(TEXT("dark")) ? 0.85f : 0.f);
		Ack(FString::Printf(TEXT("warp shots=%d"), LGWarp::Shots()));
	}
	else if (Cmd.StartsWith(TEXT("face_close")))
	{
		// a lens 70 cm in front of Arin's head (or at the side: face_close side), looking at it
		APlayerController* Pc = Cast<APlayerController>(A->GetController());
		const FVector Head = A->GetMesh() ? A->GetMesh()->GetSocketLocation(TEXT("head")) + FVector(0.f, 0.f, 6.f) : A->GetActorLocation() + FVector(0.f, 0.f, 150.f);
		const float Side = Cmd.Contains(TEXT("side")) ? 70.f : Cmd.Contains(TEXT("three")) ? 35.f : 0.f;
		const FVector Fwd = A->GetActorForwardVector(), Right = A->GetActorRightVector();
		const FVector From = Head + Fwd * (Side > 60.f ? 40.f : 120.f) + Right * Side * 1.7f + FVector(0.f, 0.f, 4.f);
		ACameraActor* Cam = A->GetWorld()->SpawnActor<ACameraActor>(From, (Head - From).Rotation());
		if (Cam && Pc) { Cam->GetCameraComponent()->SetFieldOfView(35.f); Pc->SetViewTarget(Cam); }
		Ack(FString::Printf(TEXT("face_close cam=%d head=%s"), Cam != nullptr, *Head.ToCompactString()));
	}
	else if (Cmd == TEXT("shaders"))
	{
		int32 Left = 0;
#if WITH_EDITOR
		if (GShaderCompilingManager) Left = GShaderCompilingManager->GetNumRemainingJobs();
#endif
		Ack(FString::Printf(TEXT("shaders left=%d"), Left));
	}
	else if (Cmd == TEXT("menus_close"))
	{
		// a fresh Saved folder on a Mac: the one-time "new controls" card answered as the default (Simple), the menus shut
		ULGSaveSubsystem* Sv = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULGSaveSubsystem>() : nullptr;
		if (Sv && Sv->GetSettings()) { Sv->GetSettings()->ControlScheme = 1; Sv->GetSettings()->bNewControlsSeen = true; LGTouch::SetSchemeSimple(true); Sv->SaveSettings(); ApplyLayout(); }
		if (Hud && Hud->GetMenus()) Hud->GetMenus()->Close();
		Ack(TEXT("menus_close"));
	}
	else if (Cmd == TEXT("face_off")) { QAOrbitT0 = -1.0; bQAFollow = false; if (APlayerController* Pc = Cast<APlayerController>(A->GetController())) Pc->SetViewTarget(A); Ack(TEXT("face_off")); }
	else if (Cmd == TEXT("eye_watch"))
	{
		// the EYE watch above; answers when it ends (5 s)
		EyeWatchUntil = T + 5.0;
		EyeReleasedAt = EyeHomeAt = -1.0;
		EyeMaxOff = EyeHeadingErr = EyeTurned = 0.f;
		EyeHeldFrames = EyeMovingFrames = 0;
		bEyeWasHeld = false;
		EyeLastYaw = A->GetController() ? static_cast<float>(A->GetController()->GetControlRotation().Yaw) : 0.f;
		EyeWay = A->GetMoveBasisYaw();
		const int32 Ei = SimpleIndex(static_cast<int32>(LGCore::Controls::ETouch::Look));
		const FVector2D At = Ei >= 0 ? ControlCentre(Ei) : FVector2D(-1.f, -1.f);
		const float Sc = LastGeometry.GetLocalSize().X > 1.f ? static_cast<float>(LastGeometry.GetAbsoluteSize().X / LastGeometry.GetLocalSize().X) : 1.f;
		// (where EYE is, in screen pixels, for a gate that cannot read the glyph)
		Ack(FString::Printf(TEXT("eye_watch started eye_x=%.0f eye_y=%.0f eye_d=%.0f"), At.X * Sc, At.Y * Sc, Ei >= 0 ? Controls[Ei].Diameter * Sc : -1.f));
		return;
	}
	else if (Cmd.StartsWith(TEXT("look ")))
	{
		const float Dy = FCString::Atof(*Cmd.Mid(5));
		A->TouchLook(FVector2D(0.f, Dy));
		Ack(FString::Printf(TEXT("look dy=%.0f pitch=%.1f"), Dy, FRotator::NormalizeAxis(A->GetControlRotation().Pitch)));
	}
	else if (Cmd == TEXT("closeburn"))
	{
		// beside the gate: 1.3 m off the wall's nearest point, 4 m along it, facing 70 degrees away from it; FIRE; the wall's state after 1.2 s
		ALGThornSeal* Wall = nullptr;
		if (TActorIterator<ALGThornSeal> It(A->GetWorld()); It) Wall = *It;
		if (!Wall) { Ack(TEXT("closeburn no wall in this map")); return; }
		const FVector C = Wall->GetActorLocation(), Along = Wall->GetActorRightVector(), Out = -Wall->GetActorForwardVector();
		A->SetActorLocation(C + Along * 400.f + Out * 130.f + FVector(0.f, 0.f, 20.f));
		A->SetActorRotation(FRotator(0.f, (-Out).Rotation().Yaw + 70.f, 0.f));
		A->UnlockFire();
		A->ResetFireCooldown();
		A->BotPress(TEXT("IA_Surge"));
		A->BotRelease(TEXT("IA_Surge"));
		QAPending = T + 1.2;
		QAPendingCmd = Cmd;
		return;
	}
	// FIRE's flame as the renderer drew it (meshes shown and drawn in the last quarter second) and the edge flash
	else if (Cmd == TEXT("flame"))
	{
		int32 Drawn = 0, Blasts = 0;
		for (TActorIterator<ALGSurgeBlast> It(A->GetWorld()); It; ++It) { ++Blasts; Drawn += It->RenderedPuffs(); }
		const APlayerController* FPC = GetOwningPlayer();
		const ALGHUD* FHud = FPC ? Cast<ALGHUD>(FPC->GetHUD()) : nullptr;
		Ack(FString::Printf(TEXT("flame blasts=%d drawn=%d edge=%.2f"), Blasts, Drawn, FHud && FHud->GetWidget() ? FHud->GetWidget()->GetEdgeFlashAlpha() : -1.f));
	}
	// the briar gate's regrow hint: its seconds left and the crown ring's flare
	else if (Cmd == TEXT("bellward"))
	{
		// (pulse, the ring's pulse from the puzzle's start, lg.GateHintEarly)
		float Hint = -1.f, Flare = -1.f;
		int32 Pulse = -1;
		if (TActorIterator<ALGBellwardSeal> It(A->GetWorld()); It) { Hint = It->GetHintLeft(); Flare = It->GetFlare(); Pulse = It->IsRingPulsing() ? 1 : 0; }
		Ack(FString::Printf(TEXT("bellward hint=%.1f flare=%.2f pulse=%d"), Hint, Flare, Pulse));
	}
	// The touch bot for Chapter III's black briar wall ("seal3"), where PULL once was not shown: the touch bot for that wall.
	// goto3 opens Chapter III at the seal3 checkpoint; knots_on stands Arin on the trunk 2 m past its middle facing
	// along it, away from the middle (the player's spot); knots_face stands him 3.5 m off the bared heart facing it;
	// knots reports the button word and the puzzle's state (the gate taps the real buttons in between)
	else if (Cmd == TEXT("goto3"))
	{
		Ack(TEXT("goto3 opening chapter 3 at seal3"));
		UGameplayStatics::OpenLevel(A->GetWorld(), FName(TEXT("/Game/Maps/L_Chapter3_Cinderwood")), true, TEXT("devChapter=3?devCheckpoint=seal3"));
		return;
	}
	else if (Cmd == TEXT("knots_on") || Cmd == TEXT("knots_face") || Cmd == TEXT("knots"))
	{
		ALGThreeKnots* K = nullptr;
		if (TActorIterator<ALGThreeKnots> It(A->GetWorld()); It) K = *It;
		if (!K) { Ack(TEXT("knots none in this map")); return; }
		const FTransform TF = K->TrunkStart();
		const FVector X = TF.GetRotation().GetForwardVector().GetSafeNormal2D(), Y(-X.Y, X.X, 0.f);
		if (Cmd == TEXT("knots_on"))
		{
			A->SetActorLocation(TF.GetLocation() + X * 200.f + FVector(0.f, 0.f, 160.f));
			A->SetActorRotation(FRotator(0.f, X.Rotation().Yaw, 0.f));
			if (AController* Ctl = A->GetController()) Ctl->SetControlRotation(FRotator(0.f, X.Rotation().Yaw, 0.f));
		}
		else if (Cmd == TEXT("knots_face"))
		{
			A->SetActorLocation(K->HeartAt() + Y * 350.f + FVector(0.f, 0.f, 80.f));
			A->SetActorRotation(FRotator(0.f, (-Y).Rotation().Yaw, 0.f));
			// (the controller's yaw too: the actor alone was turned back to the camera's heading, FIRE went off to the side)
			if (AController* Ctl = A->GetController()) Ctl->SetControlRotation(FRotator(0.f, (-Y).Rotation().Yaw, 0.f));
			A->UnlockFire();
			A->ResetFireCooldown();
		}
		const ALGPuzzleActor* U = ALGPuzzleActor::FindUsable(A);
		Ack(FString::Printf(TEXT("%s active=%d usable=%d word=%s moved=%d solved=%d surges=%d fire=%d heart_m=%.1f"), *Cmd, K->IsActive() ? 1 : 0, U == K ? 1 : 0, *GetContextWord(), K->TrunkMoved() ? 1 : 0, K->KnotsSolved() ? 1 : 0,
			A->GetSurgeFlames(), A->HasFire() ? 1 : 0, FVector::Dist2D(A->GetActorLocation(), K->HeartAt()) / 100.f));
	}
	else if (Cmd == TEXT("run_toggle")) { QAAutoRunToggle(); Ack(FString::Printf(TEXT("run_toggle running=%d lock=%d"), AutoRunM.Running(), AutoRunM.LockShown())); }
	else if (Cmd == TEXT("attack_lock")) { QAAutoAttackLock(); Ack(FString::Printf(TEXT("attack_lock on=%d"), AutoAtk.On())); }
	else if (Cmd == TEXT("auto_state"))
	{
		Ack(FString::Printf(TEXT("auto_state running=%d lock=%d cancel=%s attack_on=%d swings=%d sent=%d loots=%d targets=%d dodges=%d interacts=%d toggle_x=%.0f toggle_y=%.0f why=%s"), AutoRunM.Running(), AutoRunM.LockShown(), UTF8_TO_TCHAR(LGCore::Auto::CancelName(AutoRunM.LastCancel())),
			AutoAtk.On(), AutoAtk.Swings(), AutoSwingsSent, AutoLoots, AutoTargets, AutoDodges, AutoInteracts, ToggleAt.X, ToggleAt.Y, *LastRunWhy.Replace(TEXT(" "), TEXT("_"))));
	}
	else if (Cmd == TEXT("autorun_wall"))
	{
		// 6 m in front of the gate's wall, facing it, auto-run on: it must stop before the wall (the ledge/wall stop)
		ALGThornSeal* Wall = nullptr;
		{ TActorIterator<ALGThornSeal> It(A->GetWorld()); if (It) Wall = *It; }
		if (!Wall) { Ack(TEXT("autorun_wall no wall in this map")); return; }
		const FVector C = Wall->GetActorLocation(), In = Wall->GetActorForwardVector();
		const FVector Out = ((A->GetActorLocation() - C) | In) >= 0.f ? In : -In;
		A->SetActorLocation(C + Out * 700.f + FVector(0.f, 0.f, 20.f));
		const FRotator Face(0.f, (-Out).Rotation().Yaw, 0.f);
		A->SetActorRotation(Face);
		if (AController* Ctl = A->GetController()) Ctl->SetControlRotation(Face);
		QAAutoRunToggle();
		QAPending = T + 5.0;
		QAPendingCmd = Cmd;
		return;
	}
	else if (Cmd.StartsWith(TEXT("menu ")) && Hud && Hud->GetMenus())
	{
		const FString Which = Cmd.Mid(5).TrimStartAndEnd();
		ULGMenuWidget* M = Hud->GetMenus();
		if (M->IsOpen()) M->Close();
		M->Open(Which == TEXT("pause") ? ELGMenuPage::Pause : Which == TEXT("settings") ? ELGMenuPage::Settings : Which == TEXT("newgame") ? ELGMenuPage::Difficulty : ELGMenuPage::Main);
		Ack(FString::Printf(TEXT("menu %s: %s"), *Which, *M->PageText().Replace(TEXT("\n"), TEXT(" | "))));
	}
	else if (Cmd.StartsWith(TEXT("menu_tap ")) && Hud && Hud->GetMenus())
	{
		FString Row = Cmd.Mid(9).TrimStartAndEnd();
		const bool bRight = Row.RemoveFromEnd(TEXT(" >"));
		ULGMenuWidget* M = Hud->GetMenus();
		const int32 At = M->FindRow(Row);
		if (At >= 0) M->TouchTap(M->RowTapPoint(At, bRight ? 0.8f : 0.35f));
		Ack(FString::Printf(TEXT("menu_tap %s row=%d page=%d: %s"), *Row, At, static_cast<int32>(M->GetPage()), *M->PageText().Replace(TEXT("\n"), TEXT(" | "))));
	}
	else if (Cmd == TEXT("menu_text") && Hud && Hud->GetMenus()) Ack(FString::Printf(TEXT("menu_text page=%d: %s"), static_cast<int32>(Hud->GetMenus()->GetPage()), *Hud->GetMenus()->PageText().Replace(TEXT("\n"), TEXT(" | "))));
	else if (Cmd.StartsWith(TEXT("difficulty ")))
	{
		const int32 N = LGCore::Difficulty::FromName(TCHAR_TO_UTF8(*Cmd.Mid(11).TrimStartAndEnd()));
		ULGSaveSubsystem* Sv = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULGSaveSubsystem>() : nullptr;
		if (N >= 0 && Sv) Sv->SetDifficulty(LGCore::Difficulty::FromSave(N));
		Ack(FString::Printf(TEXT("difficulty %s"), UTF8_TO_TCHAR(LGCore::Difficulty::Name(ULGSaveSubsystem::Difficulty(this)))));
	}
#if PLATFORM_DESKTOP
	// (a Mac's own QA save only: Book One's ending written into it and the title page's one-time line forgotten, so the next
	// start shows that line as a player who has just finished the Book sees it)
	else if (Cmd == TEXT("book_done"))
	{
		ULGSaveSubsystem* Sv = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULGSaveSubsystem>() : nullptr;
		if (Sv && Sv->GetSettings()) { Sv->Checkpoint(10, TEXT("complete"), Prog); Sv->GetSettings()->bHarderHintSeen = false; Sv->SaveSettings(); }
		Ack(FString::Printf(TEXT("book_done chapter=%d checkpoint=%s"), Sv && Sv->GetSave() ? Sv->GetSave()->Chapter : -1, Sv && Sv->GetSave() ? *Sv->GetSave()->Checkpoint : TEXT("-")));
	}
#endif
	// (the part's end as its director calls it at the last beat: the closing card, then whatever follows it for
	// this player: the next part, or the closing card. To see that page without playing the whole part)
	else if (Cmd == TEXT("part_end"))
	{
		ALGGameMode* GM = A->GetWorld()->GetAuthGameMode<ALGGameMode>();
		if (GM) GM->EndPart1();
		Ack(FString::Printf(TEXT("part_end chapter=%d"), GM ? GM->GetChapter() : -1));
	}
	else if (Cmd == TEXT("state"))
	{
		Ack(FString::Printf(TEXT("state pitch=%.1f fury=%.0f active=%d surges=%d edge=%.2f ringdots=%d ringburn=%d buttons=%d"), FRotator::NormalizeAxis(A->GetControlRotation().Pitch), Combo ? Combo->GetFury() : -1.f,
			Combo && Combo->IsFuryActive(), A->GetSurgeFlames(), Hud && Hud->GetWidget() ? Hud->GetWidget()->GetEdgeFlashAlpha() : -1.f, FuryDotsLit, bFuryRingBurn, Controls.Num()));
	}
	else if (Cmd == TEXT("hud") || Cmd == TEXT("hud_all"))
	{
		// the buttons drawn right now (a new player's screen holds only the taught ones). "hud_all" first makes this
		// install an every-button one, for the gates that check the whole touch screen on a wiped install
		ULGSaveSubsystem* Sv = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULGSaveSubsystem>() : nullptr;
		ULGSettingsSave* Set = Sv ? Sv->GetSettings() : nullptr;
		if (Set && Cmd == TEXT("hud_all") && Set->HudLessons != LGCore::Wire::HudEverything) { Set->HudLessons = LGCore::Wire::HudEverything; Sv->SaveSettings(); }
		FString Shown;
		for (const LGCore::Controls::Placed& P : Placed)
			if (P.bVisible) Shown += (Shown.IsEmpty() ? TEXT("") : TEXT(",")) + FString(UTF8_TO_TCHAR(LGCore::Controls::ButtonName(P.Id)));
		Ack(FString::Printf(TEXT("%s lessons=%d cards=%d run=%d shown=%s"), *Cmd, Set ? Set->HudLessons : -1, Set ? Set->CardsSeen : -1, HudRunTaught(this) ? 1 : 0, *Shown));
	}
	else Ack(FString::Printf(TEXT("unknown command '%s'"), *Cmd));
}
#endif

void ULGTouchWidget::TickSimple(ALGCharacter* A, bool bStone, float Pulse, bool bPrompt)
{
	using LGCore::Controls::ETouch;
	if (!bSimpleNow)
	{
		// the Classic layer: every Simple disc away
		for (FControl& C : Controls)
		{
			if (C.Simple < 0) continue;
			for (UWidget* Wd : { (UWidget*)C.Shade, (UWidget*)C.Fill, (UWidget*)C.Ring, (UWidget*)C.Text, (UWidget*)C.Sub, (UWidget*)C.HoldRing }) if (Wd && Wd->GetVisibility() != ESlateVisibility::Collapsed) Wd->SetVisibility(ESlateVisibility::Collapsed);
			for (UImage* I : C.Icons) if (I) I->SetVisibility(ESlateVisibility::Collapsed);
		}
		if (GhostThumb) GhostThumb->SetVisibility(ESlateVisibility::Collapsed);
		SayLesson(false);
		return;
	}
	const double T = Now();
	const ULGSaveSubsystem* Saves = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULGSaveSubsystem>() : nullptr;
	const ULGSettingsSave* Set = Saves ? Saves->GetSettings() : nullptr;
	if (Set) Machine.K.Hold = FMath::Clamp(Set->HoldTime, 0.2f, 0.4f);
	// what the HUD shows: FIRE once the ember wakes, FURY only while its meter is full, the rest as the practice teaches
	LGCore::Controls::HudState HS;
	HS.bHasFire = A->HasFire();
	HS.bHasHammer = LGCore::Controls::HammerShown(A->HasHammer(), DrakeExchangeOn(GetWorld()));
	HS.bFuryFull = FuryReadyFor(A);
	HS.Taught = TaughtNow();
	HS.bPrompt = bPrompt;
	// a new player's screen: EYE, FURY, FIRE and JUMP once their cards have fired, the interact button only with
	// something in reach. A button the practice or a hint rings is always drawn (the ring must have something to ring)
	{
		int32 Lessons, Cards;
		HudLessonsOf(this, Lessons, Cards);
		const bool bBot = ULGTutorialSubsystem::IsAutomatedRun();
		HS.Shown = LGCore::Wire::HudShown(Lessons, Cards, bBot);
		HS.bUseInReachOnly = LGCore::Wire::HudUseInReachOnly(Lessons, bBot);
		for (const FControl& C : Controls)
		{
			if (C.Simple < 0 || LitNow().IsNone()) continue;
			const bool bRung = Rings(C);
			if (!bRung) continue;
			HS.Shown |= 1u << C.Simple;
			if (C.Simple == static_cast<int32>(ETouch::Pull)) HS.bUseInReachOnly = false;
		}
	}
	// (whatever the lessons or a ring ask for: Mahadev's court)
	for (const FControl& C : Controls) if (C.Simple >= 0 && !ULGMandir::TouchShows(GetWorld(), C.Action)) HS.Shown &= ~(1u << C.Simple);
	// (and the ride on the drake: the stick, FIRE and PAUSE alone, LGCore/LGRideButtons.h; every frame, as the court's)
	for (const FControl& C : Controls) if (C.Simple >= 0 && !ALGDrakeFight::RideShowsButton(GetWorld(), C.Action)) HS.Shown &= ~(1u << C.Simple);
	float Wd = 0.f, Ht = 0.f;
	const FVector2D Off = SafeArea(Wd, Ht);
	Placed = LGCore::Controls::Place(Wd, Ht, Layout, HS);
	for (LGCore::Controls::Placed& P : Placed) P.X += static_cast<float>(Off.X);
	// FURY fills: it scales in over 0.25 s, pulses once and buzzes
	if (HS.bFuryFull && !bFuryShown) { FuryPopAt = T; LGTouch::Buzz(this, 60, 0.9f); }
	bFuryShown = HS.bFuryFull;
	// the context word: USE at a prompt, PULL on a marked foe, else JUMP; frozen under a finger, at most every 0.15 s
	bool bCtxFinger = false;
	for (const TPair<int32, FFinger>& It : Fingers) bCtxFinger = bCtxFinger || (It.Value.Kind == EFinger::Simple && (It.Value.Btn == static_cast<int32>(ETouch::Context) || It.Value.Btn == static_cast<int32>(ETouch::Pull)));
	LGCore::Controls::ContextIn CI;
	// (the drum yard's PULL stands on no prompt of the ground's, and nobody is in reach: its disc was lit, and read a faded USE)
	const ALGDrumback* PullYard = ALGDrumback::Find(GetWorld());
	const bool bYardPull = PullYard && PullYard->AsksPull();
	CI.bPrompt = bPrompt || bYardPull;
	// (one interact button: a prompt the phone calls PULL, "Pull the trunk", is PULL, not USE)
	CI.bPrefersPull = bYardPull || A->PrefersPull() || (bPrompt && LGCore::PhoneButtonForE(TCHAR_TO_UTF8(*(PromptNow.IsEmpty() ? FString(TEXT("touch")) : PromptNow.ToLower()))) == "PULL");
	// A puzzle piece PULL takes without a prompt (the Three Knots' trunk,
	// the frozen fall, the relay log, the Bellward crown before its hint) also makes the button read PULL; before, the
	// Simple scheme showed JUMP there and the piece could never be pulled from the touch screen
	{
		LGCore::Controls::PullReach Pr;
		Pr.bTethers = A->HasTethers();
		if (const ALGEnemy* Foe = A->NearestFoe(LGCore::Controls::FoeReachCm)) Pr.FoeCm = FMath::Min(LGCore::Controls::FoeReachCm - 1.f, static_cast<float>(FVector::Dist2D(Foe->GetActorLocation(), A->GetActorLocation())));
		// a hunter's glowing lens is taken from 15 m
		if (Pr.bTethers && ALGEnemy::R36Combat())
			if (const ULGAttackTokenSubsystem* Alive = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>())
				for (const ALGEnemy* E : Alive->GetAlive())
					if (E && !E->IsDead() && E->IsLensOpen())
						if (const float D = static_cast<float>(FVector::Dist2D(E->GetActorLocation(), A->GetActorLocation())); Pr.LensCm < 0.f || D < Pr.LensCm) Pr.LensCm = D;
		// the war-beast's yard says "PULL · Pick up timber" (ALGDrumback::PromptView), guards near or not
		if (const ALGDrumback* Db = ALGDrumback::Find(GetWorld()); Db && Db->IsDone() && !Db->YardHolding() && !Db->YardHasTimber())
		{
			FVector At;
			Pr.bTimber = Db->YardTimberNear(At) && FVector::Dist2D(At, A->GetActorLocation()) < 180.f;
		}
		CI.bPullTarget = LGCore::Controls::PullInReach(Pr) || ALGPuzzleActor::FindUsable(A) != nullptr;
	}
	// part 13: a word of the coast stands on the button alone, whatever else is in reach; a dark one offers nothing (MEND is the beat's own USE)
	const bool bCoastDark = CoastWord == LGCore::Coast::EWord::Dark, bCoastFire = LGWater::FireShines(A);
	if (CoastWord != LGCore::Coast::EWord::Own && CoastWord != LGCore::Coast::EWord::Mend) { CI.bPrompt = false; CI.bPullTarget = true; }
	CtxLabel.Update(LGCore::Controls::ResolveContext(CI), T, bCtxFinger);
	// a murti's bow is USE held: its press stays down with the thumb while the bow is offered
	const ALGGameMode* Mode = GetWorld()->GetAuthGameMode<ALGGameMode>();
	Machine.UseTakesHold(Mode && Mode->BowHoldOffered(), T);
	// while he holds a foe up, ATTACK is the heavy at touch-down: one thumb pulls him in and hurls him
	{
		const ULGComboComponent* Cb = A->GetCombo();
		const LGCore::MoveSpec* Now0 = Cb ? Cb->GetCurrentMove() : nullptr;
		const ALGDrumback* Db = ALGDrumback::Find(GetWorld());
		bFoeSeized = (Now0 && LGCore::Controls::HurlWindow(Now0->Id, Cb->GetMoveTime(), Now0->Startup)) || (Db && Db->YardHolding());
		Machine.FoeSeized(bFoeSeized);
	}
	// the constant buttons light by what is in reach: USE at a prompt the phone calls USE, PULL at one it calls
	// PULL or at anything a chain takes (a marked foe, a puzzle piece); everything else stays, dim
	HS.bPullTarget = CI.bPullTarget || bYardPull;
	if (bCoastDark) HS.bPullTarget = HS.bPrompt = false;
	if (bPrompt) HS.bPromptPull = A->PrefersPull() || LGCore::PhoneButtonForE(TCHAR_TO_UTF8(*(PromptNow.IsEmpty() ? FString(TEXT("touch")) : PromptNow.ToLower()))) == "PULL";
	Placed = LGCore::Controls::Place(Wd, Ht, Layout, HS);
	for (LGCore::Controls::Placed& P : Placed) P.X += static_cast<float>(Off.X);
	// a blow blocked or parried: a short DODGE tap stays a block (no roll after it)
	const int32 Blocks = A->GetActionCounts().FindRef(TEXT("block")) + A->GetActionCounts().FindRef(TEXT("parry"));
	if (BlocksSeen >= 0 && Blocks > BlocksSeen) Machine.Blocked(T);
	BlocksSeen = Blocks;
	Machine.Tick(T);
	PumpMachine();
	// auto-target: the nearest threat in view (the stick's way preferred); a tapped foe holds until he dies or is far
	std::vector<LGCore::Controls::Foe> Foes;
	BuildFoes(Foes);
	const FVector2D MI = A->GetMoveInput();
	const float StickDeg = MI.IsNearlyZero(0.1f) ? 999.f : FMath::RadiansToDegrees(FMath::Atan2(static_cast<float>(MI.X), static_cast<float>(MI.Y)));
	Targets.Tick(Foes, T, A->GetCombo() && A->GetCombo()->IsAttacking(), StickDeg);
	if (bPicked && !Targets.IsHard()) { if (A->GetLockTarget()) A->BotLockOn(nullptr); bPicked = false; }
	// the discs
	TMap<int32, double> HeldSince;
	for (const TPair<int32, FFinger>& It : Fingers) if (It.Value.Kind == EFinger::Simple && It.Value.Btn >= 0) HeldSince.Add(It.Value.Btn, It.Value.StartT);
	bool bHeavyDisc = false, bBlockDisc = false;
	for (const LGCore::Controls::Placed& Q : Placed)
	{
		if (Q.Id == ETouch::Heavy && Q.bVisible) bHeavyDisc = true;
		if (Q.Id == ETouch::Block && Q.bVisible) bBlockDisc = true;
	}
	if (ShownLast.Num() < Controls.Num()) ShownLast.SetNumZeroed(Controls.Num());
	for (int32 Ci = 0; Ci < Controls.Num(); ++Ci)
	{
		FControl& C = Controls[Ci];
		if (C.Simple < 0) continue;
		const LGCore::Controls::Placed* P = nullptr;
		for (const LGCore::Controls::Placed& Q : Placed) if (static_cast<int32>(Q.Id) == C.Simple) P = &Q;
		const bool bVis = P && P->bVisible && !bStone;
		const ESlateVisibility V = bVis ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed;
		for (UWidget* W2 : { (UWidget*)C.Shade, (UWidget*)C.Fill, (UWidget*)C.Ring, (UWidget*)C.Text, (UWidget*)C.Sub }) if (W2 && W2->GetVisibility() != V) W2->SetVisibility(V);
		for (UImage* I : C.Icons) if (I && I->GetVisibility() != V) I->SetVisibility(V);
		if (!P) continue;
		PositionSimple(C, FVector2D(P->X, P->Y), P->D);
		// a control's own opacity, relative to the layer's (the layer carries the global opacity)
		// (a dim control is drawn at 40% of its opacity: there, in its place, with nothing to do now)
		ApplyControlAlpha(C, LGCore::Controls::AlphaOf(Layout, static_cast<LGCore::Controls::ETouch>(C.Simple), GlobalAlpha()) / FMath::Max(0.05f, GlobalAlpha()) * (P->bDim ? 0.4f : 1.f));
		if (C.Simple == static_cast<int32>(ETouch::Fury)) TickFuryRing(A, C, bVis);
		// FURY's pop
		float Pop = 1.f;
		if (C.Simple == static_cast<int32>(ETouch::Fury))
		{
			const float Age = static_cast<float>(T - FuryPopAt);
			Pop = Age < 0.25f ? FMath::Max(0.05f, Age / 0.25f) : Age < 0.55f ? 1.f + 0.15f * FMath::Sin(PI * (Age - 0.25f) / 0.3f) : 1.f;
		}
		for (UWidget* W2 : { (UWidget*)C.Shade, (UWidget*)C.Fill, (UWidget*)C.Ring, (UWidget*)C.Text })
			if (W2 && !FMath::IsNearlyEqual(W2->GetRenderTransform().Scale.X, Pop, 0.005f)) W2->SetRenderScale(FVector2D(Pop, Pop));
		const double* Since = HeldSince.Find(C.Simple);
		const bool bDown = Since != nullptr || SimpleShown(A, C.Simple, bHeavyDisc, bBlockDisc);
		if (bShowTouches && bDown && !ShownLast[Ci] && !Since) Ripple(ControlCentre(Ci));
		ShownLast[Ci] = bDown;
		// (a hint that rings an action, IA_Pull from a puzzle, rings the Simple button that does it)
		const bool bTaught = Rings(C);
		const bool bFury = C.Simple == static_cast<int32>(ETouch::Fury) && !P->bDim;
		const bool bHot = bFury || (C.Simple == static_cast<int32>(ETouch::Pull) && !P->bDim) || (C.Simple == static_cast<int32>(ETouch::Fire) && bCoastFire) || (bTaught && Pulse > 0.4f && !DodgeLit());
		FLinearColor Fill = bDown ? FillDown : FillIdle;
		if (bFury && !bDown) Fill = FMath::Lerp(FillIdle, FillEmber, 0.6f + 0.4f * Pulse);
		if (!bDown && ((C.Simple == static_cast<int32>(ETouch::Fire) && bCoastFire) || (C.Simple == static_cast<int32>(ETouch::Pull) && CoastShines()))) Fill = CoastFill(Pulse);
		if (bTaught && !bDown) Fill = LitFill(Pulse);
		C.Fill->SetColorAndOpacity(Fill);
		for (UTextBlock* L : { C.Text, C.Sub }) InkOn(L, bTaught && !bDown && DodgeLit());
		SetRing(C.Ring, C.Diameter, bHot, C.RingAlpha, C.bRingHot);
		// only the interact button changes its word and glyph: USE (talk, open, light) or PULL (chain, hook, puzzle piece)
		if (C.Text && C.Simple == static_cast<int32>(ETouch::Pull))
		{
			const bool bPullNow = CtxLabel.Shown() == LGCore::Controls::EContext::Pull || !PullWord.IsEmpty();
			const FString Word = CoastWord != LGCore::Coast::EWord::Own || !CoastBars.IsEmpty() ? CoastLabel() : !PullWord.IsEmpty() ? PullWord : bPullNow ? TEXT("PULL") : TEXT("USE");
			if (!C.Text->GetText().ToString().Equals(Word)) C.Text->SetText(FText::FromString(Word));
			if (C.Icons.Num() >= 3)
			{
				// USE: a diamond (two crossing bars); PULL: a shaft with an arrow head pointing left (toward Arin)
				C.Icons[0]->SetRenderTransformAngle(bPullNow ? 40.f : 45.f);
				C.Icons[1]->SetRenderTransformAngle(bPullNow ? -40.f : -45.f);
				C.Icons[2]->SetRenderTransformAngle(0.f);
				const float Kk = C.Diameter / FMath::Max(1.f, C.BaseDiameter);
				const FVector2D Mid = FVector2D(C.Offset.X, C.Offset.Y) + FVector2D(0.f, -62.f * Kk);
				if (UCanvasPanelSlot* S0 = Cast<UCanvasPanelSlot>(C.Icons[0]->Slot)) S0->SetPosition(Mid + (bPullNow ? FVector2D(-13.f, -6.f) * Kk : FVector2D::ZeroVector));
				if (UCanvasPanelSlot* S1 = Cast<UCanvasPanelSlot>(C.Icons[1]->Slot)) S1->SetPosition(Mid + (bPullNow ? FVector2D(-13.f, 6.f) * Kk : FVector2D::ZeroVector));
				if (UCanvasPanelSlot* S2 = Cast<UCanvasPanelSlot>(C.Icons[2]->Slot)) { S2->SetSize(bPullNow ? FVector2D(30.f, 5.f) : FVector2D(5.f, 5.f)); S2->SetPosition(Mid + (bPullNow ? FVector2D(4.f, 0.f) * Kk : FVector2D::ZeroVector)); }
			}
		}
		// the hold ring on ATTACK and FIRE: fills to the hold time (one buzz there), gold from 0.45 s on ATTACK (Updraft
		// comes at 0.57 s: a player who wanted a plain heavy can still let go)
		if (C.HoldRing)
		{
			// (a disc also shows pressed when its action fires with no finger held on it, the bot's or a released tap:
			// no hold to time then; *Since was read and crashed the first ATTACK of the practice)
			const float Age = Since && bVis ? static_cast<float>(T - *Since) : 0.f;
			const float Prog = FMath::Clamp(Age / static_cast<float>(Machine.K.Hold), 0.f, 1.f);
			const bool bGold = C.Simple == static_cast<int32>(ETouch::Attack) && Age >= 0.45f;
			for (TPair<int32, FFinger>& It : Fingers)
			{
				FFinger& F = It.Value;
				if (F.Kind != EFinger::Simple || F.Btn != C.Simple) continue;
				if (Prog >= 1.f && !F.bBuzzHold) { F.bBuzzHold = true; LGTouch::Buzz(this, 25, 0.6f); }
				if (bGold && !F.bBuzzGold) { F.bBuzzGold = true; LGTouch::Buzz(this, 45, 1.f); }
			}
			const ESlateVisibility HV = Age > 0.06f ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed;
			if (C.HoldRing->GetVisibility() != HV) C.HoldRing->SetVisibility(HV);
			if (HV != ESlateVisibility::Collapsed)
			{
				const float Dm = C.Diameter * (0.62f + 0.38f * Prog) + 18.f * Prog;
				FLinearColor RC = bGold ? FLinearColor(1.f, 0.84f, 0.3f, 1.f) : Prog >= 1.f ? RingHot : FLinearColor(1.f, 0.74f, 0.46f, 0.35f + 0.5f * Prog);
				RC.A *= Opacity;
				FSlateBrush B = DiscBrush(Dm, true, RC);
				B.OutlineSettings.Width = bGold ? 5.f : 3.f;
				C.HoldRing->SetBrush(B);
				if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(C.HoldRing->Slot)) S->SetSize(FVector2D(Dm, Dm));
			}
		}
	}
	// the practice's ghost thumb: a pale disc pressing down on the button being taught
	if (GhostThumb)
	{
		const int32 Gi = DodgeLit() ? SimpleIndex(static_cast<int32>(ETouch::Dodge)) : FindControl(Highlight);
		const bool bOn = bGhost && (Gi >= 0 || Highlight == TEXT("Stick"));
		GhostThumb->SetVisibility(bOn ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		if (bOn)
		{
			const FVector2D At = Gi >= 0 ? ControlCentre(Gi) : StickRestCentre();
			const float Bob = static_cast<float>(FMath::Abs(FMath::Sin(T * 3.0)));
			if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(GhostThumb->Slot)) S->SetPosition(At + FVector2D(26.f, 34.f + 40.f * Bob));
		}
	}
	SayLesson(!bStone && !A->IsCinematic());
}

int32 ULGTouchWidget::LessonDisc() const
{
	const ULGTutorialSubsystem* Tut = bSimpleNow && LessonText && GetWorld() ? GetWorld()->GetSubsystem<ULGTutorialSubsystem>() : nullptr;
	const int32 Btn = Tut ? Tut->LessonButton() : -1;
	return Btn >= 0 ? SimpleIndex(Btn) : -1;
}

// "Tap DODGE to roll" over DODGE, not in the corner far from it. Asked every picture; the place is looked for again only when
// the words, the screen or a button changed
void ULGTouchWidget::SayLesson(bool bUp)
{
	if (!LessonText || !LessonPlate) return;
	namespace LW = LGCore::LessonWords;
	using LGCore::Controls::ETouch;
	const int32 Lit = bUp ? LessonDisc() : -1;
	const ESlateVisibility V = Lit >= 0 ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed;
	for (UWidget* Wd : { (UWidget*)LessonPlate.Get(), (UWidget*)LessonText.Get() }) if (Wd->GetVisibility() != V) Wd->SetVisibility(V);
	if (Lit < 0) { LessonAsked.clear(); return; }
	const FString English = GetWorld()->GetSubsystem<ULGTutorialSubsystem>()->GetLine().ToString();
	FString Words = LGTouch::Words(English);
	if (const TSharedPtr<const FCompositeFont> Face = ULGHudWidget::HindiScreen(this, English, Words); Face.IsValid() != LessonText->GetFont().CompositeFont.IsValid())
	{
		const FSlateFontInfo F = LessonText->GetFont();
		if (Face) LessonLatin = F;
		LessonText->SetFont(Face ? FSlateFontInfo(Face, F.Size, NAME_None, F.OutlineSettings) : LessonLatin);
		LessonAsked.clear();
	}
	float Wd = 0.f, Ht = 0.f;
	const FVector2D Off = SafeArea(Wd, Ht);
	if (LessonAsked.empty() || LessonAsked[2] != static_cast<float>(Size.X) || !LessonText->GetText().ToString().Equals(Words))
	{
		LessonText->SetWrapTextAt(FMath::Max(300.f, Wd - 2.f * (LW::Edge + LW::PlateX)));
		LessonText->SetText(FText::FromString(Words));
		LessonText->ForceLayoutPrepass();
	}
	const FVector2D Plate = LessonText->GetDesiredSize() + FVector2D(LW::PlateX, LW::PlateY) * 2.f;
	// (the buttons drawn now, and PULL drawn or not: it comes with a foe in reach, and the words must not jump as it does)
	std::vector<LW::Disc> Discs;
	for (const LGCore::Controls::Placed& P : Placed)
		if (static_cast<int32>(P.Id) != Controls[Lit].Simple && (P.bVisible || P.Id == ETouch::Pull)) Discs.push_back({ P.X, P.Y, P.D * 0.5f });
	Discs.push_back({ static_cast<float>(StickRestCentre().X), static_cast<float>(StickRestCentre().Y), StickR });
	const FVector2D At = ControlCentre(Lit);
	std::vector<float> Asked = { static_cast<float>(Plate.X), static_cast<float>(Plate.Y), static_cast<float>(Size.X), static_cast<float>(Size.Y), static_cast<float>(Off.X), Wd, static_cast<float>(At.X), static_cast<float>(At.Y), ControlRadius(Lit) };
	for (const LW::Disc& D : Discs) Asked.insert(Asked.end(), { D.X, D.Y, D.R });
	if (Asked == LessonAsked) return;
	LessonAsked = Asked;
	LessonAt = LW::Place(static_cast<float>(Off.X), static_cast<float>(Off.X) + Wd, Ht, Asked[0], Asked[1], { Asked[6], Asked[7], Asked[8] }, Discs, LW::Taken(Asked[2], Asked[3], Layout.bMirror, LGCore::PlayWords::NameEnds(Layout, Wd)));
	if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(LessonText->Slot)) S->SetPosition(FVector2D(LessonAt.X, LessonAt.Y));
	if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(LessonPlate->Slot)) { S->SetPosition(FVector2D(LessonAt.X, LessonAt.Y)); S->SetSize(Plate); }
	UE_LOG(LogLastGod, Log, TEXT("Lesson words: '%s' at (%.0f, %.0f), %.0f x %.0f, on %.0f x %.0f, %s"), *Words, LessonAt.X, LessonAt.Y, Plate.X, Plate.Y, Size.X, Size.Y, LessonAt.bClear ? TEXT("clear") : TEXT("over something"));
}

// ---------------------------------------------------------------------------------------------------------------------
// 1.0.35 Customize controls: sliders for size and opacity, the stick, RESET. The rules (the
// 70-160% range, the 48 dp floor, a slider that stops where the layout still fits, no overlap, nothing off the screen) are
// LGCore::Controls', checked by Tests/LGCustomizeTests.cpp

float ULGTouchWidget::ScreenHeightDp()
{
	static float Cached = -1.f;
	if (Cached >= 0.f) return Cached;
	int32 Dpi = 0;
	bool bQADpi = false;
#if !UE_BUILD_SHIPPING
	// (QA on the Mac: -devTouch -devMenuDpi=<a phone's dpi> sizes the floor as on that phone)
	bQADpi = FParse::Value(LGLaunch::Line(), TEXT("devMenuDpi="), Dpi);
#endif
	const TCHAR* How = TEXT("physical size");
	Cached = 0.f;
#if PLATFORM_ANDROID || PLATFORM_IOS
	// from the panel's size in inches (LGCore::MenuLayout::ShortDpFromInches): the display metrics are the
	// render surface on Android (0.7 of a 720p-class backbuffer on the low tier), not the panel
	if (!bQADpi)
	{
		FVector2f Inches(0.f, 0.f);
		float Diagonal = 0.f;
		if (FPlatformApplicationMisc::ComputePhysicalScreenDimensions(Inches, Diagonal) != EScreenPhysicalAccuracy::Unknown)
			Cached = LGCore::MenuLayout::ShortDpFromInches(FMath::Min(Inches.X, Inches.Y));
	}
#endif
	if (Cached <= 0.f)
	{
		How = bQADpi ? TEXT("-devMenuDpi") : TEXT("density and display metrics");
		if (!bQADpi && (FPlatformApplicationMisc::GetPhysicalScreenDensity(Dpi) == EScreenPhysicalAccuracy::Unknown || Dpi < 100)) Dpi = 0;
		FDisplayMetrics M;
		FDisplayMetrics::RebuildDisplayMetrics(M);
		const float ShortPx = static_cast<float>(FMath::Min(M.PrimaryDisplayWidth, M.PrimaryDisplayHeight));
		Cached = Dpi >= 100 && ShortPx > 100.f ? ShortPx * 160.f / static_cast<float>(Dpi) : 0.f;
	}
	UE_LOG(LogLastGod, Log, TEXT("Touch: screen %.0f dp across its short side (%s): controls never under %.0f units"), Cached, How, LGCore::Controls::MinUnitsFor(Cached));
	return Cached;
}

float ULGTouchWidget::GlobalAlpha() const
{
	const ULGSaveSubsystem* Saves = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULGSaveSubsystem>() : nullptr;
	const ULGSettingsSave* Set = Saves ? Saves->GetSettings() : nullptr;
	return FMath::Clamp(Set ? Set->ButtonOpacity : 0.85f, LGCore::Controls::AlphaMin, LGCore::Controls::AlphaMax);
}

void ULGTouchWidget::ApplyControlAlpha(FControl& C, float Alpha)
{
	const float A = FMath::Clamp(Alpha, 0.f, 1.f);
	for (UWidget* Wd : { (UWidget*)C.Shade, (UWidget*)C.Fill, (UWidget*)C.Ring, (UWidget*)C.Text, (UWidget*)C.Sub })
		if (Wd && !FMath::IsNearlyEqual(Wd->GetRenderOpacity(), A, 0.004f)) Wd->SetRenderOpacity(A);
	for (UImage* I : C.Icons)
		if (I && !FMath::IsNearlyEqual(I->GetRenderOpacity(), A, 0.004f)) I->SetRenderOpacity(A);
}

void ULGTouchWidget::ApplyStickSize()
{
	const float D = LGCore::Controls::StickDiameter(Layout, 190.f);
	if (FMath::IsNearlyEqual(D, StickR * 2.f, 0.5f) || !StickBase || !StickRing) return;
	StickR = D * 0.5f;
	for (UImage* I : { StickBase.Get(), StickRing.Get() })
		if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(I->Slot)) S->SetSize(FVector2D(D, D));
	StickBase->SetBrush(DiscBrush(D, false, FLinearColor::Transparent));
	StickBase->SetColorAndOpacity(FLinearColor(0.02f, 0.018f, 0.016f, 0.14f));
	StickRingAlpha = -1.f; // (SetRing draws the ring again at the new size)
}

float ULGTouchWidget::SliderValueNow(int32 Which) const
{
	namespace LC = LGCore::Controls;
	if (Which == 0)
	{
		if (EditSel == SelStick) return Layout.StickScale;
		if (EditSel >= 0) { const auto It = Layout.Size.find(static_cast<LC::ETouch>(EditSel)); return It == Layout.Size.end() ? 1.f : It->second; }
		return Layout.Scale;
	}
	if (EditSel == SelStick) return LC::StickAlphaOf(Layout, GlobalAlpha());
	if (EditSel >= 0) return LC::AlphaOf(Layout, static_cast<LC::ETouch>(EditSel), GlobalAlpha());
	return GlobalAlpha();
}

FString ULGTouchWidget::SliderLabel(int32 Which) const
{
	namespace LC = LGCore::Controls;
	FString Who = TEXT("ALL CONTROLS");
	if (EditSel == SelStick) Who = TEXT("STICK");
	else if (EditSel >= 0)
	{
		const LC::ETouch B = static_cast<LC::ETouch>(EditSel);
		Who = B == LC::ETouch::Context ? FString(TEXT("PULL / USE")) : FString(UTF8_TO_TCHAR(LC::ButtonName(B)));
	}
	return FString::Printf(TEXT("%s  \u00B7  %s  %d%%"), Which == 0 ? TEXT("SIZE") : TEXT("OPACITY"), *Who, FMath::RoundToInt(SliderValueNow(Which) * 100.f));
}

void ULGTouchWidget::SlideTo(int32 Which, float X)
{
	namespace LC = LGCore::Controls;
	ULGSaveSubsystem* Saves = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULGSaveSubsystem>() : nullptr;
	ULGSettingsSave* Set = Saves ? Saves->GetSettings() : nullptr;
	const float T = (X - SliderX0()) / SliderW;
	float Wd = 0.f, Ht = 0.f;
	SafeArea(Wd, Ht);
	if (Which == 0)
	{
		const float Want = LC::SliderValue(T, LC::ScaleMin, LC::ScaleMax);
		if (EditSel == SelStick) Layout.StickScale = Want;
		else if (EditSel >= 0 && bSimpleNow)
		{
			const LC::ETouch B = static_cast<LC::ETouch>(EditSel);
			LC::TrySize(Layout, B, LC::FitSize(Layout, B, Want, Wd, Ht), Wd, Ht);
		}
		else
		{
			// (the global size: the Simple discs through the layout, the Classic buttons through Settings' Button size)
			if (bSimpleNow) LC::TryScale(Layout, LC::FitScale(Layout, Want, Wd, Ht), Wd, Ht);
			else Layout.Scale = Want;
			if (Set) Set->ButtonScale = Layout.Scale;
		}
		ApplyStickSize();
		return;
	}
	const float Want = LC::SliderValue(T, LC::AlphaMin, LC::AlphaMax);
	if (EditSel == SelStick) Layout.StickAlpha = Want;
	else if (EditSel >= 0 && bSimpleNow) Layout.Alpha[static_cast<LC::ETouch>(EditSel)] = Want;
	else if (Set) Set->ButtonOpacity = Want;
}

void ULGTouchWidget::ResetLayoutToDefault()
{
	LGCore::Controls::Custom R = LGCore::Controls::Reset(Layout.bMirror);
	R.bExtraHeavy = Layout.bExtraHeavy;
	R.bExtraBlock = Layout.bExtraBlock;
	R.MinUnits = Layout.MinUnits;
	float Wd = 0.f, Ht = 0.f;
	SafeArea(Wd, Ht);
	LGCore::Controls::FitExtras(R, Wd, Ht);
	ULGSaveSubsystem* Saves = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULGSaveSubsystem>() : nullptr;
	if (ULGSettingsSave* Set = Saves ? Saves->GetSettings() : nullptr)
	{
		Set->ButtonScale = 1.f;
		Set->ButtonOpacity = 0.85f;
		Set->ButtonOffsets.Reset();
	}
	EditSel = -1;
	SetLayout(R, false);
	ApplyLayout();
	LGTouch::Buzz(this, 30, 0.5f);
	UE_LOG(LogLastGod, Log, TEXT("Touch: Customize controls: reset to default"));
}

void ULGTouchWidget::QASlide(int32 Sel, int32 Which, float T)
{
	EditSel = Sel;
	SlideTo(Which, SliderX0() + T * SliderW);
	SetLayout(Layout, false);
}

void ULGTouchWidget::SetPlayHudShown(bool bHudOn)
{
	const APlayerController* PC = GetOwningPlayer();
	const ALGHUD* Hud = PC ? Cast<ALGHUD>(PC->GetHUD()) : nullptr;
	if (ULGHudWidget* W = Hud ? Hud->GetWidget() : nullptr) W->SetVisibility(bHudOn ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
}
