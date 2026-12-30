// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// back from a call or another app (LGCore/LGControls.h ReturnShows; ALGGameMode::HoldOnReturn, TickReturn). On a
// return, and on Android's every start, the game stood still until the renderer was through and the textures were in,
// and Android waited with it. Now the black over a return goes as soon as its textures are in, after 1.2 s whatever is
// missing, at once behind a loading card, and nothing of ours waits while the app comes or goes. Checked here: the
// rule, played frame by frame; the calls the game makes with it; and every handler of ours for the app's coming and
// going, for a wait in it. Run by Tests/run-controls-tests.sh: return-tests <ue5>.
#include "LGCore/LGControls.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

static int GChecks = 0, GFailed = 0;
static void Check(bool bOk, const std::string& What)
{
	++GChecks;
	if (!bOk) { ++GFailed; std::printf("FAIL: %s\n", What.c_str()); }
}
static std::string ReadFile(const std::string& P) { std::ifstream F(P, std::ios::binary); std::stringstream S; S << F.rdbuf(); return S.str(); }
static bool Has(const std::string& Hay, const std::string& Needle) { return Hay.find(Needle) != std::string::npos; }
static bool Before(const std::string& Hay, const std::string& First, const std::string& Then)
{
	const size_t A = Hay.find(First), B = Hay.find(Then);
	return A != std::string::npos && B != std::string::npos && A < B;
}
// the text of one function, from its signature to the next brace at column 0
static std::string Body(const std::string& Src, const std::string& Sig)
{
	const size_t A = Src.find(Sig);
	if (A == std::string::npos) return std::string();
	const size_t B = Src.find("\n}\n", A);
	return Src.substr(A, B == std::string::npos ? std::string::npos : B - A);
}
// the code without what is said about it: line comments out, a "//" inside quotes kept
static std::string Bare(const std::string& Src)
{
	std::string Out;
	bool bText = false;
	for (size_t I = 0; I < Src.size(); ++I)
	{
		if (Src[I] == '\n') bText = false;
		else if (Src[I] == '"' && (I == 0 || (Src[I - 1] != '\\' && Src[I - 1] != '\''))) bText = !bText;
		if (!bText && Src.compare(I, 2, "//") == 0)
		{
			I = Src.find('\n', I);
			if (I == std::string::npos) break;
		}
		Out += Src[I];
	}
	return Out;
}
// what stands in the brackets that open at or after At
static std::string Brackets(const std::string& Src, size_t At)
{
	const size_t A = Src.find('(', At);
	if (A == std::string::npos) return std::string();
	int Depth = 0;
	for (size_t I = A; I < Src.size(); ++I)
	{
		if (Src[I] == '(') ++Depth;
		else if (Src[I] == ')' && --Depth == 0) return Src.substr(A, I - A + 1);
	}
	return std::string();
}

// a return played at 30 pictures a second: the second its black goes (-1: never). Coming(T): the textures still on their way T seconds
// after it; a loading card stands over it until CardTo
template <typename TComing> static double GoesAt(TComing&& Coming, double CardTo)
{
	for (int Frame = 0; Frame < 3000; ++Frame)
		if (const double T = Frame / 30.0; LGCore::Controls::ReturnShows(T, Coming(T), T < CardTo)) return T;
	return -1.0;
}

