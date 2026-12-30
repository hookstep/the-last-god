// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGAccountRuntime.h"
#include "LGDarshanTestLoop.h"
#include "LGIntegrityRuntime.h"
#include "LGSave.h"
#include "LGShopRuntime.h"
#include "Engine/GameInstance.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"

// a line in the device log on every build (Shipping compiles UE_LOG and LowLevelOutputDebugString out; 1.0.37's
// player records never reached the service and nothing on a phone said why)
#undef LG_DEVICE_LOG // (three files define it: one unity blob of the editor target held two, 1.0.42)
#if PLATFORM_ANDROID
#include <android/log.h>
#define LG_DEVICE_LOG(Fmt, ...) __android_log_print(ANDROID_LOG_INFO, "LastGod", "%s", TCHAR_TO_UTF8(*FString::Printf(Fmt, ##__VA_ARGS__)))
#elif PLATFORM_IOS
#include <os/log.h>
#define LG_DEVICE_LOG(Fmt, ...) os_log(OS_LOG_DEFAULT, "LastGod: %{public}s", TCHAR_TO_UTF8(*FString::Printf(Fmt, ##__VA_ARGS__)))
#else
#define LG_DEVICE_LOG(Fmt, ...) UE_LOG(LogTemp, Log, Fmt, ##__VA_ARGS__)
#endif
#include "Internationalization/Culture.h"
#include "Internationalization/Internationalization.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/ConfigCacheIni.h"
#if PLATFORM_ANDROID
#include "Android/AndroidApplication.h"
#include "Android/AndroidJNI.h"
#endif
#if PLATFORM_IOS
#include "LGApple.h"
#endif
#ifndef LG_IOS_GAMECENTER
#define LG_IOS_GAMECENTER 0
#endif

DEFINE_LOG_CATEGORY_STATIC(LogLGAccount, Log, All);

namespace LGAccountRuntime
{
	using LGCore::Account;
	namespace
	{
		FCriticalSection GLock;
		struct FIn
		{
			bool bPlayer = false;
			FString PlayerId;
			int32 State = 0;
			bool bLoaded = false, bFound = false, bOk = false;
			TArray<uint8> Data;
			FString Desc;
			bool bSaved = false, bSavedOk = false;
			bool bAuth = false;
			FString Auth;
		} GIn;
		FString GPendingRecord; // the record waiting for its sign-in proof

		bool bInit = false, bRecordSent = false, bCloudAsked = false, bCloudDecided = false, bUploading = false, bConfirm = false, bPurchasesDirty = false;
		bool bNoUploadThisLaunch = false; // a cloud copy that could not be taken: never written over this launch
		Account::EState GState = Account::EState::Off;
		FString GPlayerId;
		TArray<uint8> GOfferBytes;
		Account::SaveMeta GOffer;
		FDateTime GLastUploaded;
		double GNextCheck = 0.0;

		ULGSaveSubsystem* Saves(UObject* Ctx)
		{
			UGameInstance* GI = Ctx ? UGameplayStatics::GetGameInstance(Ctx) : nullptr;
			return GI ? GI->GetSubsystem<ULGSaveSubsystem>() : nullptr;
		}

		Account::SaveMeta LocalMeta(const ULGSaveSubsystem* S)
		{
			Account::SaveMeta M;
			if (!S || !S->HasSave()) return M;
			const ULGSaveGame* G = S->GetSave();
			M.bExists = true;
			M.Reached = FMath::Max(G->Reached, G->BookTwoReached);
			M.PlaySeconds = static_cast<long long>(G->PlaySeconds);
			M.SavedAtUnix = G->Saved.ToUnixTimestamp();
			return M;
		}

		void CallJava(const char* Name, const char* Sig)
		{
#if PLATFORM_ANDROID
			if (JNIEnv* Env = FAndroidApplication::GetJavaEnv())
				if (jmethodID M = FJavaWrapper::FindMethod(Env, FJavaWrapper::GameActivityClassID, Name, Sig, true))
					FJavaWrapper::CallVoidMethod(Env, FJavaWrapper::GameActivityThis, M);
#endif
		}

