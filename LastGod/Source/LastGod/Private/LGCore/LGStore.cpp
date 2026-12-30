// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGCore/LGStore.h"

#include <cctype>
#include <cstddef>

namespace LGCore
{
	std::vector<std::string> Store::MainMenuRows(EStore S, bool bNoShop)
	{
		if (bNoShop) return { "Chapter Select", "Book Two", "Settings", QuitRow };
		// a build with a shop: Book Two and the Shop as well
		std::vector<std::string> R = { "Chapter Select", "Book Two", "Shop", "Settings" };
		if (S == EStore::AppStore) R.push_back(RateRowIos);
		else
		{
			R.push_back(RateRow);
			R.push_back(QuitRow);
		}
		return R;
	}

	static std::vector<long> Parts(const std::string& V)
	{
		std::vector<long> Out;
		std::size_t I = 0;
		while (I <= V.size())
		{
			long N = 0;
			bool bDigits = false;
			while (I < V.size() && std::isdigit(static_cast<unsigned char>(V[I]))) { N = N * 10 + (V[I] - '0'); ++I; bDigits = true; if (N > 1000000000L) N = 1000000000L; }
			// a part with no leading number ends the version ("1.0.x" reads as 1.0)
			if (!bDigits) break;
			Out.push_back(N);
			while (I < V.size() && V[I] != '.') ++I;
			if (I >= V.size()) break;
			++I;
		}
		return Out;
	}

	int Store::CompareVersions(const std::string& A, const std::string& B)
	{
		const std::vector<long> X = Parts(A), Y = Parts(B);
		for (std::size_t I = 0; I < X.size() || I < Y.size(); ++I)
		{
			const long P = I < X.size() ? X[I] : 0, Q = I < Y.size() ? Y[I] : 0;
			if (P != Q) return P < Q ? -1 : 1;
		}
		return 0;
	}

	// the string value of "Key": "..." at or after From inside [From, To); "" if absent. Handles \" and \/ escapes.
	static std::string StringField(const std::string& J, const std::string& Key, std::size_t From, std::size_t To)
	{
		const std::string Pat = "\"" + Key + "\"";
		std::size_t K = J.find(Pat, From);
		if (K == std::string::npos || K >= To) return std::string();
		std::size_t I = K + Pat.size();
		while (I < To && std::isspace(static_cast<unsigned char>(J[I]))) ++I;
		if (I >= To || J[I] != ':') return std::string();
		++I;
		while (I < To && std::isspace(static_cast<unsigned char>(J[I]))) ++I;
		if (I >= To || J[I] != '"') return std::string();
		++I;
		std::string Out;
		for (; I < To && J[I] != '"'; ++I)
		{
			if (J[I] == '\\' && I + 1 < To) ++I;
			Out += J[I];
		}
		return I < To ? Out : std::string();
	}

	Store::Lookup Store::ParseLookup(const std::string& Json)
	{
		Lookup L;
		const std::size_t Results = Json.find("\"results\"");
		if (Results == std::string::npos) return L;
		// each result is one object; find the one whose bundleId is ours
		std::size_t At = Results;
		while (true)
		{
			const std::size_t B = Json.find("\"bundleId\"", At);
			if (B == std::string::npos) return L;
			// the object around it: back to its '{' (depth 1 inside the results array), forward to its matching '}'
			std::size_t Open = Json.rfind('{', B);
			int Depth = 0;
			std::size_t Close = std::string::npos;
			bool bInString = false;
			for (std::size_t I = (Open == std::string::npos ? B : Open); I < Json.size(); ++I)
			{
				const char C = Json[I];
				if (bInString) { if (C == '\\') ++I; else if (C == '"') bInString = false; continue; }
				if (C == '"') bInString = true;
				else if (C == '{') ++Depth;
				else if (C == '}' && --Depth == 0) { Close = I; break; }
			}
			if (Open == std::string::npos || Close == std::string::npos) return L;
			if (StringField(Json, "bundleId", Open, Close) == BundleId)
			{
				L.Version = StringField(Json, "version", Open, Close);
				L.MinimumOs = StringField(Json, "minimumOsVersion", Open, Close);
				L.bFound = !L.Version.empty();
				return L;
			}
			At = Close + 1;
		}
	}

	bool Store::ShowUpdateCard(const Lookup& L, const std::string& Installed, const std::string& DeviceOs, int Launch, int SnoozedAt)
	{
		if (!L.bFound || Installed.empty()) return false;
		if (CompareVersions(L.Version, Installed) <= 0) return false;
		// a version this iOS cannot install is not offered
		if (!L.MinimumOs.empty() && !DeviceOs.empty() && CompareVersions(DeviceOs, L.MinimumOs) < 0) return false;
		if (SnoozedAt >= 0 && Launch - SnoozedAt < SnoozeLaunches) return false;
		return true;
	}

	std::string Store::CardBody(const std::string& Version)
	{
		return "Version " + Version + " of THE LAST GOD is on the App Store.\n\nYour progress is kept when you update.";
	}
}
