// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGData.h"
#include "LastGod.h"
#include "LGMoveRow.h"

#include "Engine/DataTable.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UObject/UnrealType.h"

namespace LGData
{
	namespace
	{
		struct FStore
		{
			LGCore::MoveTable Table;
			LGCore::Tuning Tun;
			FString From;
			bool bLoaded = false;
		};

		FStore& Store()
		{
			static FStore S;
			return S;
		}

		bool ReadText(const FString& Relative, std::string& Out)
		{
			FString Text;
			const FString Path = FPaths::ProjectContentDir() / Relative;
			if (!FFileHelper::LoadFileToString(Text, *Path)) return false;
			Out = TCHAR_TO_UTF8(*Text);
			return true;
		}

		void Load()
		{
			FStore& S = Store();
			S = FStore();
			S.bLoaded = true;
			std::string Text;
			if (ReadText(TEXT("Data/Roots.csv"), Text)) S.Table.LoadRootsCsv(Text);
			if (ReadText(TEXT("Data/Tuning.csv"), Text)) LGCore::LoadTuningCsv(Text, S.Tun);

			FString Error;
			if (const UDataTable* DT = LoadObject<UDataTable>(nullptr, TEXT("/Game/Data/DT_Moveset.DT_Moveset")))
			{
				if (LoadFromDataTable(DT, S.Table, Error))
				{
					S.From = TEXT("DataTable /Game/Data/DT_Moveset");
					UE_LOG(LogLastGod, Log, TEXT("Moveset: %d moves from %s"), S.Table.Num(), *S.From);
					return;
				}
				UE_LOG(LogLastGod, Warning, TEXT("Moveset: DT_Moveset unreadable (%s), falling back to the CSV"), *Error);
			}
			std::string Err;
			if (ReadText(TEXT("Data/Moveset.csv"), Text) && S.Table.LoadMovesetCsv(Text, &Err))
			{
				S.From = TEXT("Content/Data/Moveset.csv");
				UE_LOG(LogLastGod, Log, TEXT("Moveset: %d moves from %s"), S.Table.Num(), *S.From);
				return;
			}
			S.From = FString::Printf(TEXT("no moveset (%s)"), UTF8_TO_TCHAR(Err.c_str()));
			UE_LOG(LogLastGod, Error, TEXT("Moveset: %s"), *S.From);
		}
	}

	bool LoadFromDataTable(const UDataTable* Table, LGCore::MoveTable& Out, FString& Error)
	{
		if (!Table || Table->GetRowStruct() != FLGMoveRow::StaticStruct())
		{
			Error = TEXT("not an FLGMoveRow table");
			return false;
		}
		// A row key is an FName: case-insensitive, and a cooked build keeps one spelling per name, so "A1" (base "A")
		// and the sword's "a" share an entry and come back as "a1" / "A" in a packaged game (the v0.1 packaged
		// air-string and sword-string bug). Take each id's exact spelling from the case-preserving FString columns
		// that name it (follow-ups, holds) and from the staged CSV and roots.
		TMap<FString, FString> Spelling;
		const auto Learn = [&Spelling](const FString& Id) { if (!Id.IsEmpty() && Id != TEXT("None")) Spelling.Add(Id.ToLower(), Id); };
		for (const TPair<FName, uint8*>& Row : Table->GetRowMap())
		{
			const FLGMoveRow* R = reinterpret_cast<const FLGMoveRow*>(Row.Value);
			for (const FString* Id : { &R->NextL, &R->NextH, &R->HoldL, &R->HoldH }) Learn(*Id);
		}
		for (const TCHAR* File : { TEXT("Data/Moveset.csv"), TEXT("Data/Roots.csv") })
		{
			TArray<FString> Lines;
			if (!FFileHelper::LoadFileToStringArray(Lines, *(FPaths::ProjectContentDir() / File))) continue;
			for (int32 I = 1; I < Lines.Num(); ++I)
			{
				TArray<FString> Cells;
				Lines[I].ParseIntoArray(Cells, TEXT(","), false);
				if (FCString::Strstr(File, TEXT("Roots"))) { for (int32 C = 1; C < Cells.Num(); ++C) Learn(Cells[C].TrimStartAndEnd()); }
				else if (Cells.Num()) Learn(Cells[0].TrimStartAndEnd());
			}
		}
		int32 Count = 0;
		TArray<FString> Ids;
		for (const TPair<FName, uint8*>& Row : Table->GetRowMap())
		{
			FString Id = Row.Key.ToString();
			if (const FString* Exact = Spelling.Find(Id.ToLower())) Id = *Exact;
			Ids.Add(Id);
			// every column as the text UE would export, so the DataTable and the CSV share one parser
			LGCore::FieldMap Fields;
			Fields["Name"] = TCHAR_TO_UTF8(*Id);
			for (TFieldIterator<FProperty> It(Table->GetRowStruct()); It; ++It)
			{
				FString Value;
				It->ExportTextItem_Direct(Value, It->ContainerPtrToValuePtr<void>(Row.Value), nullptr, nullptr, PPF_None);
				Fields[TCHAR_TO_UTF8(*It->GetName())] = TCHAR_TO_UTF8(*Value);
			}
			std::string Err;
			LGCore::MoveSpec Move = LGCore::MoveSpecFromFields(Fields, &Err);
			if (!Err.empty())
			{
				Error = FString::Printf(TEXT("row %s: %s"), *Row.Key.ToString(), UTF8_TO_TCHAR(Err.c_str()));
				return false;
			}
			Out.Add(std::move(Move));
			++Count;
		}
		UE_LOG(LogLastGod, Log, TEXT("Moveset ids: %s"), *FString::Join(Ids, TEXT(" ")));
		return Count > 0;
	}

	const LGCore::MoveTable& Moves()
	{
		if (!Store().bLoaded) Load();
		return Store().Table;
	}

	const LGCore::Tuning& Tuning()
	{
		if (!Store().bLoaded) Load();
		return Store().Tun;
	}

	const FString& Source()
	{
		if (!Store().bLoaded) Load();
		return Store().From;
	}

	void Reload()
	{
		Load();
	}
}