		void StartSignIn(bool bInteractive)
		{
#if PLATFORM_ANDROID
			if (JNIEnv* Env = FAndroidApplication::GetJavaEnv())
			{
				static jmethodID M = FJavaWrapper::FindMethod(Env, FJavaWrapper::GameActivityClassID, "AndroidThunkJava_LGGamesSignIn", "(Z)V", true);
				if (M) { FJavaWrapper::CallVoidMethod(Env, FJavaWrapper::GameActivityThis, M, (jboolean)bInteractive); return; }
			}
			GState = Account::EState::Unavailable;
#elif PLATFORM_IOS && LG_IOS_GAMECENTER
			LGApple::GameCenterSignIn(bInteractive);
#else
			(void)bInteractive;
			GState = Account::EState::Unavailable;
#endif
		}

		bool OwnsPaid()
		{
			for (const std::string& Id : LGShopRuntime::Owned().Ids)
				if (!LGCore::Shop::IsDefault(Id)) return true;
			return false;
		}

		// (Account::WorthKeeping): told to the Android side once, which reads it at the next start, before this code is there
		void NoteWorthKeeping(UObject* Ctx)
		{
#if PLATFORM_ANDROID
			static bool bNoted = false;
			static double Next = 0.0;
			const double Now = FPlatformTime::Seconds();
			if (bNoted || Now < Next) return;
			Next = Now + 10.0;
			if (!Account::WorthKeeping(LocalMeta(Saves(Ctx)), OwnsPaid())) return;
			bNoted = true;
			CallJava("AndroidThunkJava_LGGamesKeeps", "()V");
#else
			(void)Ctx;
#endif
		}

		void CloudLoad()
		{
#if PLATFORM_ANDROID
			CallJava("AndroidThunkJava_LGCloudLoad", "()V");
#elif PLATFORM_IOS && LG_IOS_GAMECENTER
			LGApple::CloudLoad();
#endif
		}

		void CloudSave(const TArray<uint8>& Bytes, const Account::SaveMeta& M)
		{
			const FString Desc = UTF8_TO_TCHAR(Account::MetaToString(M).c_str());
#if PLATFORM_ANDROID
			if (JNIEnv* Env = FAndroidApplication::GetJavaEnv())
			{
				static jmethodID Mid = FJavaWrapper::FindMethod(Env, FJavaWrapper::GameActivityClassID, "AndroidThunkJava_LGCloudSave", "([BLjava/lang/String;JJ)V", true);
				if (Mid)
				{
					jbyteArray Arr = Env->NewByteArray(Bytes.Num());
					Env->SetByteArrayRegion(Arr, 0, Bytes.Num(), reinterpret_cast<const jbyte*>(Bytes.GetData()));
					auto J = FJavaHelper::ToJavaString(Env, Desc);
					FJavaWrapper::CallVoidMethod(Env, FJavaWrapper::GameActivityThis, Mid, Arr, *J, (jlong)(M.PlaySeconds * 1000), (jlong)M.Reached);
					Env->DeleteLocalRef(Arr);
					return;
				}
			}
			NoteCloudSaved(false);
#elif PLATFORM_IOS && LG_IOS_GAMECENTER
			LGApple::CloudSave(Bytes, Desc);
#else
			(void)Bytes; (void)Desc;
			NoteCloudSaved(false);
#endif
		}

