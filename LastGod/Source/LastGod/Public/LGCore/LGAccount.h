// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// the optional player account (Play Games Services v2 on Android, Game Center on iOS), engine-free so
// Tests/run-tests.sh checks it. Sign-in is automatic and silent; the game never waits for it and never asks for it:
// without it (offline, no Play Games, Game Center off) everything plays as before.
//   Cloud save   the progress slot goes to Play Games Saved Games / Game Center saved games, with a short description
//                (MetaToString) so the choice below is made without downloading the save. A cloud copy replaces the
//                local one on its own only when this install has no progress at all (a new phone, a reinstall); when
//                both exist and the cloud is further, Settings offers it and the player decides. Nothing else is synced
//                (purchases come back from the store, settings stay per device).
//   Player record  the minimal row the studio's service keeps (RecordJson): exactly the fields listed there, no email,
//                no name, no advertising id.
#pragma once

#include <string>
#include <utility>
#include <vector>

namespace LGCore
{
	struct Account
	{
		enum class EState { Off, SigningIn, SignedIn, Unavailable };

		// the Settings row: "Sign in / Cloud save   < Signed in >" and its states
		// 1.0.50, iPhone and iPad: "Game Center   < Signed in >", and the line under it promises no cloud. The app is not signed
		// for iCloud (Build/IOS/Resources/LastGod.entitlements), so nothing is saved there: progress is on the device and in its
		// backup, and Game Center only signs in
		static constexpr const char* RowLabel = "Sign in / Cloud save";
		static constexpr const char* RowLabelIos = "Game Center";
		static const char* Label(bool bIos) { return bIos ? RowLabelIos : RowLabel; }
		static std::string SettingsRow(EState S, bool bCloudOffer, bool bIos);
		// the line under the Settings page when the row is picked (what it does, honestly)
		static std::string RowHint(EState S, bool bIos);
		// all that the Settings page says about the account in one number. The answer to a sign-in comes after the
		// page was drawn (Google's or Apple's window is over the game meanwhile), a further cloud save later still: when the
		// number has changed, the open page is drawn again
		static int PageKey(EState S, bool bCloudOffer) { return static_cast<int>(S) * 2 + (bCloudOffer ? 1 : 0); }
		// the marked row of the page drawn again: the one that reads the same (the cloud save's two rows push the ones below
		// them down), else, its own words having changed, the one in the same place
		static int MarkedRow(const std::vector<std::string>& Rows, const std::string& Marked, int Index);

		// --- cloud save
		struct SaveMeta
		{
			bool bExists = false;
			int Reached = 0;            // the furthest part opened (Book One 1..10, Book Two 11..)
			long long PlaySeconds = 0;
			long long SavedAtUnix = 0;
		};
		enum class ECloud { Nothing, Upload, RestoreNow, Offer };
		static constexpr long long PlaySlackSeconds = 60;
		static ECloud Choose(const SaveMeta& Local, const SaveMeta& Cloud);
		static std::string MetaToString(const SaveMeta& M);   // "tlg1;r=5;t=3600;at=1764260000"
		static SaveMeta MetaFromString(const std::string& S); // anything malformed: bExists = false
		// uploads after a save is written, at most once per UploadEverySeconds (a checkpoint storm never floods it)
		static constexpr long long UploadEverySeconds = 300;
		static bool ShouldUpload(bool bSignedIn, bool bDirty, long long LastUploadUnix, long long NowUnix);
		static std::string OfferRow(const SaveMeta& Cloud);   // "Use cloud save (Chapter 5, 3 h 10 min played)"
		// Google's own "Create a Play Games profile" window. Its library asks by itself at every start. The question
		// stays (a profile signs in without a window, at a first start too, so a cloud save is offered as before); the
		// window is
		// opened by itself only once there is something to keep: a part finished, or a purchase (LastGod_UPL.xml holds it back
		// until then; a tap on the Settings row always opens it)
		static constexpr int KeepFromPart = 2;
		static bool WorthKeeping(const SaveMeta& Local, bool bOwnsPaid) { return bOwnsPaid || (Local.bExists && Local.Reached >= KeepFromPart); }

		// --- the player record
		struct Record
		{
			std::string PlayerId, Platform, DeviceModel, AppVersion; // (no country: dropped, no location of any kind)
			long long InstallDateUnix = 0;
			int HighestChapter = 0;
			std::vector<std::pair<std::string, long long>> Purchases; // product id, when the store first confirmed it
		};
		// the record as JSON; empty when not signed in (nothing is sent without sign-in). It carries no player id
		static std::string RecordJson(const Record& R);
		// the whole body: {"auth":{"kind":"play_games","code":...}} or the Game Center signature fields, plus the record
		static std::string PlayGamesAuthJson(const std::string& Code);
		static std::string GameCenterAuthJson(const std::string& TeamPlayerId, const std::string& PublicKeyUrl, const std::string& SignatureB64, const std::string& SaltB64, long long TimestampMs);
		static std::string PlayerBody(const std::string& AuthJson, const std::string& RecordJson) { return "{\"auth\":" + AuthJson + ",\"record\":" + RecordJson + "}"; }
		// to and from the settings file
		static std::vector<std::pair<std::string, long long>> DatesFromSave(const std::string& S);
		static std::string DatesToSave(const std::vector<std::pair<std::string, long long>>& D);
		// adds ids not yet dated (dated Now), keeps the earlier date for the rest
		static std::vector<std::pair<std::string, long long>> NoteOwned(const std::vector<std::pair<std::string, long long>>& D, const std::vector<std::string>& OwnedPaid, long long NowUnix);
	};
}
