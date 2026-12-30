// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGSaveCheck.h"
#include "LastGod.h"
#include "LGCharacter.h"
#include "LGGameMode.h"
#include "LGGameplay.h"
#include "LGHealthComponent.h"
#include "LGSave.h"
#include "LGCore/LGRules.h"

#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace
{
	ULGSaveSubsystem* SavesOf(const ALGGameMode* M) { return M && M->GetGameInstance() ? M->GetGameInstance()->GetSubsystem<ULGSaveSubsystem>() : nullptr; }
	ULGProgressSubsystem* ProgressOf(const ALGGameMode* M) { return M && M->GetWorld() ? M->GetWorld()->GetSubsystem<ULGProgressSubsystem>() : nullptr; }

	FString Three(const int32* V) { return FString::Printf(TEXT("%d,%d,%d"), V[0], V[1], V[2]); }

	FString Sorted(TArray<FString> List)
	{
		List.Sort();
		return List.Num() ? FString::Join(List, TEXT(",")) : FString(TEXT("-"));
	}

	// a fresh map's progress: nothing carried, the starting locks
	void Blank(ULGProgressSubsystem* P)
	{
		P->Sap = 0;
		for (int32 I = 0; I < 3; ++I) P->Fragments[I] = P->Segments[I] = 0;
		P->Levels.Reset();
		P->LockStartingMoves();
	}
}

FLGSaveCheck::FLGSaveCheck(ALGGameMode* InMode, const FString& InDir) : Mode(InMode), Dir(InDir)
{
	IFileManager::Get().FindFiles(Files, *(Dir / TEXT("*.sav")), true, false);
	Files.Sort();
}

bool FLGSaveCheck::Adopt(const FString& File) const
{
	TArray<uint8> Bytes;
	ULGSaveSubsystem* S = SavesOf(Mode.Get());
	return S && FFileHelper::LoadFileToArray(Bytes, *(Dir / File)) && S->AdoptBytes(Bytes);
}

void FLGSaveCheck::Begin()
{
	bFirstAdopted = Files.Num() > 0 && Adopt(Files[0]);
	UE_LOG(LogLastGod, Log, TEXT("SaveCheck: %d save files in %s, the first %s"), Files.Num(), *Dir, bFirstAdopted ? TEXT("adopted before the map's start") : TEXT("NOT adopted"));
}

void FLGSaveCheck::Line(const FString& File, const FString& Key, const FString& Value)
{
	Out.Add(FString::Printf(TEXT("%s %s %s"), *File, *Key, *Value));
}

void FLGSaveCheck::LoadLines(const FString& File, const TCHAR* Prefix)
{
	const ULGSaveSubsystem* S = SavesOf(Mode.Get());
	const ULGSaveGame* G = S ? S->GetSave() : nullptr;
	if (!G) { Line(File, FString(Prefix) + TEXT("save"), TEXT("none")); return; }
	Line(File, FString(Prefix) + TEXT("chapter"), FString::FromInt(G->Chapter));
	Line(File, FString(Prefix) + TEXT("reached"), FString::FromInt(G->Reached));
	Line(File, FString(Prefix) + TEXT("booktwo"), FString::FromInt(G->BookTwoReached));
	Line(File, FString(Prefix) + TEXT("checkpoint"), G->Checkpoint.IsEmpty() ? FString(TEXT("-")) : G->Checkpoint);
	Line(File, FString(Prefix) + TEXT("sap"), FString::FromInt(G->Sap));
	Line(File, FString(Prefix) + TEXT("powers"), FString::Printf(TEXT("undertow=%d,hearthbrand=%d"), S->bUndertow ? 1 : 0, S->bHearthbrand ? 1 : 0));
	Line(File, FString(Prefix) + TEXT("seconds"), FString::FromInt(FMath::FloorToInt(S->PlaySeconds)));
}