		FString DeviceModel(int64& OutInstalled)
		{
			OutInstalled = 0;
#if PLATFORM_ANDROID
			if (JNIEnv* Env = FAndroidApplication::GetJavaEnv())
			{
				static jmethodID M = FJavaWrapper::FindMethod(Env, FJavaWrapper::GameActivityClassID, "AndroidThunkJava_LGDeviceInfo", "()Ljava/lang/String;", true);
				if (M)
				{
					jstring J = (jstring)Env->CallObjectMethod(FJavaWrapper::GameActivityThis, M);
					const FString Info = FJavaHelper::FStringFromLocalRef(Env, J);
					FString Model, Installed;
					if (Info.Split(TEXT("|"), &Model, &Installed)) { OutInstalled = FCString::Atoi64(*Installed); return Model; }
					return Info;
				}
			}
			return FString();
#elif PLATFORM_IOS
			OutInstalled = LGApple::InstallDate();
			return LGApple::DeviceModel();
#else
			return FPlatformMisc::GetDeviceMakeAndModel();
#endif
		}

		void SendRecord(UObject* Ctx)
		{
			const ULGSaveSubsystem* S = Saves(Ctx);
			Account::Record R;
			R.PlayerId = TCHAR_TO_UTF8(*GPlayerId);
			R.Platform = PLATFORM_IOS ? "ios" : "android";
			int64 Installed = 0;
			R.DeviceModel = TCHAR_TO_UTF8(*DeviceModel(Installed));
			R.InstallDateUnix = Installed;
			R.AppVersion = TCHAR_TO_UTF8(*AppVersion());
			R.HighestChapter = LocalMeta(S).Reached;
			if (S && S->GetSettings())
			{
				std::vector<std::string> Paid;
				for (const std::string& Id : LGShopRuntime::Owned().Ids) if (!LGCore::Shop::IsDefault(Id)) Paid.push_back(Id);
				R.Purchases = Account::NoteOwned(Account::DatesFromSave(TCHAR_TO_UTF8(*S->GetSettings()->ShopDates)), Paid, FDateTime::UtcNow().ToUnixTimestamp());
			}
			const std::string Json = Account::RecordJson(R);
			if (Json.empty() || LGIntegrityRuntime::ServiceUrl().IsEmpty()) { LG_DEVICE_LOG(TEXT("LGAccount: no player record (record %d chars)"), static_cast<int32>(Json.size())); return; }
			// the service writes the record only under the player id it verifies itself: ask the platform for the proof first
			GPendingRecord = UTF8_TO_TCHAR(Json.c_str());
#if PLATFORM_ANDROID
			FString ClientId;
			GConfig->GetString(TEXT("/Script/LastGod.LGAccount"), TEXT("ServerClientId"), ClientId, GGameIni);
			if (ClientId.IsEmpty()) { GPendingRecord.Reset(); UE_LOG(LogLGAccount, Log, TEXT("LGAccount: no ServerClientId: the player record is not sent")); return; }
			if (JNIEnv* Env = FAndroidApplication::GetJavaEnv())
			{
				static jmethodID M = FJavaWrapper::FindMethod(Env, FJavaWrapper::GameActivityClassID, "AndroidThunkJava_LGGamesAuthCode", "(Ljava/lang/String;)V", true);
				auto J = FJavaHelper::ToJavaString(Env, ClientId);
				if (M) FJavaWrapper::CallVoidMethod(Env, FJavaWrapper::GameActivityThis, M, *J);
			}
#elif PLATFORM_IOS && LG_IOS_GAMECENTER
			LGApple::GameCenterIdentity();
#else
			GPendingRecord.Reset();
#endif
		}