int main(int Argc, char** Argv)
{
	const std::string Src = std::string(Argc > 1 ? Argv[1] : "..") + "/LastGod/Source/LastGod/";

	// ---- the rule ----
	Check(GoesAt([](double) { return 0; }, 0.0) == 0.0, "nothing to bring back: the picture is there in the same moment");
	const double Slow = GoesAt([](double T) { return T < 0.4 ? 30 : 0; }, 0.0), Never = GoesAt([](double) { return 99; }, 0.0);
	Check(Slow >= 0.4 && Slow < 0.45, "textures that take 0.4 s come in behind the black, and it stays no frame longer");
	Check(Never >= 1.2 && Never < 1.25, "textures that never come hold it 1.2 s, as since 1.0.29");
	Check(GoesAt([](double) { return 99; }, 5.0) == 0.0, "behind a loading card nothing is held: a start takes no longer than its card");

	// ---- the calls ----
	const std::string Gm = Bare(ReadFile(Src + "Private/LGGameMode.cpp")), Gh = Bare(ReadFile(Src + "Public/LGGameMode.h")), Ch = Bare(ReadFile(Src + "Public/LGCameraManager.h"));
	const std::string Hold = Body(Gm, "void ALGGameMode::HoldOnReturn()"), Tick = Body(Gm, "bool ALGGameMode::TickReturn()"), Page = Body(Gm, "void ALGGameMode::PauseOnReturn()");
	const std::string Back = Brackets(Gm, Gm.find("ApplicationHasEnteredForegroundDelegate.AddLambda"));
	Check(Before(Back, "if (!Self.IsValid()) return;", "Self->HoldOnReturn();") && Before(Back, "Self->HoldOnReturn();", "&ALGGameMode::PauseOnReturn"), "a return is held first, then play is asked to wait on the pause page");
	Check(Before(Hold, "SetManualCameraFade(1.f, FLinearColor::Black, false);", "IStreamingManager::Get().UpdateResourceStreaming(0.f, true);") && Before(Hold, "UpdateResourceStreaming(0.f, true);", "ReturnAt = FPlatformTime::Seconds();")
		&& Before(Hold, "ReturnAt = FPlatformTime::Seconds();", "if (TickReturn() && !bAsks) FTSTicker::GetCoreTicker().AddTicker("), "black, the textures asked for, the rule asked at once, and each frame only while it holds");
	Check(Has(Hold, "FTickerDelegate::CreateWeakLambda(this, ") && Before(Tick, "if (!IsReturnHeld()) return false;", "BlockTillAllRequestsFinished") && Has(Body(Gm, "void ALGGameMode::EndPlay("), "ReturnAt = -1.0;"), "it ends with its map");
	// (0 as the time to wait is "without end" there, and the managers asked together call off the sounds being loaded)
	Check(Has(Tick, "Streaming.IsTextureStreamingEnabled() ? Streaming.GetRenderAssetStreamingManager().BlockTillAllRequestsFinished(-1.f) : 0;") && !Has(Hold, "BlockTill"), "the textures' own manager is asked how many are missing, with no time to wait");
	Check(Has(Tick, "if (!LGCore::Controls::ReturnShows(Since, Coming, Hud && Hud->IsLoadingGateUp())) return true;"), "by the rule, the loading card seen");
	Check(Before(Tick, "Lens && Lens->IsHeldBlack())", "StartCameraFade(1.f, 0.f, 0.6f, FLinearColor::Black, false, false);") && Has(Ch, "return bEnableFading && !bAutoAnimateFade && FadeColor == FLinearColor::Black;"), "only the return's own black is lifted: a scene's fade begun meanwhile stays");
	Check(Before(Tick, "if (bReturnPause) Lens->StopCameraFade();", "else Lens->StartCameraFade(") && Has(Page, "if (PC->PlayerCameraManager && !IsReturnHeld()) PC->PlayerCameraManager->StopCameraFade();"), "behind the return's own page the picture stands clear, as soon as it is all there");
	Check(Has(Tick, "TEXT(\"Resume: textures streamed back"), "the line the tablet's tools wait for is still written");
	Check(Has(Gh, "bool IsReturnHeld() const { return ReturnAt >= 0.0; }") && Has(Gh, "double ReturnAt = -1.0;"), "none is held before the first");

	// ---- nothing of ours waits while the app comes or goes ----
	int Files = 0, Handlers = 0;
	for (const std::filesystem::directory_entry& E : std::filesystem::recursive_directory_iterator(Src + "Private"))
	{
		if (E.path().extension() != ".cpp") continue;
		++Files;
		const std::string Name = E.path().filename().string(), Code = Bare(ReadFile(E.path().string()));
		Check(!Has(Code, "StreamAllResources("), Name + " does not stand still for the streamer");
		for (const char* What : { "ApplicationHasEnteredForegroundDelegate.Add", "ApplicationWillEnterBackgroundDelegate.Add", "ApplicationWillDeactivateDelegate.Add", "ApplicationHasReactivatedDelegate.Add" })
			for (size_t At = Code.find(What); At != std::string::npos; At = Code.find(What, At + 1))
			{
				++Handlers;
				const std::string Does = Brackets(Code, At);
				for (const char* Wait : { "FlushRenderingCommands", "BlockTill", "FlushAsyncLoading", "LoadSynchronous", "WaitUntil", "Wait(", "Sleep(", "Join(" })
					Check(!Does.empty() && !Has(Does, Wait), Name + ": a handler of the app's coming or going waits: " + Wait);
			}
	}
	Check(Files > 50 && Handlers >= 8, "the game's files and their handlers were found (" + std::to_string(Files) + ", " + std::to_string(Handlers) + ")");

	std::printf("return: %d checks, %d failed\n", GChecks, GFailed);
	return GFailed ? 1 : 0;
}
