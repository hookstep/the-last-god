// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGSandboxGameMode.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/DirectionalLight.h"
#include "Engine/Engine.h"
#include "Engine/SkyLight.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "InputKeyEventArgs.h"
#include "GameFramework/PlayerStart.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformMisc.h"
#include "Interfaces/IPluginManager.h"
#include "LGAttackTokenSubsystem.h"
#include "LGCameraManager.h"
#include "LGCharacter.h"
#include "LGComboComponent.h"
#include "LGData.h"
#include "LGEnemy.h"
#include "LGHealthComponent.h"
#include "LGSandboxBody.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UnrealClient.h"

DEFINE_LOG_CATEGORY_STATIC(LogSandbox, Log, All);

namespace
{
	FString SandboxFile()
	{
		const TSharedPtr<IPlugin> P = IPluginManager::Get().FindPlugin(TEXT("Sandbox"));
		return (P ? P->GetBaseDir() : FPaths::ProjectPluginsDir() / TEXT("Sandbox")) / TEXT("Data/Sandbox.json");
	}

	TArray<FString> WatchedFiles()
	{
		const FString D = FPaths::ProjectContentDir() / TEXT("Data");
		return { D / TEXT("Moveset.csv"), D / TEXT("Tuning.csv"), D / TEXT("Roots.csv"), SandboxFile() };
	}

	const LGCore::MoveSpec* MoveCalled(const char* Id)
	{
		for (const LGCore::MoveSpec& M : LGData::Moves().All()) if (M.Id == Id) return &M;
		return nullptr;
	}
}

ALGSandboxGameMode::ALGSandboxGameMode()
{
	PrimaryActorTick.bCanEverTick = true;
	DefaultPawnClass = ALGCharacter::StaticClass();
	PlayerControllerClass = ALGPlayerController::StaticClass(); // the game's own camera
	HUDClass = ALGSandboxHUD::StaticClass();
}

ALGCharacter* ALGSandboxGameMode::Hero() const
{
	const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	return PC ? Cast<ALGCharacter>(PC->GetPawn()) : nullptr;
}

// ---------------- the place ----------------
void ALGSandboxGameMode::InitGame(const FString& MapName, const FString& Options, FString& Error)
{
	Super::InitGame(MapName, Options, Error);
	bCheck = FParse::Param(FCommandLine::Get(), TEXT("SandboxCheck"));
	FParse::Value(FCommandLine::Get(), TEXT("SandboxPictures="), Pictures);
	FParse::Value(FCommandLine::Get(), TEXT("SandboxPictureEvery="), PictureEvery);
	PictureEvery = FMath::Max(0.1f, PictureEvery);
	// without a body model the game asks for a bone that is not there many times in every frame; the log would hold nothing else
	if (GEngine)
	{
		GEngine->Exec(GetWorld(), TEXT("log LogSkinnedMeshComp error"));
		GEngine->Exec(GetWorld(), TEXT("log LogStreaming warning"));
	}
	// a level of your own with a Player Start in it is used as it is; in the engine's empty level the arena is built here
	const bool bEmptyLevel = UWorld::RemovePIEPrefix(MapName).EndsWith(TEXT("Entry"));
	for (TActorIterator<APlayerStart> It(GetWorld()); It && !bEmptyLevel; ++It)
		if (It->GetClass() == APlayerStart::StaticClass()) { Start = *It; break; }
	if (!Start) BuildArena();
	ReadSandboxFile();
	FilesChanged();
}

