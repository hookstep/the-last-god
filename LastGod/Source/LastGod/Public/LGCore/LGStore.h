// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// iOS: what each store build shows and asks, engine-free so Tests/run-tests.sh checks it.
//   MainMenuRows   the title menu's rows after Continue / New Game. Android keeps "Rate on Google Play" and "Quit"; iOS
//                  shows "Rate on App Store" and no Quit; before 1.0.41 it showed neither (App Review 2.3.10: no other store's name; an iOS app is never quit from inside, so
//                  no Quit row); desktop builds keep both as before.
//   App Store update card: the iTunes lookup answer (https://itunes.apple.com/lookup?bundleId=...) gives the live
//                  version; the card shows when it is newer than the installed one, the device's iOS can run it, and
//                  "Not now" was not picked in the last SnoozeLaunches launches. Apple has no in-app update API, so
//                  "Update now" opens the App Store page.
#pragma once

#include <string>
#include <vector>

namespace LGCore
{
	struct Store
	{
		enum class EStore { GooglePlay, AppStore, Desktop };

		static constexpr const char* RateRow = "Rate on Google Play";
		// the iOS row, which opens the App Store's write-a-review page
		static constexpr const char* RateRowIos = "Rate on App Store";
		static constexpr const char* AppStoreReviewUrl = "itms-apps://itunes.apple.com/app/id6838025166?action=write-review";
		static constexpr const char* QuitRow = "Quit";
		// bNoShop: nothing is sold in this build (LGCore::Shop::Sells): no Shop row and no row that names a phone store
		static std::vector<std::string> MainMenuRows(EStore S, bool bNoShop = false);

		static constexpr const char* BundleId = "com.example.lastgod";
		static constexpr const char* AppStoreId = "6838025166";
		static constexpr const char* LookupUrl = "https://itunes.apple.com/lookup?bundleId=com.example.lastgod";
		// the App Store app's page for this game (itms-apps opens the App Store app, not Safari)
		static constexpr const char* AppStorePage = "itms-apps://apps.apple.com/app/id6838025166";

		// -1 / 0 / 1 like strcmp, numerically per dot-separated part ("1.0.31" < "1.0.100"; "1.1" == "1.1.0").
		// Anything after the numbers in a part ("31-ue-r39") is ignored.
		static int CompareVersions(const std::string& A, const std::string& B);

		struct Lookup
		{
			bool bFound = false;          // exactly this bundle id was in the answer
			std::string Version;          // the live App Store version
			std::string MinimumOs;        // minimumOsVersion of that version ("" if absent)
		};
		// reads the lookup JSON; a malformed or empty answer gives bFound = false (never a card)
		static Lookup ParseLookup(const std::string& Json);

		static constexpr int SnoozeLaunches = 3;
		// Launch: this launch's number (1 = first). SnoozedAt: the launch "Not now" was picked (-1 = never).
		static bool ShowUpdateCard(const Lookup& L, const std::string& Installed, const std::string& DeviceOs, int Launch, int SnoozedAt);

		static constexpr const char* CardTitle = "Update available";
		static std::string CardBody(const std::string& Version);
		static constexpr const char* UpdateRow = "Update now";
		static constexpr const char* LaterRow = "Not now";
	};
}
