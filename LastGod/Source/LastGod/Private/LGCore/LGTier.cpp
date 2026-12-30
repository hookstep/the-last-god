// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGCore/LGTier.h"

namespace LGCore
{
	namespace
	{
		const Tier::Cap GHdCaps[] = {
			{ "TEXTUREGROUP_World", 1024 },
			{ "TEXTUREGROUP_WorldNormalMap", 1024 },
			{ "TEXTUREGROUP_WorldSpecular", 512 },
			{ "TEXTUREGROUP_Character", 2048 },
			{ "TEXTUREGROUP_CharacterNormalMap", 1024 },
			{ "TEXTUREGROUP_CharacterSpecular", 1024 },
			{ "TEXTUREGROUP_Weapon", 1024 },
			{ "TEXTUREGROUP_WeaponNormalMap", 1024 },
			{ "TEXTUREGROUP_WeaponSpecular", 512 },
			{ "TEXTUREGROUP_Vehicle", 1024 },
			{ "TEXTUREGROUP_VehicleNormalMap", 512 },
			{ "TEXTUREGROUP_VehicleSpecular", 512 },
			{ "TEXTUREGROUP_Effects", 1024 },
			{ "TEXTUREGROUP_Skybox", 2048 },
		};

		// iOS: the base tier's caps (the [Android DeviceProfile] sizes, a test checks it). The iOS package is cooked
		// at the HD sizes ([IOS DeviceProfile]); a device whose profile sets lg.IOSTierHD=0 caps back to these at start-up
		const Tier::Cap GBaseCaps[] = {
			{ "TEXTUREGROUP_World", 512 },
			{ "TEXTUREGROUP_WorldNormalMap", 256 },
			{ "TEXTUREGROUP_WorldSpecular", 256 },
			{ "TEXTUREGROUP_Character", 512 },
			{ "TEXTUREGROUP_CharacterNormalMap", 512 },
			{ "TEXTUREGROUP_CharacterSpecular", 256 },
			{ "TEXTUREGROUP_Weapon", 512 },
			{ "TEXTUREGROUP_WeaponNormalMap", 256 },
			{ "TEXTUREGROUP_WeaponSpecular", 256 },
			{ "TEXTUREGROUP_Vehicle", 512 },
			{ "TEXTUREGROUP_VehicleNormalMap", 256 },
			{ "TEXTUREGROUP_VehicleSpecular", 256 },
			{ "TEXTUREGROUP_Effects", 512 },
			{ "TEXTUREGROUP_Skybox", 1024 },
			{ "TEXTUREGROUP_Project01", 1024 },
			{ "TEXTUREGROUP_Project02", 512 },
		};

		std::string Megabytes(long long Bytes) { return std::to_string((Bytes + 512 * 1024) / (1024 * 1024)) + " MB"; }
	}

	bool Tier::WantsHD(long long RamBytes, bool bHighOrEpicProfile, int QaForce, bool bUserOff)
	{
		if (QaForce >= 0) return QaForce == 1;
		return RamBytes >= MinRamBytes && bHighOrEpicProfile && !bUserOff;
	}

	std::string Tier::GateReason(EBlock B)
	{
		switch (B)
		{
		case EBlock::Offline: return "No connection";
		case EBlock::NoSpace: return "Not enough free space";
		case EBlock::Unavailable: return "Not available on this install";
		case EBlock::Failed: return "The download failed";
		default: return "Downloading";
		}
	}

	std::string Tier::GateBody(EBlock B, const std::string& Line)
	{
		std::string Out = GateReason(B) + "\n\n" + (Line.empty() ? std::string("Waiting for Google Play") : Line) + "\n\n";
		Out += B == EBlock::None ? "The chapter opens by itself when it is in. Back returns to the menu: your progress is kept."
			: "Retry asks again. Back returns to the menu: your progress is kept.";
		return Out;
	}

	std::vector<std::string> Tier::GateRows(EBlock B)
	{
		if (B == EBlock::None) return { "Back" };
		return { "Retry", "Back" };
	}

	std::string Tier::HDNoticeText(long long BytesTotal)
	{
		return "Sharper HD textures are downloading in the background" + (BytesTotal > 0 ? " (" + Megabytes(BytesTotal) + ")" : std::string()) +
			".\nKeep playing: they apply the next time you start the game.\n\nSettings > HD textures turns them off.";
	}

	std::string Tier::HDSettingLine(bool bUserOn, bool bOn, const std::string& DownloadLine)
	{
		if (!bUserOn) return bOn ? "HD textures are off: standard textures from the next start." : "HD textures are off.";
		if (bOn) return "HD textures are on.";
		return DownloadLine.empty() ? "HD textures: they apply the next time you start the game." : DownloadLine;
	}

	const Tier::Cap* Tier::BaseCaps(int& OutCount)
	{
		OutCount = int(sizeof(GBaseCaps) / sizeof(GBaseCaps[0]));
		return GBaseCaps;
	}

	const Tier::Cap* Tier::HdCaps(int& OutCount)
	{
		OutCount = int(sizeof(GHdCaps) / sizeof(GHdCaps[0]));
		return GHdCaps;
	}

