// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// QA (-devNameSpell=<list>, one word a line): how does the running game spell each word as a name?
// An FName compares without regard to case. The editor keeps every spelling, but a packaged game keeps only the first one
// that anybody (the engine, a map, our code) gave the name, so FName::ToString() can hand our rules "Wave" for "wave", and
// they compare exactly. Tools/name_spell.py makes the list and reads the answers.
//   -devNameSpellOut=<dir>    names-boot.tsv (the engine is up, no map yet), names-start.tsv (-devNameSpellAt=<s>, 8 seconds
//                            of the game's clock later) and names-end.tsv (when the game ends): word, tab, the game's
//                            spelling; "-" stands for a word that is no name yet. Asking makes no new name.
//   -devNamePlant=<list>      gives every word of this list its spelling first, before the engine's own start has named most
//                            of its things: with our own spellings the game plays as in the editor, with strange ones every
//                            rule that depends on the spelling shows itself.
// Compiled out of Shipping: a store build carries no test (Tools/shipping_strip_gate.py).
#include "LastGod.h"

#if !UE_BUILD_SHIPPING
#include "Containers/Ticker.h"
#include "HAL/FileManager.h"
#include "Misc/CommandLine.h"
#include "Misc/CoreDelegates.h"
#include "Misc/DelayedAutoRegister.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"

namespace LGNameSpell
{
	static TArray<FString> Read(const TCHAR* Option)
	{
		FString File;
		TArray<FString> Words;
		if (FParse::Value(LGLaunch::Line(), Option, File) && !FFileHelper::LoadFileToStringArray(Words, *File))
			UE_LOG(LogLastGod, Warning, TEXT("NameSpell: no list at %s"), *File);
		Words.RemoveAll([](const FString& W) { return W.IsEmpty() || W.Len() >= 512; });
		return Words;
	}

	static TArray<FString> List;
	static FString Dir;

	static void Write(const TCHAR* When)
	{
		if (!List.Num()) return;
		FString Out;
		int32 Known = 0, Other = 0;
		for (const FString& W : List)
		{
			const FName N(*W, FNAME_Find);
			// (a word with a number at its end, "ice_crack_0", is a name with a number: unknown when the word before it is)
			const bool bKnown = !N.IsNone() && (!N.GetComparisonIndex().IsNone() || W.StartsWith(TEXT("None")));
			const FString Now = bKnown ? N.ToString() : FString(TEXT("-"));
			if (bKnown) { ++Known; if (!Now.Equals(W, ESearchCase::CaseSensitive)) ++Other; }
			Out += W + TEXT("\t") + Now + TEXT("\n");
		}
		FFileHelper::SaveStringToFile(Out, *FPaths::Combine(Dir, FString::Printf(TEXT("names-%s.tsv"), When)), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		UE_LOG(LogLastGod, Log, TEXT("NameSpell: %s: %d words, %d are names, %d of them in another spelling"), When, List.Num(), Known, Other);
	}

	static FDelayedAutoRegisterHelper Plant(EDelayedRegisterRunPhase::FileSystemReady, []()
	{
		const TArray<FString> Words = Read(TEXT("devNamePlant="));
		int32 Held = 0;
		for (const FString& W : Words) if (FName(*W).ToString().Equals(W, ESearchCase::CaseSensitive)) ++Held;
		if (Words.Num()) UE_LOG(LogLastGod, Log, TEXT("NameSpell: planted %d words, %d of them hold (the others had a spelling already)"), Words.Num(), Held);
	});

	static FDelayedAutoRegisterHelper Start(EDelayedRegisterRunPhase::EndOfEngineInit, []()
	{
		List = Read(TEXT("devNameSpell="));
		if (!List.Num()) return;
		if (!FParse::Value(LGLaunch::Line(), TEXT("devNameSpellOut="), Dir)) Dir = FPaths::ProjectSavedDir();
		IFileManager::Get().MakeDirectory(*Dir, true);
		float At = 8.f;
		FParse::Value(LGLaunch::Line(), TEXT("devNameSpellAt="), At);
		Write(TEXT("boot"));
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([](float) { Write(TEXT("start")); return false; }), At);
		// (every minute too: a run stopped from outside keeps its last one)
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([](float) { Write(TEXT("end")); return true; }), 60.f);
		FCoreDelegates::OnEnginePreExit.AddLambda([]() { Write(TEXT("end")); });
	});
}
#endif