void ALGSandboxGameMode::Block(const TCHAR* Shape, const FVector& AtM, const FVector& SizeM, const FRotator& Turn, const FLinearColor& Colour, bool bSolid)
{
	AStaticMeshActor* A = GetWorld()->SpawnActor<AStaticMeshActor>(AtM * 100.f, Turn);
	if (!A) return;
	UStaticMeshComponent* C = A->GetStaticMeshComponent();
	C->SetMobility(EComponentMobility::Movable);
	C->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Engine/BasicShapes/%s.%s"), Shape, Shape)));
	A->SetActorScale3D(SizeM); // the basic shapes are one metre wide
	C->SetCollisionProfileName(bSolid ? TEXT("BlockAll") : TEXT("NoCollision"));
	if (!bSolid) C->SetCastShadow(false);
	if (UMaterialInstanceDynamic* M = C->CreateDynamicMaterialInstance(0, LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")))) M->SetVectorParameterValue(TEXT("Color"), Colour);
}

void ALGSandboxGameMode::BuildArena()
{
	const FLinearColor Stone(0.22f, 0.24f, 0.27f);
	Block(TEXT("Cube"), FVector(0.f, 0.f, -0.5f), FVector(80.f, 80.f, 1.f), FRotator::ZeroRotator, FLinearColor(0.3f, 0.31f, 0.33f));   // the floor, 80 m
	for (int32 I = -8; I <= 8; ++I) // a line every 5 m, to read distances by
	{
		Block(TEXT("Cube"), FVector(I * 5.f, 0.f, 0.f), FVector(0.06f, 80.f, 0.02f), FRotator::ZeroRotator, FLinearColor(0.1f, 0.1f, 0.11f), false);
		Block(TEXT("Cube"), FVector(0.f, I * 5.f, 0.f), FVector(80.f, 0.06f, 0.02f), FRotator::ZeroRotator, FLinearColor(0.1f, 0.1f, 0.11f), false);
	}
	Block(TEXT("Cube"), FVector(14.f, -12.f, 1.5f), FVector(8.f, 0.6f, 3.f), FRotator::ZeroRotator, Stone);        // two walls: throw somebody against one
	Block(TEXT("Cube"), FVector(18.f, 0.f, 1.5f), FVector(0.6f, 10.f, 3.f), FRotator::ZeroRotator, Stone);
	Block(TEXT("Cube"), FVector(4.f, 14.f, 0.75f), FVector(6.f, 6.f, 1.5f), FRotator::ZeroRotator, Stone);         // a step of 1.5 m, to jump on and to fall from
	Block(TEXT("Cube"), FVector(-2.5f, 14.f, 0.5f), FVector(8.f, 6.f, 0.4f), FRotator(11.f, 0.f, 0.f), Stone);     // and a slope up to it

	UWorld* W = GetWorld();
	if (ADirectionalLight* Sun = W->SpawnActor<ADirectionalLight>(FVector(0.f, 0.f, 1000.f), FRotator(-48.f, -35.f, 0.f)))
	{
		Sun->SetMobility(EComponentMobility::Movable);
		Sun->SetBrightness(3.2f);
		Sun->GetComponent()->SetAtmosphereSunLight(true);
	}
	W->SpawnActor<ASkyAtmosphere>(); // a blue sky
	if (ASkyLight* Sky = W->SpawnActor<ASkyLight>(FVector(0.f, 0.f, 900.f), FRotator::ZeroRotator))
	{
		USkyLightComponent* C = Sky->GetLightComponent();
		C->SetMobility(EComponentMobility::Movable);
		C->SetLowerHemisphereColor(FLinearColor(0.25f, 0.25f, 0.27f));
		C->SetIntensity(1.f);
		C->RecaptureSky();
	}
	Start = W->SpawnActor<APlayerStart>(FVector(-6.f, 0.f, 1.f) * 100.f, FRotator::ZeroRotator);
}

AActor* ALGSandboxGameMode::ChoosePlayerStart_Implementation(AController* Player)
{
	return Start ? Start.Get() : Super::ChoosePlayerStart_Implementation(Player);
}

// ---------------- the numbers ----------------
void ALGSandboxGameMode::ReadSandboxFile()
{
	FileError.Reset();
	FString Text;
	TSharedPtr<FJsonObject> Root;
	const FString Path = SandboxFile();
	if (!FFileHelper::LoadFileToString(Text, *Path)) FileError = TEXT("Sandbox.json is not there");
	else
	{
		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
		if (!FJsonSerializer::Deserialize(Reader, Root) || !Root) FileError = FString::Printf(TEXT("Sandbox.json: %s"), *Reader->GetErrorMessage());
	}
	if (!FileError.IsEmpty())
	{
		UE_LOG(LogSandbox, Warning, TEXT("%s. The last good numbers stay."), *FileError);
		if (!Wanted.Num()) Wanted = { { ELGFoeKind::Raider, 75.f, 8.f, -25.f }, { ELGFoeKind::Raider, 75.f, 10.f, 5.f }, { ELGFoeKind::Raider, 75.f, 12.f, 35.f } };
		return;
	}
	const TSharedPtr<FJsonObject>* H = nullptr;
	if (Root->TryGetObjectField(TEXT("hero"), H))
	{
		(*H)->TryGetNumberField(TEXT("health"), HeroHealth);
		(*H)->TryGetBoolField(TEXT("fire"), bFire);
		(*H)->TryGetBoolField(TEXT("hammer"), bHammer);
		HeroHealth = FMath::Max(1.f, HeroHealth);
	}
	const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
	if (!Root->TryGetArrayField(TEXT("foes"), List)) return;
	Wanted.Reset();
	for (const TSharedPtr<FJsonValue>& V : *List)
	{
		const TSharedPtr<FJsonObject>* O = nullptr;
		if (!V || !V->TryGetObject(O)) continue;
		FSandboxFoe F;
		FString Kind;
		(*O)->TryGetStringField(TEXT("kind"), Kind);
		const int64 K = StaticEnum<ELGFoeKind>()->GetValueByNameString(Kind);
		if (K == INDEX_NONE) { FileError = FString::Printf(TEXT("Sandbox.json: there is no foe called \"%s\""), *Kind); continue; }
		F.Kind = static_cast<ELGFoeKind>(K);
		(*O)->TryGetNumberField(TEXT("health"), F.Health);
		(*O)->TryGetNumberField(TEXT("distance"), F.DistanceM);
		(*O)->TryGetNumberField(TEXT("angle"), F.AngleDeg);
		F.Health = FMath::Max(1.f, F.Health);
		Wanted.Add(F);
		if (Wanted.Num() >= 12) break; // (a round for one person)
	}
	if (!FileError.IsEmpty()) UE_LOG(LogSandbox, Warning, TEXT("%s"), *FileError);
}

bool ALGSandboxGameMode::FilesChanged()
{
	TArray<FDateTime> Now;
	for (const FString& F : WatchedFiles()) Now.Add(IFileManager::Get().GetTimeStamp(*F));
	const bool bChanged = Stamps.Num() == Now.Num() && Stamps != Now;
	Stamps = Now;
	return bChanged;
}

void ALGSandboxGameMode::Reload(const FString& Why)
{
	// the hero holds a place in the move table, so he and the foes go before the table is read again
	if (ALGCharacter* A = Hero())
	{
		if (AController* C = A->GetController()) C->UnPossess();
		A->Destroy();
	}
	for (ALGEnemy* E : Spawned) if (IsValid(E)) E->Destroy();
	Spawned.Reset();
	LGData::Reload();
	ReadSandboxFile();
	UE_LOG(LogSandbox, Display, TEXT("Numbers read again: %s"), *Why);
	StartRound();
}

// ---------------- the round ----------------
void ALGSandboxGameMode::BeginPlay()
{
	Super::BeginPlay();
	TWeakObjectPtr<ALGSandboxGameMode> Me(this);
	Command = IConsoleManager::Get().RegisterConsoleCommand(TEXT("lg.Sandbox.Reload"), TEXT("Read the sandbox's numbers again and start the round again"),
		FConsoleCommandDelegate::CreateLambda([Me] { if (Me.IsValid()) Me->Reload(TEXT("asked for in the console")); }), ECVF_Default);
	StartRound();
}

void ALGSandboxGameMode::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Command) { IConsoleManager::Get().UnregisterConsoleObject(Command); Command = nullptr; }
	Super::EndPlay(Reason);
}

