// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGPacks.h"
#include "LGCore/LGTier.h"
#include "LastGod.h"
#include "LGSave.h"

#include "Containers/Ticker.h"
#include "DeviceProfiles/DeviceProfile.h"
#include "DeviceProfiles/DeviceProfileManager.h"
#include "Engine/TextureLODSettings.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformFileManager.h"
#include "HAL/PlatformMemory.h"
#include "HAL/PlatformTime.h"
#include "Misc/App.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#if PLATFORM_ANDROID
#include "GooglePADFunctionLibrary.h"
#include "IPlatformFilePak.h"
#include "PipelineStateCache.h"
#include "ShaderPipelineCache.h"
#endif

using LGCore::Tier;

namespace
{
	struct FPackRun
	{
		Tier::PackState S;
		Tier::EError LastError = Tier::EError::None;
		bool bRequestFailed = false;
		FString Line;
		Tier::EBlock Block = Tier::EBlock::None;
		long long Total = 0;
	};
	TMap<FString, FPackRun> GPacks;
	bool GHDWanted = false, GHDOn = false, GStarted = false, GHDCapable = false;
	// Play asked once for the HD pack's size (no download), so the preset's HD prompt can say it
	[[maybe_unused]] bool GHDInfoAsked = false;
	int64 GHDInfoTotal = 0;
	TSet<int32> GMountedChunks;
	[[maybe_unused]] TSet<int32> GHDLeaving; // chapters whose HD copy Play was told to remove at this start
	double GClock = 0.0;
	int32 GReached = 1;

	bool ProfileIsHighOrEpic()
	{
		const UDeviceProfile* P = UDeviceProfileManager::Get().GetActiveProfile();
		for (int32 Guard = 0; P && Guard < 16; ++Guard, P = P->GetParentProfile())
			// (and the current mid-range GPUs' Android_MidHD_Vulkan, DefaultDeviceProfiles.ini)
			// 1.0.33: the Mali-G57 7 GB+ profile takes the HD textures too
			if (P->GetName() == TEXT("Android_High") || P->GetName() == TEXT("Android_Epic") || P->GetName() == TEXT("Android_LowEnd_HD_Vulkan") || P->GetName() == TEXT("Android_MidHD_Vulkan")) return true;
		return false;
	}

	int32 QaForce()
	{
		const FString Saved = FPaths::ProjectSavedDir();
		if (IFileManager::Get().FileExists(*(Saved / TEXT("TierHD.off")))) return 0;
		if (IFileManager::Get().FileExists(*(Saved / TEXT("TierHD.on")))) return 1;
		return -1;
	}

	// Settings > HD textures Off
	FString UserOffFile() { return FPaths::ProjectSavedDir() / TEXT("HDTextures.off"); }
	bool UserOff() { return IFileManager::Get().FileExists(*UserOffFile()); }

	// iOS: set per device profile (DefaultDeviceProfiles.ini): 1 on A15+ devices with 6 GB or more, 0 elsewhere
	TAutoConsoleVariable<int32> CVarIOSTierHD(TEXT("lg.IOSTierHD"), 0, TEXT("iOS: 1 keeps the HD textures the package was cooked with (A15+ and 6 GB), 0 caps them to the base sizes at start-up"), ECVF_Default);