	Tier::Step Tier::Next(PackState& S, EPack Status, EError LastError, double Now, long long BytesDone, long long BytesTotal, const std::string& What, bool bChapter)
	{
		Step R;
		if (S.bMounted) return R; // HD already on: nothing to say
		const std::string Size = BytesTotal > 0 ? " (" + Megabytes(BytesTotal) + ")" : "";
		auto Request = [&](const std::string& Line) { R.Action = EAction::Request; S.bRequested = true; S.NextRetryAt = -1; R.Line = Line; };
		switch (Status)
		{
		case EPack::Completed:
			R.Line = bChapter ? What + " downloaded" : What + " downloaded: they load the next time you start the game";
			return R;
		case EPack::Downloading:
		case EPack::Transferring:
		{
			const long long Pct = BytesTotal > 0 ? (BytesDone * 100) / BytesTotal : 0;
			R.Line = "Downloading " + What + ": " + std::to_string(Pct < 0 ? 0 : Pct > 100 ? 100 : Pct) + "% of " + (BytesTotal > 0 ? Megabytes(BytesTotal) : std::string("the pack"));
			return R;
		}
		case EPack::Pending:
		case EPack::InfoPending:
			R.Line = What + ": waiting for Google Play";
			return R;
		case EPack::WaitingForWifi:
			R.Line = What + " will download on Wi-Fi" + Size;
			return R;
		case EPack::NeedsConfirmation:
			R.Line = What + " needs the game installed from Google Play";
			if (bChapter) R.Block = EBlock::Unavailable;
			return R;
		case EPack::Unknown:
		case EPack::NotInstalled:
			// not on the phone: ask once per session (a download Play keeps from an earlier launch shows up as Downloading)
			if (!S.bRequested) { Request(What + ": starting the download"); return R; }
			if (S.NextRetryAt < 0) { R.Line = What + ": starting the download"; return R; }
			break; // a retry is planned (the request was refused): fall through to the failure handling below
		case EPack::Failed:
		case EPack::InfoFailed:
		case EPack::Canceled:
			break;
		}
		// failed, cancelled, or refused
		if (LastError == EError::Storage)
		{
			R.Line = bChapter ? "Not enough free space for " + What + Size + ": free some space and try again" : "Not enough free space for the " + What + Size + ": the game runs with standard textures";
			if (bChapter) R.Block = EBlock::NoSpace;
			return R;
		}
		if (LastError == EError::Unavailable)
		{
			R.Line = bChapter ? What + " is not available: the game needs to be installed from Google Play" : "";
			if (bChapter) R.Block = EBlock::Unavailable;
			return R;
		}
		if (S.Retries >= MaxRetries)
		{
			R.Line = bChapter ? What + " needs a one-time download: connect to the internet and try again" : What + " could not download (no connection?): the game runs with standard textures and tries again next launch";
			if (bChapter) R.Block = LastError == EError::Other ? EBlock::Failed : EBlock::Offline;
			return R;
		}
		if (S.NextRetryAt < 0) S.NextRetryAt = Now + FirstRetryDelay * double(1 << S.Retries);
		if (Now >= S.NextRetryAt)
		{
			++S.Retries;
			Request(What + ": trying the download again");
			return R;
		}
		R.Line = What + ": download failed, trying again in " + std::to_string(int(S.NextRetryAt - Now + 0.999)) + " s";
		// (a chapter the player waits for: Retry now or Back, while the automatic retry counts down)
		if (bChapter) R.Block = LastError == EError::Network ? EBlock::Offline : EBlock::Failed;
		return R;
	}

	int Tier::ChunkOfMap(const std::string& MapPath)
	{
		// Book One's merged chapters: Chapter One (village, gorge, Cinderwood) is in the OBB (chunk 0); Chapter Two's maps are
		// chunk 2, Chapter Three's chunk 3 (DefaultGame.ini's asset manager rules, a test keeps the two in step)
		static const char* Maps[] = { "L_Chapter4_Stormteeth", "L_Chapter5_Kessa", "L_Chapter6_Undernight",
			"L_Chapter7_LongHall", "L_Chapter8_Hallowmount", "L_Chapter9_Starwound" };
		const size_t Slash = MapPath.find_last_of('/');
		std::string Name = Slash == std::string::npos ? MapPath : MapPath.substr(Slash + 1);
		const size_t Dot = Name.find('.');
		if (Dot != std::string::npos) Name = Name.substr(0, Dot);
		for (int I = 0; I < 6; ++I) if (Name == Maps[I]) return I < 3 ? 2 : 3;
		return 0;
	}

	std::string Tier::ChapterPack(int Chunk, bool bHD)
	{
		if (Chunk < FirstChapterChunk || Chunk > LastChapterChunk) return "";
		return "ch" + std::to_string(Chunk) + (bHD ? "_hd" : "");
	}

	std::string Tier::ChunkLabel(int Chunk)
	{
		return Chunk == 2 ? "Chapter Two" : Chunk == 3 ? "Chapter Three" : "this chapter";
	}

	bool Tier::IsFastFollow(int Chunk, bool bHD)
	{
		return Chunk == 2 && !bHD;
	}

	bool Tier::ShouldFetch(int Chunk, bool bHD, int ReachedPart)
	{
		if (Chunk < FirstChapterChunk || Chunk > LastChapterChunk) return false;
		if (Chunk == 2) return bHD ? ReachedPart >= 3 : true; // the fast-follow pack: Play has usually brought it already
		return ReachedPart >= 4;                            // Chapter Three: asked for once Chapter Two (part IV) is reached
	}
}