void ALGSandboxGameMode::StartRound()
{
	++RoundN;
	NextRound = -1.f;
	for (ALGEnemy* E : Spawned) if (IsValid(E)) E->Destroy();
	Spawned.Reset();
	if (ULGAttackTokenSubsystem* Turns = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>()) Turns->Book.Clear();
	SpawnHero();
	SpawnFoes();
	const LGCore::MoveSpec* First = MoveCalled("L1");
	bBadData = !First || !FileError.IsEmpty();
	Data = !First ? LGData::Source() : !FileError.IsEmpty() ? FileError : FString::Printf(TEXT("%d moves from %s, read at %s"), LGData::Moves().Num(), *LGData::Source(), *FDateTime::Now().ToString(TEXT("%H:%M:%S")));
	UE_LOG(LogSandbox, Display, TEXT("Round %d: %d foes. %s. The first light blow (L1) costs a foe %.0f, a jump leaves the ground with %.2f m/s"), RoundN, Spawned.Num(), *Data, First ? First->Damage : 0.0, LGData::Tuning().JumpSpeed);
}

void ALGSandboxGameMode::SpawnHero()
{
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!PC || !Start) return;
	if (APawn* Old = PC->GetPawn()) { PC->UnPossess(); Old->Destroy(); }
	RestartPlayerAtPlayerStart(PC, Start);
	ALGCharacter* A = Hero();
	if (!A) return;
	A->UnlockTethers();
	if (bFire) A->UnlockFire();
	if (bHammer) A->GrantHammer(false);
	if (A->GetHealth()) A->GetHealth()->ResetHealth(HeroHealth);
	ULGSandboxBody::Dress(A, FLinearColor(0.75f, 0.3f, 0.06f), false);
	PC->SetControlRotation(FRotator(-6.f, Start->GetActorRotation().Yaw, 0.f)); // (as the game does after a defeat)
	PC->ResetIgnoreLookInput();
	PC->SetIgnoreLookInput(bCheck); // (the check must not look where the mouse of this computer happens to go)
	PC->SetInputMode(FInputModeGameOnly());
	PC->SetShowMouseCursor(false);
}

