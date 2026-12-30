// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LastGod.h"

// lg.RedrawCount <seconds> (development builds): what the renderer is given anew in play. A part whose render state is marked dirty is taken out of the
// picture and built again; done to the same part in every frame it is waste (the two chains and three empty trails, in every frame of the game).
// Counted by actor class and part for that long, then the parts that came more than once in ten frames go to the log, the busiest first.
#if !UE_BUILD_SHIPPING
#include "Components/ActorComponent.h"
#include "Containers/Ticker.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"
#include "Misc/ScopeLock.h"

namespace
{
	struct FRedraw
	{
		FCriticalSection Gate;   // (a part may be marked from a worker's thread)
		TMap<FString, int32> Times;
		FDelegateHandle Bound;
		uint64 From = 0;
	};
	FRedraw Redraw;

	void Count(UActorComponent& C)
	{
		const FString Who = FString::Printf(TEXT("%s.%s"), C.GetOwner() ? *C.GetOwner()->GetClass()->GetName() : TEXT("-"), *C.GetName());
		FScopeLock Lock(&Redraw.Gate);
		++Redraw.Times.FindOrAdd(Who);
	}

	void Start(const TArray<FString>& Args)
	{
		if (Redraw.Bound.IsValid()) return;
		Redraw.Times.Reset();
		Redraw.From = GFrameCounter;
		Redraw.Bound = UActorComponent::MarkRenderStateDirtyEvent.AddStatic(&Count);
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([](float)
		{
			UActorComponent::MarkRenderStateDirtyEvent.Remove(Redraw.Bound);
			Redraw.Bound.Reset();
			FScopeLock Lock(&Redraw.Gate);
			const int32 Frames = FMath::Max(1, static_cast<int32>(GFrameCounter - Redraw.From));
			Redraw.Times.ValueSort([](int32 A, int32 B) { return A > B; });
			int32 All = 0;
			FString Busy;
			for (const TPair<FString, int32>& T : Redraw.Times)
			{
				All += T.Value;
				if (T.Value * 10 > Frames) Busy += FString::Printf(TEXT("; %s %.2f"), *T.Key, static_cast<float>(T.Value) / Frames);
			}
			UE_LOG(LogLastGod, Log, TEXT("RedrawCount: %.2f parts a frame built anew over %d frames, %d different ones; more than once in ten frames%s"), static_cast<float>(All) / Frames, Frames, Redraw.Times.Num(), Busy.IsEmpty() ? TEXT(": none") : *Busy);
			return false;
		}), Args.Num() > 0 ? FMath::Clamp(FCString::Atof(*Args[0]), 1.f, 120.f) : 10.f);
	}
	FAutoConsoleCommand RedrawCommand(TEXT("lg.RedrawCount"), TEXT("lg.RedrawCount <seconds>: which parts are built anew for the renderer, and how often a frame (to the log)"), FConsoleCommandWithArgsDelegate::CreateStatic(&Start));
}
#endif