	void ApplyCaps(bool bHD)
	{
		if (UDeviceProfile* P = UDeviceProfileManager::Get().GetActiveProfile())
			if (UTextureLODSettings* L = P->GetTextureLODSettings())
			{
				int32 N = 0;
				const Tier::Cap* Caps = bHD ? Tier::HdCaps(N) : Tier::BaseCaps(N);
				const UEnum* Groups = StaticEnum<TextureGroup>();
				for (int32 I = 0; I < N; ++I)
				{
					const int64 G = Groups ? Groups->GetValueByNameString(UTF8_TO_TCHAR(Caps[I].Group)) : INDEX_NONE;
					if (G == INDEX_NONE) continue;
					FTextureLODGroup& Grp = L->GetTextureLODGroup(TextureGroup(G));
					Grp.MaxLODSize = Caps[I].MaxSize;
					Grp.MipFilter = bHD ? NAME_Linear : NAME_Point;
					Grp.SetupGroup();
				}
			}
		if (IConsoleVariable* Pool = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Streaming.PoolSize")))
			if (bHD) Pool->Set(Tier::HdPoolMB(Pool->GetInt()), ECVF_SetByCode);
	}

#if PLATFORM_ANDROID
	Tier::EPack ToPack(EGooglePADDownloadStatus D)
	{
		switch (D)
		{
		case EGooglePADDownloadStatus::AssetPack_DOWNLOAD_PENDING: return Tier::EPack::Pending;
		case EGooglePADDownloadStatus::AssetPack_DOWNLOADING: return Tier::EPack::Downloading;
		case EGooglePADDownloadStatus::AssetPack_TRANSFERRING: return Tier::EPack::Transferring;
		case EGooglePADDownloadStatus::AssetPack_DOWNLOAD_COMPLETED: return Tier::EPack::Completed;
		case EGooglePADDownloadStatus::AssetPack_DOWNLOAD_FAILED: return Tier::EPack::Failed;
		case EGooglePADDownloadStatus::AssetPack_DOWNLOAD_CANCELED: return Tier::EPack::Canceled;
		case EGooglePADDownloadStatus::AssetPack_WAITING_FOR_WIFI: return Tier::EPack::WaitingForWifi;
		case EGooglePADDownloadStatus::AssetPack_NOT_INSTALLED: return Tier::EPack::NotInstalled;
		case EGooglePADDownloadStatus::AssetPack_INFO_PENDING: return Tier::EPack::InfoPending;
		case EGooglePADDownloadStatus::AssetPack_INFO_FAILED: return Tier::EPack::InfoFailed;
		case EGooglePADDownloadStatus::AssetPack_REQUIRES_USER_CONFIRMATION: return Tier::EPack::NeedsConfirmation;
		default: return Tier::EPack::Unknown;
		}
	}

	Tier::EError ToError(EGooglePADErrorCode E)
	{
		switch (E)
		{
		case EGooglePADErrorCode::AssetPack_NO_ERROR: return Tier::EError::None;
		case EGooglePADErrorCode::AssetPack_NETWORK_ERROR:
		case EGooglePADErrorCode::AssetPack_NETWORK_UNRESTRICTED: return Tier::EError::Network;
		case EGooglePADErrorCode::AssetPack_INSUFFICIENT_STORAGE: return Tier::EError::Storage;
		case EGooglePADErrorCode::AssetPack_APP_UNAVAILABLE:
		case EGooglePADErrorCode::AssetPack_UNAVAILABLE:
		case EGooglePADErrorCode::AssetPack_API_NOT_AVAILABLE:
		case EGooglePADErrorCode::AssetPack_PLAY_STORE_NOT_FOUND:
		case EGooglePADErrorCode::AssetPack_APP_NOT_OWNED:
		case EGooglePADErrorCode::AssetPack_UNRECOGNIZED_INSTALLATION: return Tier::EError::Unavailable;
		default: return Tier::EError::Other;
		}
	}

	// mounts <pack assets>/<SubPath> if Play has the pack on the phone (stored as files)
	bool MountPack(const FString& Pack, const FString& SubPath, uint32 Order)
	{
		int32 Loc = 0;
		if (UGooglePADFunctionLibrary::GetAssetPackLocation(Pack, Loc) != EGooglePADErrorCode::AssetPack_NO_ERROR) return false;
		const EGooglePADStorageMethod Storage = UGooglePADFunctionLibrary::GetStorageMethod(Loc);
		const FString Assets = UGooglePADFunctionLibrary::GetAssetsPath(Loc);
		UGooglePADFunctionLibrary::ReleaseAssetPackLocation(Loc);
		if (Storage != EGooglePADStorageMethod::AssetPack_STORAGE_FILES || Assets.IsEmpty()) return false;
		const FString File = Assets / SubPath;
		FPakPlatformFile* Pak = static_cast<FPakPlatformFile*>(FPlatformFileManager::Get().FindPlatformFile(FPakPlatformFile::GetTypeName()));
		const bool bOk = Pak && IFileManager::Get().FileExists(*File) && Pak->Mount(*File, Order);
		UE_LOG(LogLastGod, Log, TEXT("LGPacks: mount %s (%s): %s"), *Pack, *File, bOk ? TEXT("ok") : TEXT("FAILED"));
		return bOk;
	}

	// a chapter's container inside its pack: paks/ in chN, hd/ in chN_hd (one asset namespace across all packs)
	FString ChunkFile(int32 Chunk, bool bHD = false) { return FString::Printf(TEXT("%s/pakchunk%d-Android_ASTC.pak"), bHD ? TEXT("hd") : TEXT("paks"), Chunk); }

	// whether Play has the pack's container on the phone (stored as files), as MountPack finds it, without mounting
	bool PackOnPhone(const FString& Pack, const FString& SubPath)
	{
		int32 Loc = 0;
		if (UGooglePADFunctionLibrary::GetAssetPackLocation(Pack, Loc) != EGooglePADErrorCode::AssetPack_NO_ERROR) return false;
		const EGooglePADStorageMethod Storage = UGooglePADFunctionLibrary::GetStorageMethod(Loc);
		const FString Assets = UGooglePADFunctionLibrary::GetAssetsPath(Loc);
		UGooglePADFunctionLibrary::ReleaseAssetPackLocation(Loc);
		return Storage == EGooglePADStorageMethod::AssetPack_STORAGE_FILES && !Assets.IsEmpty() && IFileManager::Get().FileExists(*(Assets / SubPath));
	}

	// a mount of this chunk would happen now (its HD or its standard pack is on the phone)
	bool ChunkOnPhone(int32 Chunk)
	{
		return (GHDWanted && PackOnPhone(UTF8_TO_TCHAR(Tier::ChapterPack(Chunk, true).c_str()), ChunkFile(Chunk, true)))
			|| PackOnPhone(UTF8_TO_TCHAR(Tier::ChapterPack(Chunk, false).c_str()), ChunkFile(Chunk));
	}

	bool MountChunk(int32 Chunk)
	{
		if (GMountedChunks.Contains(Chunk)) return true;
		const FString Hd = UTF8_TO_TCHAR(Tier::ChapterPack(Chunk, true).c_str()), Base = UTF8_TO_TCHAR(Tier::ChapterPack(Chunk, false).c_str());
		for (const bool bHD : Tier::MountOrder(GHDWanted, GHDLeaving.Contains(Chunk)))
			if (MountPack(bHD ? Hd : Base, ChunkFile(Chunk, bHD), 4))
			{
				GMountedChunks.Add(Chunk);
				return true;
			}
		return false;
	}

	// one poll of one pack through the rule; returns its status
	Tier::EPack Poll(const FString& Pack, const std::string& What, bool bChapter)
	{
		FPackRun& R = GPacks.FindOrAdd(Pack);
		Tier::EPack Status = Tier::EPack::Unknown;
		long long Done = 0, Total = 0;
		int32 State = 0;
		const EGooglePADErrorCode E = UGooglePADFunctionLibrary::GetDownloadState(Pack, State);
		if (E == EGooglePADErrorCode::AssetPack_NO_ERROR)
		{
			Status = ToPack(UGooglePADFunctionLibrary::GetDownloadStatus(State));
			Done = UGooglePADFunctionLibrary::GetBytesDownloaded(State);
			Total = UGooglePADFunctionLibrary::GetTotalBytesToDownload(State);
			UGooglePADFunctionLibrary::ReleaseDownloadState(State);
		}
		else R.LastError = ToError(E);
		if (R.bRequestFailed && (Status == Tier::EPack::NotInstalled || Status == Tier::EPack::Unknown)) Status = Tier::EPack::Failed;
		const Tier::Step St = Tier::Next(R.S, Status, R.LastError, GClock, Done, Total, What, bChapter);
		R.Block = St.Block;
		if (Total > 0) R.Total = Total;
		if (St.Action == Tier::EAction::Request)
		{
			const EGooglePADErrorCode RE = UGooglePADFunctionLibrary::RequestDownload({ Pack });
			R.bRequestFailed = RE != EGooglePADErrorCode::AssetPack_NO_ERROR;
			if (R.bRequestFailed) R.LastError = ToError(RE);
			UE_LOG(LogLastGod, Log, TEXT("LGPacks: request %s -> %d"), *Pack, int32(RE));
		}
		R.Line = UTF8_TO_TCHAR(St.Line.c_str());
		return Status;
	}

	// (a mount needs the pipeline cache's lock, which a compile may hold): a pack that finishes downloading is mounted
	// by this ticker only while no PSO is compiling or being precached; until then
	// it waits. When its map opens, PrepareMap waits too, under the gate, LGCore::Tier::MountWaitSeconds at most (the pack
	// held back during play was otherwise mounted right after the Continue tap, compiles or not). lg.PackMountWaitPSOs 0
	// mounts it at once in both places, as before
	TAutoConsoleVariable<int32> CVarPackMountWaitPSOs(TEXT("lg.PackMountWaitPSOs"), 1, TEXT("1.0.45: a finished chapter pack is mounted during play only while no PSO compile or precache is in flight (0 = at once)"));
	bool PSOsBusy() { return FShaderPipelineCache::NumPrecompilesRemaining() > 0 || PipelineStateCache::NumActivePrecacheRequests() > 0; }
	// PrepareMap's wait for one chunk: since when (real seconds), and when it last asked (the gate asks once a second; a
	// gap means the player left the gate, and the next try waits afresh)
	int32 GMountWaitChunk = 0;
	double GMountWaitFrom = 0.0, GMountWaitLast = 0.0;

	bool Tick(float Dt)
	{
		GClock += Dt;
		for (int32 C = Tier::FirstChapterChunk; C <= Tier::LastChapterChunk; ++C)
		{
			if (GMountedChunks.Contains(C)) continue;
			// merged Chapter Three waits until the player reaches Chapter Two (a player who stops earlier never downloads it)
			if (!Tier::ShouldFetch(C, GHDWanted, GReached)) continue;
			const FString Pack = UTF8_TO_TCHAR(Tier::ChapterPack(C, GHDWanted).c_str());
			if (Poll(Pack, Tier::ChunkLabel(C), false) == Tier::EPack::Completed && (CVarPackMountWaitPSOs.GetValueOnGameThread() == 0 || !PSOsBusy())) MountChunk(C);
		}
		if (GHDWanted && !GHDOn) Poll(TEXT("lgtier"), "HD textures", false);
		// a capable phone that has not asked for the HD pack: its size from Play, for the HD / Ultra prompt
		else if (GHDCapable && !GHDOn)
		{
			if (!GHDInfoAsked) { GHDInfoAsked = true; UGooglePADFunctionLibrary::RequestInfo({ TEXT("lgtier") }); }
			int32 State = 0;
			if (UGooglePADFunctionLibrary::GetDownloadState(TEXT("lgtier"), State) == EGooglePADErrorCode::AssetPack_NO_ERROR)
			{
				const int64 Total = UGooglePADFunctionLibrary::GetTotalBytesToDownload(State);
				if (Total > 0) GHDInfoTotal = Total;
				UGooglePADFunctionLibrary::ReleaseDownloadState(State);
			}
		}
		return true;
	}
#endif
}

namespace LGPacks
{
	void Startup()
	{
#if PLATFORM_ANDROID
		if (GStarted) return;
		GStarted = true;
		GHDCapable = Tier::WantsHD(int64(FPlatformMemory::GetConstants().TotalPhysical), ProfileIsHighOrEpic(), QaForce());
		GHDWanted = Tier::WantsHD(int64(FPlatformMemory::GetConstants().TotalPhysical), ProfileIsHighOrEpic(), QaForce(), UserOff());
		// (HD turned off in Settings: what Play kept of it goes, so the space comes back; a chapter's HD copy only once its
		// standard one is on the phone)
		// also where this version no longer draws HD textures on this phone (the PowerVR B-Series: about 870 MB lay there
		// unused), and each pack only when Tier::HDLeaves says so
		if (!GHDWanted && QaForce() < 0)
		{
			const ENetworkConnectionType Net = FPlatformMisc::GetNetworkConnectionType();
			const bool bOnline = Net != ENetworkConnectionType::None && Net != ENetworkConnectionType::AirplaneMode;
			const auto Leaves = [bOnline](const FString& Pack, const FString& File, bool bStandardThere)
			{
				if (!Tier::HDLeaves(bOnline, bStandardThere) || (!GHDCapable && !PackOnPhone(Pack, File))) return false;
				UGooglePADFunctionLibrary::RequestRemoval(Pack);
				UE_LOG(LogLastGod, Log, TEXT("LGPacks: %s is of no use here any more: Play removes it"), *Pack);
				return true;
			};
			Leaves(TEXT("lgtier"), TEXT("hd/pakchunk0-Android_ASTC_P.pak"), true);
			for (int32 C = Tier::FirstChapterChunk; C <= Tier::LastChapterChunk; ++C)
				if (Leaves(UTF8_TO_TCHAR(Tier::ChapterPack(C, true).c_str()), ChunkFile(C, true), PackOnPhone(UTF8_TO_TCHAR(Tier::ChapterPack(C, false).c_str()), ChunkFile(C)))) GHDLeaving.Add(C);
		}
		GHDOn = GHDWanted && MountPack(TEXT("lgtier"), TEXT("hd/pakchunk0-Android_ASTC_P.pak"), 102);
		if (GHDOn) { ApplyCaps(true); GPacks.FindOrAdd(TEXT("lgtier")).S.bMounted = true; }
		// no Graphics preset picked yet (a new install, or 1.0.34 before its one-time question) and no HD pack on the
		// phone: Play is not asked for the HD pack (about 870 MB) until the player picks HD or Ultra (LGCore/LGGraphicsPreset.h)
		if (!GHDOn && GHDWanted && ULGSaveSubsystem::SavedPreset() < 0 && QaForce() < 0) GHDWanted = false;
		for (int32 C = Tier::FirstChapterChunk; C <= Tier::LastChapterChunk; ++C) MountChunk(C);
		UE_LOG(LogLastGod, Log, TEXT("LGPacks: HD wanted %d, HD on %d, chapter packs mounted %d"), GHDWanted ? 1 : 0, GHDOn ? 1 : 0, GMountedChunks.Num());
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&Tick), 1.0f);
#elif PLATFORM_IOS
		// iOS: every chapter is inside the app (no packs to fetch); the package carries the HD cook and the device
		// profile says whether this device keeps it. No Settings row or notice: nothing to download.
		if (GStarted) return;
		GStarted = true;
		GHDCapable = Tier::IOSWantsHD(CVarIOSTierHD.GetValueOnGameThread(), QaForce());
		// Smooth and Balanced keep the base textures on an iPhone too (Saved/HDTextures.off, set by the preset)
		GHDOn = GHDWanted = GHDCapable && (QaForce() >= 0 || !UserOff());
		if (!GHDOn) ApplyCaps(false);
		UE_LOG(LogLastGod, Log, TEXT("LGPacks: iOS, HD textures %s (profile %s)"), GHDOn ? TEXT("kept") : TEXT("capped to base"), UDeviceProfileManager::Get().GetActiveProfile() ? *UDeviceProfileManager::Get().GetActiveProfile()->GetName() : TEXT("?"));
#endif
	}

	int32 BlockOf(const FString& MapPath)
	{
		const int32 Chunk = Tier::ChunkOfMap(TCHAR_TO_UTF8(*MapPath));
		if (Chunk == 0) return 0;
		const FPackRun* R = GPacks.Find(UTF8_TO_TCHAR(Tier::ChapterPack(Chunk, GHDWanted).c_str()));
		return R ? int32(R->Block) : 0;
	}

	FString LabelOf(const FString& MapPath)
	{
		const int32 Chunk = Tier::ChunkOfMap(TCHAR_TO_UTF8(*MapPath));
		return Chunk == 0 ? FString() : FString(UTF8_TO_TCHAR(Tier::ChunkLabel(Chunk).c_str()));
	}

	void RetryMap(const FString& MapPath)
	{
		const int32 Chunk = Tier::ChunkOfMap(TCHAR_TO_UTF8(*MapPath));
		if (Chunk == 0) return;
		for (const bool bHD : { false, true })
			if (FPackRun* R = GPacks.Find(UTF8_TO_TCHAR(Tier::ChapterPack(Chunk, bHD).c_str())))
			{
				Tier::Retry(R->S);
				R->bRequestFailed = false;
				R->LastError = Tier::EError::None;
				R->Block = Tier::EBlock::None;
			}
		UE_LOG(LogLastGod, Log, TEXT("LGPacks: Retry pressed for %s"), *MapPath);
	}

	bool HDCapable() { return GHDCapable; }
	bool HDUserOn() { return !UserOff(); }
	int64 HDBytesTotal() { const FPackRun* R = GPacks.Find(TEXT("lgtier")); return R && R->Total > 0 ? R->Total : GHDInfoTotal; }

	void SetHDUserOn(bool bOn)
	{
		if (bOn) IFileManager::Get().Delete(*UserOffFile(), false, true, true);
		else FFileHelper::SaveStringToFile(TEXT("HD textures turned off in Settings\n"), *UserOffFile());
		GHDWanted = GHDCapable && bOn;
		if (FPackRun* R = GPacks.Find(TEXT("lgtier")))
		{
			Tier::Retry(R->S);
			R->bRequestFailed = false;
		}
#if PLATFORM_ANDROID
		if (!bOn && !GHDOn) UGooglePADFunctionLibrary::CancelDownload({ TEXT("lgtier") });
#endif
		UE_LOG(LogLastGod, Log, TEXT("LGPacks: HD textures %s in Settings (applies at the next start)"), bOn ? TEXT("on") : TEXT("off"));
	}

	void NoteReached(int32 ReachedPart) { GReached = FMath::Max(GReached, ReachedPart); }

	bool HDOn() { return GHDOn; }
	bool HDWanted() { return GHDWanted; }

	bool PrepareMap(const FString& MapPath, FString& OutLine)
	{
		OutLine.Reset();
#if PLATFORM_ANDROID
		const int32 Chunk = Tier::ChunkOfMap(TCHAR_TO_UTF8(*MapPath));
		if (Chunk == 0 || !GStarted || GMountedChunks.Contains(Chunk)) return true;
		const std::string Label = Tier::ChunkLabel(Chunk);
		// a pack on the phone but not mounted yet (the ticker held it back while PSOs compiled) waits for them under
		// the gate, MountWaitSeconds at most, rather than mounting on the game thread right after the player's tap
		if (ChunkOnPhone(Chunk))
		{
			const double T = FPlatformTime::Seconds();
			if (GMountWaitChunk != Chunk || T - GMountWaitLast > 3.0) { GMountWaitChunk = Chunk; GMountWaitFrom = T; }
			GMountWaitLast = T;
			if (!Tier::MountNow(CVarPackMountWaitPSOs.GetValueOnGameThread() != 0, PSOsBusy(), T - GMountWaitFrom))
			{
				OutLine = UTF8_TO_TCHAR(Tier::PreparingLine(Label).c_str());
				UE_LOG(LogLastGod, Log, TEXT("LGPacks: %s waits for the PSO compiles before its mount (%.1f s)"), *MapPath, T - GMountWaitFrom);
				return false;
			}
			GMountWaitChunk = 0;
		}
		if (MountChunk(Chunk)) return true;
		Tier::EPack St = Poll(UTF8_TO_TCHAR(Tier::ChapterPack(Chunk, GHDWanted).c_str()), Label, true);
		if (St == Tier::EPack::Completed && MountChunk(Chunk)) return true;
		// a capable phone whose HD chapter cannot come: the standard one, if Play has it, rather than no chapter
		if (GHDWanted && MountPack(UTF8_TO_TCHAR(Tier::ChapterPack(Chunk, false).c_str()), ChunkFile(Chunk), 4)) { GMountedChunks.Add(Chunk); return true; }
		OutLine = GPacks.FindOrAdd(UTF8_TO_TCHAR(Tier::ChapterPack(Chunk, GHDWanted).c_str())).Line;
		return false;
#else
		return true;
#endif
	}

	FString TitleLine()
	{
		const FPackRun* R = GPacks.Find(TEXT("lgtier"));
		return R && GHDWanted && !GHDOn ? R->Line : FString();
	}

	FString Summary(int32& OutMountedChapters)
	{
		OutMountedChapters = GMountedChunks.Num();
		TArray<FString> Parts;
		for (const TPair<FString, FPackRun>& P : GPacks) Parts.Add(P.Key + TEXT(":") + (P.Value.S.bMounted ? TEXT("mounted") : P.Value.Line.Left(40)));
		for (int32 C : GMountedChunks) Parts.Add(FString::Printf(TEXT("chunk%d:mounted"), C));
		return FString::Join(Parts, TEXT(" | "));
	}
}