		void PostRecord(const FString& Auth)
		{
			const FString Url = LGIntegrityRuntime::ServiceUrl();
			if (GPendingRecord.IsEmpty() || Auth.IsEmpty() || Url.IsEmpty())
			{
				LG_DEVICE_LOG(TEXT("LGAccount: player record not posted (record %d, proof %d, url %d chars)"), GPendingRecord.Len(), Auth.Len(), Url.Len());
				GPendingRecord.Reset();
				return;
			}
			const std::string Body = Account::PlayerBody(TCHAR_TO_UTF8(*Auth), TCHAR_TO_UTF8(*GPendingRecord));
			GPendingRecord.Reset();
			TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Req = FHttpModule::Get().CreateRequest();
			Req->SetURL(Url + TEXT("/v1/player"));
			Req->SetVerb(TEXT("POST"));
			Req->SetHeader(TEXT("Content-Type"), TEXT("application/json"));
			Req->SetContentAsString(UTF8_TO_TCHAR(Body.c_str()));
			Req->SetTimeout(20.f);
			Req->OnProcessRequestComplete().BindLambda([](FHttpRequestPtr Done, FHttpResponsePtr Resp, bool bOk)
			{
				// in the device log on every build (Shipping strips UE_LOG): 1.0.37's records never reached the service
				// and nothing on the phone said why
				const int32 Code = bOk && Resp.IsValid() ? Resp->GetResponseCode() : 0;
				LG_DEVICE_LOG(TEXT("LGAccount: player record %s (http %d, %s)"), Code == 200 ? TEXT("sent") : TEXT("not sent"), Code,
					Done.IsValid() ? LexToString(Done->GetFailureReason()) : TEXT("no request"));
			});
			LG_DEVICE_LOG(TEXT("LGAccount: player record posting to %s (%d bytes)"), *Url, static_cast<int32>(Body.size()));
			Req->ProcessRequest();
		}

		void Decide(UObject* Ctx, const TArray<uint8>& Data, const FString& Desc, bool bFound)
		{
			ULGSaveSubsystem* S = Saves(Ctx);
			const Account::SaveMeta Local = LocalMeta(S);
			const Account::SaveMeta Cloud = bFound ? Account::MetaFromString(TCHAR_TO_UTF8(*Desc)) : Account::SaveMeta();
			// a cloud copy that exists but came back empty or unreadable decides nothing (and is never overwritten)
			if (bFound && (Data.Num() == 0 || !Cloud.bExists)) { UE_LOG(LogLGAccount, Log, TEXT("LGAccount: cloud save unreadable; nothing is uploaded this launch")); bNoUploadThisLaunch = true; return; }
			const Account::ECloud C = Account::Choose(Local, Cloud);
			UE_LOG(LogLGAccount, Log, TEXT("LGAccount: cloud %s, local %s: %d"), UTF8_TO_TCHAR(Account::MetaToString(Cloud).c_str()), UTF8_TO_TCHAR(Account::MetaToString(Local).c_str()), static_cast<int32>(C));
			bCloudDecided = true;
			if (C == Account::ECloud::RestoreNow && S && !S->HasSave())
			{
				// a new phone / a reinstall with no progress: the cloud copy is the save (checked as a save of this game first)
				const bool bOk = S->AdoptCloudBytes(Data);
				UE_LOG(LogLGAccount, Log, TEXT("LGAccount: cloud save %s"), bOk ? TEXT("restored on this device") : TEXT("refused (not a save of this game)"));
				if (bOk) GLastUploaded = S->GetSave()->Saved;
				else bNoUploadThisLaunch = true;
			}
			else if (C == Account::ECloud::Offer)
			{
				GOfferBytes = Data;
				GOffer = Cloud;
			}
			else if (S && S->HasSave() && C == Account::ECloud::Nothing) GLastUploaded = S->GetSave()->Saved;
			// Upload: the next Tick sees the save as new (GLastUploaded unset) and sends it
		}
	}

	FString AppVersion()
	{
#if PLATFORM_IOS
		return LGApple::InstalledVersion();
#else
		FString V;
		GConfig->GetString(TEXT("/Script/AndroidRuntimeSettings.AndroidRuntimeSettings"), TEXT("VersionDisplayName"), V, GEngineIni);
		// "1.0.37-ue-r51" -> "1.0.37"
		FString Left;
		return V.Split(TEXT("-"), &Left, nullptr) ? Left : V;
#endif
	}

	void Init(UObject* Ctx)
	{
		if (bInit) return;
		bInit = true;
		GState = Account::EState::SigningIn;
		(void)Ctx;
		StartSignIn(false); // silent: Play Games v2 signs in by itself; Game Center shows its banner, never a sheet at launch
	}

