// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGCore/LGAccount.h"

#include <cctype>
#include <cstdio>
#include <sstream>

namespace LGCore
{
	std::string Account::SettingsRow(EState S, bool bCloudOffer, bool bIos)
	{
		const char* Word = "Off";
		switch (S)
		{
		case EState::SigningIn: Word = "Signing in..."; break;
		case EState::SignedIn: Word = bCloudOffer ? "Cloud save found" : "Signed in"; break;
		case EState::Unavailable: Word = "Not available"; break;
		default: break;
		}
		return std::string(Label(bIos)) + "   < " + Word + " >";
	}

	std::string Account::RowHint(EState S, bool bIos)
	{
		const std::string Service = bIos ? "Game Center" : "Google Play Games";
		const std::string Kept = "Your progress is kept on this device and in its backup; Game Center only signs you in.";
		switch (S)
		{
		case EState::SignedIn: return "Signed in with " + Service + ". " + (bIos ? Kept : std::string("Your progress is saved to the cloud.")) + " Purchases come back with Restore purchases.";
		case EState::SigningIn: return "Signing in with " + Service + "...";
		case EState::Unavailable: return Service + " is not available on this device. The game plays fully without it.";
		default:
			if (bIos) return "Optional. " + Kept + " The game plays fully without it.";
			return "Optional. Sign in with " + Service + " to keep your progress in the cloud. The game plays fully without it.";
		}
	}

	int Account::MarkedRow(const std::vector<std::string>& Rows, const std::string& Marked, int Index)
	{
		if (Index >= 0 && Index < static_cast<int>(Rows.size()) && Rows[Index] == Marked) return Index;
		for (std::size_t I = 0; I < Rows.size(); ++I) if (Rows[I] == Marked) return static_cast<int>(I);
		return Index;
	}

	Account::ECloud Account::Choose(const SaveMeta& Local, const SaveMeta& Cloud)
	{
		if (!Cloud.bExists) return Local.bExists ? ECloud::Upload : ECloud::Nothing;
		if (!Local.bExists) return ECloud::RestoreNow;
		const bool bCloudFurther = Cloud.Reached > Local.Reached
			|| (Cloud.Reached == Local.Reached && Cloud.PlaySeconds > Local.PlaySeconds + PlaySlackSeconds);
		if (bCloudFurther) return ECloud::Offer;
		const bool bSame = Cloud.Reached == Local.Reached && Cloud.PlaySeconds >= Local.PlaySeconds;
		return bSame ? ECloud::Nothing : ECloud::Upload;
	}

	std::string Account::MetaToString(const SaveMeta& M)
	{
		return "tlg1;r=" + std::to_string(M.Reached) + ";t=" + std::to_string(M.PlaySeconds) + ";at=" + std::to_string(M.SavedAtUnix);
	}

	static bool ReadNumber(const std::string& S, const std::string& Key, long long& Out)
	{
		const std::size_t K = S.find(";" + Key + "=");
		if (K == std::string::npos) return false;
		std::size_t I = K + Key.size() + 2;
		if (I >= S.size() || !std::isdigit(static_cast<unsigned char>(S[I]))) return false;
		long long N = 0;
		for (; I < S.size() && std::isdigit(static_cast<unsigned char>(S[I])); ++I)
		{
			N = N * 10 + (S[I] - '0');
			if (N > 100000000000LL) return false;
		}
		Out = N;
		return true;
	}

	Account::SaveMeta Account::MetaFromString(const std::string& S)
	{
		SaveMeta M;
		if (S.rfind("tlg1;", 0) != 0) return M;
		long long R = 0, T = 0, At = 0;
		if (!ReadNumber(S, "r", R) || !ReadNumber(S, "t", T) || !ReadNumber(S, "at", At)) return M;
		if (R < 1 || R > 100) return M;
		M.bExists = true;
		M.Reached = static_cast<int>(R);
		M.PlaySeconds = T;
		M.SavedAtUnix = At;
		return M;
	}

	bool Account::ShouldUpload(bool bSignedIn, bool bDirty, long long LastUploadUnix, long long NowUnix)
	{
		if (!bSignedIn || !bDirty) return false;
		return LastUploadUnix <= 0 || NowUnix < LastUploadUnix || NowUnix - LastUploadUnix >= UploadEverySeconds;
	}

