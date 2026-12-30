// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// the high texture tier, engine-free so the tests check it. The high texture cook (characters 2048, world 1024, 6x6/4x4
// ASTC) ships in the on-demand Play asset pack "lgtier" (LastGod_UPL.xml). Google Play serves it only to phones that
// ask for it, and the game asks only on a capable phone: 6 GB of memory or more AND a device profile that runs High or
// Epic (the GPU rules in DefaultDeviceProfiles.ini). Every other phone never sees the pack. Once the pack is on the
// phone, the next launch mounts it over the base container (LGTierPack.cpp) and raises the texture caps and the
// streaming pool to the values below
#pragma once

#include <string>
#include <vector>

namespace LGCore
{
	struct Tier
	{
		static constexpr const char* PackName = "lgtier";
		static constexpr const char* PackFile = "hd/LastGod-Android_ASTC_P.pak"; // + .utoc / .ucas, under the pack's assets
		// 6 GB phones report 5.4-5.8 GiB of total memory; 5 GiB keeps every one of them and no 4 GB phone
		static constexpr long long MinRamBytes = 5368709120LL;

		// QaForce: -1 = no QA file, 0 = Saved/TierHD.off (never), 1 = Saved/TierHD.on (always, for the emulator)
		// bUserOff: Settings > HD textures Off (Saved/HDTextures.off): a capable phone that never asks again
		static bool WantsHD(long long RamBytes, bool bHighOrEpicProfile, int QaForce, bool bUserOff = false);

		// the HIGH tier's texture caps (must match Scripts/android_tier_hd.py, a test checks it) and streaming pools
		struct Cap { const char* Group; int MaxSize; };
		static const Cap* HdCaps(int& OutCount);
		// iOS: the base tier's caps (= the [Android DeviceProfile] sizes), applied on an iPhone/iPad whose device
		// profile sets lg.IOSTierHD=0 (the iOS package carries the HD cook; see DefaultDeviceProfiles.ini [IOS])
		static const Cap* BaseCaps(int& OutCount);
		// lg.IOSTierHD from the device profile; QaForce as for WantsHD (Saved/TierHD.on / .off)
		static bool IOSWantsHD(int ProfileTier, int QaForce) { return QaForce >= 0 ? QaForce == 1 : ProfileTier != 0; }
		static int HdPoolMB(int CurrentPoolMB) { return CurrentPoolMB >= 900 ? 1400 : CurrentPoolMB >= 800 ? 1200 : 900; }

		// Play's AssetPackDownloadStatus, as the GooglePAD plugin reports it
		enum class EPack { Unknown, Pending, Downloading, Transferring, Completed, Failed, Canceled, WaitingForWifi, NotInstalled, InfoPending, InfoFailed, NeedsConfirmation };
		enum class EError { None, Network, Storage, Unavailable, Other };
		enum class EAction { None, Request };
		struct PackState
		{
			bool bMounted = false;   // the pack was on the phone at launch and its container is mounted
			bool bRequested = false; // a download was asked for in this session
			int Retries = 0;         // failed downloads retried in this session
			double NextRetryAt = -1; // seconds (game clock) of the next retry, -1 = none planned
		};
		// why a chapter cannot open (the gate shows the reason with Retry and Back); None = still coming
		enum class EBlock { None, Offline, NoSpace, Unavailable, Failed };
		struct Step { EAction Action = EAction::None; std::string Line; EBlock Block = EBlock::None; };
		static constexpr int MaxRetries = 3;
		static constexpr double FirstRetryDelay = 30.0; // then 60, 120
		// one poll (about once a second): what to do and the status line for the title screen ("" = show nothing)
		// What names the pack in the lines ("HD textures", "Chapter III"); bChapter: a chapter the player is waiting to enter
		static Step Next(PackState& S, EPack Status, EError LastError, double Now, long long BytesDone, long long BytesTotal,
			const std::string& What = "HD textures", bool bChapter = false);