	void Tick(UObject* Ctx)
	{
		// the darshan's test loop never signs in: its save is a test's, and must never restore over or upload to the
		// player's cloud save
		if (LGDarshanTestLoop::Active()) return;
		if (!bInit) Init(Ctx);
		FIn In;
		{
			FScopeLock L(&GLock);
			In = MoveTemp(GIn);
			GIn = FIn();
		}
		if (In.bPlayer)
		{
			GState = static_cast<Account::EState>(FMath::Clamp(In.State, 0, 3));
			if (GState == Account::EState::SignedIn && !In.PlayerId.IsEmpty())
			{
				const bool bNew = GPlayerId != In.PlayerId;
				GPlayerId = In.PlayerId;
				if (bNew) { bRecordSent = false; bCloudAsked = false; bCloudDecided = false; }
			}
		}
		if (In.bLoaded)
		{
			// a load that failed (not "none yet") decides nothing: no upload over a cloud state we could not read
			if (In.bOk) Decide(Ctx, In.Data, In.Desc, In.bFound);
			else UE_LOG(LogLGAccount, Log, TEXT("LGAccount: cloud save not read; nothing is uploaded this launch"));
		}
		if (In.bAuth) PostRecord(In.Auth);
		if (In.bSaved)
		{
			bUploading = false;
			if (In.bSavedOk) if (ULGSaveSubsystem* S = Saves(Ctx); S && S->GetSettings()) { S->GetSettings()->CloudUploadedAt = FDateTime::UtcNow().ToUnixTimestamp(); S->SaveSettings(); }
		}
		NoteWorthKeeping(Ctx);
		if (GState != Account::EState::SignedIn || GPlayerId.IsEmpty()) return;
		if (!bRecordSent || bPurchasesDirty) { bRecordSent = true; bPurchasesDirty = false; SendRecord(Ctx); }
		if (!bCloudAsked) { bCloudAsked = true; CloudLoad(); }

		// new progress goes up at most every 5 minutes, once the cloud copy was read and no offer is waiting
		const double Now = FPlatformTime::Seconds();
		if (Now < GNextCheck || !bCloudDecided || bUploading || bNoUploadThisLaunch || GOfferBytes.Num() > 0) return;
		GNextCheck = Now + 30.0;
		ULGSaveSubsystem* S = Saves(Ctx);
		if (!S || !S->HasSave() || !S->GetSettings()) return;
		const bool bDirty = S->GetSave()->Saved != GLastUploaded;
		if (!Account::ShouldUpload(true, bDirty, S->GetSettings()->CloudUploadedAt, FDateTime::UtcNow().ToUnixTimestamp())) return;
		TArray<uint8> Bytes;
		if (!S->SaveBytes(Bytes)) return;
		bUploading = true;
		GLastUploaded = S->GetSave()->Saved;
		CloudSave(Bytes, LocalMeta(S));
	}

	Account::EState State() { return GState; }

	void SignIn()
	{
		if (GState == Account::EState::SignedIn || GState == Account::EState::SigningIn) return;
		GState = Account::EState::SigningIn;
		StartSignIn(true);
	}

	bool HasOffer() { return GOfferBytes.Num() > 0; }
	FString OfferRow()
	{
		return bConfirm ? FString(TEXT("Tap again to replace this device's progress")) : FString(UTF8_TO_TCHAR(Account::OfferRow(GOffer).c_str()));
	}
	FString OfferLine()
	{
		if (!HasOffer()) return FString();
		return TEXT("Your cloud save is further than this device. Use it, or keep playing here: this device's progress stays until you choose.");
	}