void FLGSaveCheck::ProgressLines(const FString& File, const TCHAR* Prefix)
{
	const ULGProgressSubsystem* P = ProgressOf(Mode.Get());
	if (!P) return;
	Line(File, FString(Prefix) + TEXT("sap"), FString::FromInt(P->Sap));
	Line(File, FString(Prefix) + TEXT("fragments"), Three(P->Fragments));
	Line(File, FString(Prefix) + TEXT("segments"), Three(P->Segments));
	TArray<FString> Levels;
	for (const TPair<FName, int32>& L : P->Levels) Levels.Add(FString::Printf(TEXT("%s=%d"), *L.Key.ToString().ToLower(), L.Value));
	Line(File, FString(Prefix) + TEXT("levels"), Sorted(Levels));
	Line(File, FString(Prefix) + TEXT("locked"), Sorted(P->GetLocked().Array()));
	const ALGCharacter* A = Mode->GetArin();
	Line(File, FString(Prefix) + TEXT("maxhealth"), A && A->GetHealth() ? FString::FromInt(FMath::RoundToInt(A->GetHealth()->GetMaxHealth())) : FString(TEXT("?")));
}

void FLGSaveCheck::Tick(float Dt)
{
	Time += Dt;
	ALGGameMode* M = Mode.Get();
	ULGSaveSubsystem* S = SavesOf(M);
	ULGProgressSubsystem* P = ProgressOf(M);
	if (bDone || Time < 1.f || !M || !S || !P) return;
	bDone = true;
	// the first file went through the map's own start: Chapter I restored it and its arrival checkpoint saved it
	if (bFirstAdopted)
	{
		ProgressLines(Files[0], TEXT("startplay."));
		Line(Files[0], TEXT("startplay.slot"), S->ReloadSlot() ? TEXT("written") : TEXT("MISSING"));
		LoadLines(Files[0], TEXT("startplay.slot."));
	}
	for (const FString& File : Files)
	{
		Blank(P);
		if (!Adopt(File)) { Line(File, TEXT("load.save"), TEXT("UNREADABLE")); continue; }
		LoadLines(File, TEXT("load."));
		const ULGSaveGame* G = S->GetSave();
		Line(File, TEXT("load.continue"), FString(UTF8_TO_TCHAR(LGCore::ContinueRow(G->Chapter, TCHAR_TO_UTF8(*G->Checkpoint)).c_str())).Replace(TEXT(" "), TEXT("_")));
		{
			// where the title page's Continue opens it: "13@last"
			int To = G->Chapter;
			std::string Cp;
			LGCore::ContinueTarget(G->Chapter, TCHAR_TO_UTF8(*G->Checkpoint), To, Cp);
			Line(File, TEXT("load.opens"), FString::Printf(TEXT("%d@%s"), To, Cp.empty() ? TEXT("start") : UTF8_TO_TCHAR(Cp.c_str())));
		}
		M->RestoreCarried();
		ProgressLines(File, TEXT("restore."));
		// Chapter Select > Chapter I: its arrival checkpoint over this save, then the slot as a relaunch reads it
		S->Checkpoint(1, TEXT("arrival"), P);
		Blank(P);
		Line(File, TEXT("replay.slot"), S->ReloadSlot() ? TEXT("written") : TEXT("MISSING"));
		LoadLines(File, TEXT("replay.slot."));
		M->RestoreCarried();
		ProgressLines(File, TEXT("replay."));
	}
	// a fresh install: New Game's empty save keeps the starting locks (its empty lock list is not "all unlocked")
	Blank(P);
	S->NewGame();
	M->RestoreCarried();
	LoadLines(TEXT("(new-game)"), TEXT("load."));
	ProgressLines(TEXT("(new-game)"), TEXT("restore."));
	Finish();
}

void FLGSaveCheck::Finish()
{
	FFileHelper::SaveStringToFile(FString::Join(Out, TEXT("\n")) + TEXT("\n"), *(Dir / TEXT("save-check.txt")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	UE_LOG(LogLastGod, Log, TEXT("SaveCheck: %d lines written to %s"), Out.Num(), *(Dir / TEXT("save-check.txt")));
	FGenericPlatformMisc::RequestExit(false);
}