		// a chapter pack on the phone is mounted only while no PSO compiles or is precached (bWait:
		// lg.PackMountWaitPSOs). The packs' ticker waits as long as that takes; a map that opens waits under the gate
		// MountWaitSeconds at most, then mounts anyway (the player is never held at the gate for good)
		static constexpr double MountWaitSeconds = 8.0;
		static bool MountNow(bool bWait, bool bPSOsBusy, double WaitedSeconds = 0.0) { return !bWait || !bPSOsBusy || WaitedSeconds >= MountWaitSeconds; }
		// the gate's line meanwhile ("Chapter Two downloaded: getting it ready")
		static std::string PreparingLine(const std::string& What) { return What + " downloaded: getting it ready"; }

		// which of a chapter's two packs is mounted (true = the HD copy), in this order until one is on the phone. It
		// is the same chapter, drawn at the standard sizes (only lgtier raises the caps, as on an iPhone with
		// lg.IOSTierHD=0): nothing to download again and nothing to wait for. bLeaving: Play was told this launch to
		// remove it, so its files may go at any moment
		static std::vector<bool> MountOrder(bool bHDWanted, bool bLeaving) { return bHDWanted ? std::vector<bool>{ true, false } : bLeaving ? std::vector<bool>{ false } : std::vector<bool>{ false, true }; }
		// whether an HD pack goes from a phone that does not use it, so the space comes back. Never while offline, and
		// only where the standard one is on the phone too (lgtier's is the game itself, so that one goes at once). An
		// only copy stays: it is what MountOrder plays from. Also for a player who turned HD textures off himself (his
		// only copy of Chapter Three went at the next start, and the chapter was shut until the standard one had come,
		// for good without a connection; a chapter's HD copy is 15 to 17 MB, lgtier's 1.1 GB is what gives the space
		// back)
		static bool HDLeaves(bool bOnline, bool bStandardThere) { return bOnline && bStandardThere; }

		// the player pressed Retry on the gate: the next poll asks Play again, with a fresh set of automatic retries
		static void Retry(PackState& S) { S.bRequested = false; S.Retries = 0; S.NextRetryAt = -1; }
		// the gate (a menu page over the title or the chapter's end, so nothing behind it can be played): its title, its
		// text (the reason, the status line, and that the progress is kept) and its rows: Back only while the pack is
		// coming, Retry and Back once it is blocked. Back = the title menu (or the page it was opened from), progress kept
		static std::string GateTitle(const std::string& What) { return What; }
		static std::string GateReason(EBlock B);
		static std::string GateBody(EBlock B, const std::string& Line);
		static std::vector<std::string> GateRows(EBlock B);

		// the HD tier's one-time notice (capable phones, while it downloads) and its Settings row
		static bool ShowHDNotice(bool bCapable, bool bWanted, bool bOn, bool bSeen) { return bCapable && bWanted && !bOn && !bSeen; }
		static std::string HDNoticeText(long long BytesTotal);
		static std::string HDSettingRow(bool bUserOn) { return std::string("HD textures   < ") + (bUserOn ? "On" : "Off") + " >"; }
		// the line under the Settings rows: what the row does now and when it applies
		static std::string HDSettingLine(bool bUserOn, bool bOn, const std::string& DownloadLine);

		// packs per merged chapter (Book One = three chapters + an epilogue): the chunk a map's containers are in
		// (DefaultGame.ini's asset manager rules; 0 = the OBB = merged Chapter One and the Epilogue, 2 = Chapter Two,
		// 3 = Chapter Three) and the pack that holds that chunk (ch2 / ch3, or ch2_hd / ch3_hd from the high texture cook)
		static int ChunkOfMap(const std::string& MapPath);
		static std::string ChapterPack(int Chunk, bool bHD);
		static std::string ChunkLabel(int Chunk); // "Chapter Two", "Chapter Three"
		static constexpr int FirstChapterChunk = 2, LastChapterChunk = 3;
		// ch2 is fast-follow (Play downloads it right after the install); ch3 and every _hd pack are on-demand
		static bool IsFastFollow(int Chunk, bool bHD);
		// whether the game asks Play for a chunk's pack yet: ch2 at once (fast-follow, usually already there; its HD copy
		// from part III on), ch3 / ch3_hd once the player has reached part IV (merged Chapter Two), so a player who never
		// gets that far never downloads it and one who does finds it ready. ReachedPart = ULGSaveGame::Reached (1..10).
		static bool ShouldFetch(int Chunk, bool bHD, int ReachedPart);
	};
}