void ALGSandboxGameMode::SpawnFoes()
{
	if (!Start) return;
	const FVector From = Start->GetActorLocation();
	const float Yaw = Start->GetActorRotation().Yaw;
	for (const FSandboxFoe& F : Wanted)
	{
		FVector At = From + FRotator(0.f, Yaw + F.AngleDeg, 0.f).Vector() * F.DistanceM * 100.f;
		FHitResult Hit;
		if (GetWorld()->LineTraceSingleByChannel(Hit, At + FVector(0.f, 0.f, 600.f), At - FVector(0.f, 0.f, 3000.f), ECC_WorldStatic)) At.Z = Hit.ImpactPoint.Z;
		const FRotator Facing(0.f, (From - At).Rotation().Yaw, 0.f);
		// the same way ALGGameMode::SpawnFoe does it: the kind is set before the foe wakes up
		ALGEnemy* E = GetWorld()->SpawnActorDeferred<ALGEnemy>(ALGEnemy::StaticClass(), FTransform(Facing, At), nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn);
		if (!E) continue;
		E->Configure(F.Kind, F.Health);
		At.Z += 100.f * E->GetActorScale3D().Z + 2.f;
		E->FinishSpawning(FTransform(Facing, At));
		ULGSandboxBody::Dress(E, FLinearColor(0.35f, 0.35f, 0.35f), true);
		Spawned.Add(E);
	}
}