	std::string Account::OfferRow(const SaveMeta& Cloud)
	{
		const long long Min = Cloud.PlaySeconds / 60;
		std::string Played = Min >= 60 ? std::to_string(Min / 60) + " h " + std::to_string(Min % 60) + " min" : std::to_string(Min) + " min";
		const std::string Where = Cloud.Reached > 10 ? "Book Two, Chapter " + std::to_string(Cloud.Reached - 10) : "Book One, part " + std::to_string(Cloud.Reached);
		return "Use cloud save (" + Where + ", " + Played + " played)";
	}

	static std::string JsonString(const std::string& S, std::size_t Max)
	{
		std::string Out = "\"";
		std::size_t N = 0;
		for (const char C : S)
		{
			if (++N > Max) break;
			const unsigned char U = static_cast<unsigned char>(C);
			if (C == '"' || C == '\\') { Out += '\\'; Out += C; }
			else if (U < 0x20) { char Buf[8]; std::snprintf(Buf, sizeof(Buf), "\\u%04x", U); Out += Buf; }
			else Out += C;
		}
		return Out + "\"";
	}

	std::string Account::RecordJson(const Record& R)
	{
		if (R.PlayerId.empty()) return std::string();
		// (no player id in the body: the service takes it only from the verified sign-in sent beside it)
		std::string J = "{\"platform\":" + JsonString(R.Platform, 16)
			+ ",\"deviceModel\":" + JsonString(R.DeviceModel, 64)
			+ ",\"appVersion\":" + JsonString(R.AppVersion, 32)
			+ ",\"installDate\":" + std::to_string(R.InstallDateUnix < 0 ? 0 : R.InstallDateUnix)
			+ ",\"highestChapter\":" + std::to_string(R.HighestChapter < 0 ? 0 : R.HighestChapter)
			+ ",\"purchases\":[";
		bool bFirst = true;
		for (const auto& P : R.Purchases)
		{
			if (!bFirst) J += ",";
			bFirst = false;
			J += "{\"productId\":" + JsonString(P.first, 40) + ",\"date\":" + std::to_string(P.second < 0 ? 0 : P.second) + "}";
		}
		return J + "]}";
	}

	std::string Account::PlayGamesAuthJson(const std::string& Code)
	{
		return "{\"kind\":\"play_games\",\"code\":" + JsonString(Code, 2048) + "}";
	}

	std::string Account::GameCenterAuthJson(const std::string& TeamPlayerId, const std::string& PublicKeyUrl, const std::string& SignatureB64, const std::string& SaltB64, long long TimestampMs)
	{
		return "{\"kind\":\"game_center\",\"teamPlayerId\":" + JsonString(TeamPlayerId, 128) + ",\"publicKeyUrl\":" + JsonString(PublicKeyUrl, 512)
			+ ",\"signature\":" + JsonString(SignatureB64, 4096) + ",\"salt\":" + JsonString(SaltB64, 256) + ",\"timestamp\":" + std::to_string(TimestampMs < 0 ? 0 : TimestampMs) + "}";
	}

	std::vector<std::pair<std::string, long long>> Account::DatesFromSave(const std::string& S)
	{
		std::vector<std::pair<std::string, long long>> Out;
		std::stringstream In(S);
		std::string Item;
		while (std::getline(In, Item, ','))
		{
			const std::size_t Eq = Item.find('=');
			if (Eq == std::string::npos || Eq == 0) continue;
			long long N = 0;
			bool bOk = Eq + 1 < Item.size();
			for (std::size_t I = Eq + 1; I < Item.size() && bOk; ++I)
			{
				if (!std::isdigit(static_cast<unsigned char>(Item[I]))) bOk = false;
				else N = N * 10 + (Item[I] - '0');
			}
			if (bOk) Out.push_back({ Item.substr(0, Eq), N });
		}
		return Out;
	}

	std::string Account::DatesToSave(const std::vector<std::pair<std::string, long long>>& D)
	{
		std::string S;
		for (const auto& P : D)
		{
			if (!S.empty()) S += ",";
			S += P.first + "=" + std::to_string(P.second);
		}
		return S;
	}

	std::vector<std::pair<std::string, long long>> Account::NoteOwned(const std::vector<std::pair<std::string, long long>>& D, const std::vector<std::string>& OwnedPaid, long long NowUnix)
	{
		std::vector<std::pair<std::string, long long>> Out;
		// only what is owned now is reported (a refunded item leaves the record)
		for (const std::string& Id : OwnedPaid)
		{
			long long When = NowUnix;
			for (const auto& P : D)
				if (P.first == Id) { When = P.second; break; }
			Out.push_back({ Id, When });
		}
		return Out;
	}
}