	void PickOffer(UObject* Ctx)
	{
		if (!HasOffer()) return;
		if (!bConfirm) { bConfirm = true; return; }
		bConfirm = false;
		ULGSaveSubsystem* S = Saves(Ctx);
		const bool bOk = S && S->AdoptCloudBytes(GOfferBytes);
		UE_LOG(LogLGAccount, Log, TEXT("LGAccount: cloud save %s"), bOk ? TEXT("taken by the player") : TEXT("refused (not a save of this game)"));
		GOfferBytes.Reset();
		if (!bOk) bNoUploadThisLaunch = true; // (the further cloud copy stays as it is)
		if (bOk)
		{
			GLastUploaded = S->GetSave()->Saved;
			// back to the title, so the play in memory never writes over the save just taken
			UGameplayStatics::OpenLevel(Ctx, FName(TEXT("/Game/Maps/L_Chapter1_Village")), true, TEXT("devMenu=1"));
		}
	}

	FString KeepRow() { return TEXT("Keep this device's progress"); }
	void KeepLocal()
	{
		// the player chose this device's progress: uploads resume and it becomes the cloud save
		GOfferBytes.Reset();
		bConfirm = false;
		UE_LOG(LogLGAccount, Log, TEXT("LGAccount: the player kept this device's progress over the cloud save"));
	}

	void NotePurchasesChanged() { bPurchasesDirty = true; }

	void NotePlayer(const FString& PlayerId, int32 State)
	{
		FScopeLock L(&GLock);
		GIn.bPlayer = true;
		GIn.PlayerId = PlayerId;
		GIn.State = State;
	}

	void NoteCloudLoaded(const TArray<uint8>& Data, const FString& Description, bool bFound, bool bOk)
	{
		FScopeLock L(&GLock);
		GIn.bLoaded = true;
		GIn.Data = Data;
		GIn.Desc = Description;
		GIn.bFound = bFound;
		GIn.bOk = bOk;
	}

	void NoteAuth(const FString& AuthJson)
	{
		FScopeLock L(&GLock);
		GIn.bAuth = true;
		GIn.Auth = AuthJson;
	}

	void NoteCloudSaved(bool bOk)
	{
		FScopeLock L(&GLock);
		GIn.bSaved = true;
		GIn.bSavedOk = bOk;
	}
}

#if PLATFORM_ANDROID
JNI_METHOD void Java_com_epicgames_unreal_GameActivity_nativeLGGamesPlayer(JNIEnv* Env, jobject, jstring Id, jint State)
{
	LGAccountRuntime::NotePlayer(FJavaHelper::FStringFromParam(Env, Id), State);
}

JNI_METHOD void Java_com_epicgames_unreal_GameActivity_nativeLGCloudLoaded(JNIEnv* Env, jobject, jbyteArray Data, jstring Desc, jboolean bFound, jboolean bOk)
{
	TArray<uint8> Bytes;
	const jsize N = Data ? Env->GetArrayLength(Data) : 0;
	if (N > 0 && N < 16 * 1024 * 1024)
	{
		Bytes.SetNumUninitialized(N);
		Env->GetByteArrayRegion(Data, 0, N, reinterpret_cast<jbyte*>(Bytes.GetData()));
	}
	LGAccountRuntime::NoteCloudLoaded(Bytes, FJavaHelper::FStringFromParam(Env, Desc), bFound != 0, bOk != 0);
}

JNI_METHOD void Java_com_epicgames_unreal_GameActivity_nativeLGGamesAuthCode(JNIEnv* Env, jobject, jstring Code)
{
	const FString C = FJavaHelper::FStringFromParam(Env, Code);
	LGAccountRuntime::NoteAuth(C.IsEmpty() ? FString() : FString(UTF8_TO_TCHAR(LGCore::Account::PlayGamesAuthJson(TCHAR_TO_UTF8(*C)).c_str())));
}

JNI_METHOD void Java_com_epicgames_unreal_GameActivity_nativeLGCloudSaved(JNIEnv*, jobject, jboolean bOk)
{
	LGAccountRuntime::NoteCloudSaved(bOk != 0);
}
#endif