void ALGSandboxGameMode::Tick(float Dt)
{
	Super::Tick(Dt);
	if ((LookAgain -= Dt) <= 0.f)
	{
		LookAgain = 0.5f;
		if (FilesChanged()) { Reload(TEXT("a file was saved")); return; }
	}
	// a new round, a moment after the hero or the last foe has fallen
	const ALGCharacter* A = Hero();
	bool bFoeLeft = false;
	for (const ALGEnemy* E : Spawned) bFoeLeft |= IsValid(E) && !E->IsDead();
	const bool bOver = !A || !A->GetHealth() || A->GetHealth()->IsDead() || (Spawned.Num() && !bFoeLeft) || A->GetActorLocation().Z < -3000.f;
	if (!bOver) NextRound = -1.f;
	else if (NextRound < 0.f) NextRound = 2.5f;
	else if ((NextRound -= Dt) <= 0.f) StartRound();
	if (!Pictures.IsEmpty() && (PictureT += FMath::Min(Dt, 0.05f)) >= PictureEvery)
	{
		PictureT = 0.f;
		FScreenshotRequest::RequestScreenshot(Pictures / FString::Printf(TEXT("sandbox-%02d.png"), ++PictureN), true, false);
	}
	if (bCheck) TickCheck(Dt);
}

