// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGUpdate.h"
#include "LastGod.h"
#include "LGDarshanTestLoop.h"
#include "LGCore/LGUpdateRule.h"
#include "LGGameMode.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Parse.h"
#include <atomic>
#if PLATFORM_ANDROID
#include "Android/AndroidApplication.h"
#include "Android/AndroidJNI.h"
#endif

namespace LGUpdate
{
	static const TCHAR* Section = TEXT("LastGod.Update");
	// set on Java's UI thread (the player closed the flexible prompt), read on the game thread
	static std::atomic<int> GDeclined{ 0 };

	static int32 GetInt(const TCHAR* Key, int32 Default = 0)
	{
		int32 V = Default;
		GConfig->GetInt(Section, Key, V, GGameUserSettingsIni);
		return V;
	}

	void CheckOnce(ALGGameMode* Mode)
	{
		static bool bDone = false;
		// (never in the darshan's test loop: no prompt, nothing written to the player's settings)
		if (bDone || LGDarshanTestLoop::Active() || !Mode || !Mode->GetWorld() || Mode->GetWorld()->GetTimeSeconds() < 3.0) return;
		FString QA;
		FParse::Value(LGLaunch::Line(), TEXT("devUpdateQA="), QA);
		if (Mode->IsAutomated() && QA.IsEmpty()) return;
		bDone = true;
		const int32 Launch = GetInt(TEXT("Launches")) + 1;
		GConfig->SetInt(Section, TEXT("Launches"), Launch, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
		const int32 DeclinedAt = GetInt(TEXT("DeclinedAt"), -1);
		const bool bAskFlexible = LGCore::UpdateRule::AskFlexibleAgain(DeclinedAt < 0 ? -1 : Launch - DeclinedAt);
		const int32 Fake = QA == TEXT("flex") ? 1 : QA == TEXT("imm") ? 2 : 0;
		UE_LOG(LogTemp, Log, TEXT("LGUpdate: asking Play for an update (launch %d, flexible %s%s)"), Launch, bAskFlexible ? TEXT("allowed") : TEXT("snoozed"), Fake ? TEXT(", fake manager") : TEXT(""));
#if PLATFORM_ANDROID
		if (JNIEnv* Env = FAndroidApplication::GetJavaEnv())
		{
			static jmethodID Method = FJavaWrapper::FindMethod(Env, FJavaWrapper::GameActivityClassID, "AndroidThunkJava_LGCheckUpdate", "(IIZ)V", false);
			if (Method) FJavaWrapper::CallVoidMethod(Env, FJavaWrapper::GameActivityThis, Method, (jint)Fake, (jint)(Fake == 2 ? 5 : 2), (jboolean)bAskFlexible);
		}
#endif
	}

	void Tick(ALGGameMode* Mode)
	{
		// (asked 3 s into the first map, once the chapter bot and QA flags are known)
		CheckOnce(Mode);
		if (GDeclined.exchange(0) == 0) return;
		const int32 Launch = GetInt(TEXT("Launches"));
		GConfig->SetInt(Section, TEXT("DeclinedAt"), Launch, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
		UE_LOG(LogTemp, Log, TEXT("LGUpdate: the flexible update was declined at launch %d; asked again in %d launches"), Launch, LGCore::UpdateRule::FlexibleSnoozeLaunches);
	}

	void NoteDeclined() { GDeclined.store(1); }
}

#if PLATFORM_ANDROID
// called from GameActivity (LastGod_UPL.xml) on Java's UI thread: the rule is pure, so it needs no game-thread state
JNI_METHOD jint Java_com_epicgames_unreal_GameActivity_nativeLGUpdateChoose(JNIEnv*, jobject, jint Availability, jint Priority, jboolean bFlexibleOk, jboolean bImmediateOk)
{
	return static_cast<jint>(LGCore::UpdateRule::Choose(Availability, Priority, bFlexibleOk != 0, bImmediateOk != 0));
}

JNI_METHOD void Java_com_epicgames_unreal_GameActivity_nativeLGUpdateDeclined(JNIEnv*, jobject)
{
	LGUpdate::NoteDeclined();
}
#endif