// ---------------- the check that plays by itself ----------------
void ALGSandboxGameMode::TickCheck(float Dt)
{
	ALGCharacter* A = Hero();
	// for the first ten seconds the foes keep off, so that every button is tried in peace
	if (CheckT <= 0.f)
		if (ULGAttackTokenSubsystem* Turns = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>()) Turns->HoldBack(10.f);
	CheckT += FMath::Min(Dt, 0.05f); // (as the game counts: a long first picture does not use up his time)
	if (A && A->GetCombo() && A->GetHealth())
	{
		bStood |= CheckT > 1.5f && CheckT < 2.f && A->IsGrounded() && FMath::Abs(A->GetVelocity().Z) < 1.f && A->GetActorLocation().Z > 0.f;
		if (const LGCore::MoveSpec* M = A->GetCombo()->GetCurrentMove()) (M->bAir ? AirMovesSeen : MovesSeen).Add(UTF8_TO_TCHAR(M->Id.c_str()));
		HighestM = FMath::Max(HighestM, A->GetHeightAboveGround());
		bHammerSeen |= A->IsHammerOut();
		const float H = A->GetHealth()->GetHealth();
		if (LastHero >= 0.f && H < LastHero - 0.01f) ++HeroHits;
		LastHero = H;
	}
	float Sum = 0.f;
	for (const ALGEnemy* E : Spawned)
		if (IsValid(E)) { StatesSeen.Add(StaticEnum<ELGFoeState>()->GetNameStringByValue(static_cast<int64>(E->GetFoeState()))); Sum += E->GetHealth() ? E->GetHealth()->GetHealth() : 0.f; }
	if (LastFoes >= 0.f && Sum < LastFoes - 0.01f) ++FoeHits;
	LastFoes = Sum;
	if (const ULGAttackTokenSubsystem* Turns = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>()) bBooked |= Turns->Book.N > 0;

	// when, which key, down or up: real keys of the keyboard, so that the whole way from the key to the move is tried
	struct FPress { float At; FKey Key; bool bDown; };
	static const FPress Presses[] = {
		{ 2.0f, EKeys::J, true }, { 2.05f, EKeys::J, false }, { 2.35f, EKeys::J, true }, { 2.4f, EKeys::J, false },
		{ 2.7f, EKeys::J, true }, { 2.75f, EKeys::J, false }, { 3.05f, EKeys::K, true }, { 3.1f, EKeys::K, false },
		{ 5.0f, EKeys::SpaceBar, true }, { 5.25f, EKeys::SpaceBar, false }, { 5.3f, EKeys::J, true }, { 5.35f, EKeys::J, false },
		{ 6.9f, EKeys::W, true }, { 7.7f, EKeys::W, false },
		{ 8.0f, EKeys::X, true }, { 8.05f, EKeys::X, false }, { 8.6f, EKeys::J, true }, { 8.65f, EKeys::J, false },
		{ 11.f, EKeys::X, true }, { 11.05f, EKeys::X, false }, { 12.f, EKeys::L, true }, { 12.05f, EKeys::L, false },
		{ 13.f, EKeys::Q, true }, { 14.5f, EKeys::Q, false } };
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	while (CheckStep < UE_ARRAY_COUNT(Presses) && CheckT >= Presses[CheckStep].At)
	{
		const FPress& Now = Presses[CheckStep++];
		if (!PC || !A) continue;
		if (Now.Key == EKeys::W) { if (Now.bDown) WalkFrom = A->GetActorLocation(); else WalkedM = FVector::Dist2D(WalkFrom, A->GetActorLocation()) / 100.f; }
		PC->InputKey(FInputKeyEventArgs(nullptr, FInputDeviceId::CreateFromInternalId(0), Now.Key, Now.bDown ? IE_Pressed : IE_Released, FPlatformTime::Cycles64()));
	}
	// from then on he strikes at whoever is near, three times out of four
	if (CheckT > 16.f && CheckT < 34.f && A && static_cast<int32>(CheckT * 3.f) != static_cast<int32>((CheckT - Dt) * 3.f))
	{
		if (const ALGEnemy* Near = A->NearestFoe(3000.f)) A->SetActorRotation(FRotator(0.f, (Near->GetActorLocation() - A->GetActorLocation()).Rotation().Yaw, 0.f));
		const TCHAR* B = static_cast<int32>(CheckT * 3.f) % 4 == 3 ? TEXT("IA_Heavy") : TEXT("IA_Light");
		A->BotPress(B);
		A->BotRelease(B);
	}
	if (CheckT > 35.f && !bReloaded) { bReloaded = true; LastHero = LastFoes = -1.f; Reload(TEXT("the check")); }
	if (CheckT < 38.f) return;

	bCheck = false;
	struct FAsk { bool bOk; const TCHAR* What; };
	const FAsk Asks[] = {
		{ MoveCalled("L1") != nullptr, TEXT("the move table was read") }, { bStood, TEXT("he stands on the floor") },
		{ MovesSeen.Contains(TEXT("L1")) && MovesSeen.Contains(TEXT("L2")), TEXT("light, light plays L1 and then L2") },
		{ WalkedM > 0.5f, TEXT("he walks when W is held") }, { HighestM > 0.8f, TEXT("he jumps") }, { AirMovesSeen.Num() > 0, TEXT("he strikes in the air") },
		{ !bHammer || bHammerSeen, TEXT("the hammer comes out") },
		{ bBooked || StatesSeen.Contains(TEXT("Windup")), TEXT("a foe asks for its turn") }, { StatesSeen.Contains(TEXT("Strike")), TEXT("a foe strikes") },
		{ FoeHits > 0, TEXT("his blows hurt the foes") }, { HeroHits > 0, TEXT("their blows hurt him") },
		{ Hero() != nullptr && Spawned.Num() == Wanted.Num(), TEXT("everybody stands again after the numbers were read again") } };
	int32 Wrong = 0;
	for (const FAsk& Q : Asks) { Wrong += Q.bOk ? 0 : 1; UE_LOG(LogSandbox, Display, TEXT("SANDBOX CHECK %s: %s"), Q.bOk ? TEXT("ok  ") : TEXT("FAIL"), Q.What); }
	UE_LOG(LogSandbox, Display, TEXT("SANDBOX CHECK seen: moves %s; in the air %s; foes %s; walked %.2f m; jump %.2f m; he struck %d times, was struck %d times"), *FString::Join(MovesSeen, TEXT(" ")), *FString::Join(AirMovesSeen, TEXT(" ")), *FString::Join(StatesSeen, TEXT(" ")), WalkedM, HighestM, FoeHits, HeroHits);
	UE_LOG(LogSandbox, Display, TEXT("SANDBOX CHECK %s"), Wrong ? *FString::Printf(TEXT("FAILED: %d wrong"), Wrong) : TEXT("PASSED"));
	// (macOS gives 0 all the same: read the last line. Inside the editor the editor stays open)
	if (GetWorld()->WorldType == EWorldType::Game) FPlatformMisc::RequestExitWithStatus(false, Wrong ? 1 : 0);
}
