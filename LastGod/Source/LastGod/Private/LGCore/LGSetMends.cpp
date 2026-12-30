// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGCore/LGSetMends.h"

#include <cctype>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <sstream>

namespace LGCore::SetMends
{
	namespace
	{
		bool Number(const std::string& S, double& Out)
		{
			if (S.empty()) return false;
			char* End = nullptr;
			Out = std::strtod(S.c_str(), &End);
			return End && *End == 0 && std::isfinite(Out);
		}

		std::vector<std::string> Split(const std::string& S, char By)
		{
			std::vector<std::string> Out;
			std::stringstream In(S);
			for (std::string P; std::getline(In, P, By);) Out.push_back(P);
			return Out;
		}

		bool Vector(const std::string& S, FVec& Out)
		{
			const std::vector<std::string> P = Split(S, ',');
			return P.size() == 3 && Number(P[0], Out.X) && Number(P[1], Out.Y) && Number(P[2], Out.Z);
		}

		bool Switch(const std::string& S, int& Out)
		{
			if (S != "0" && S != "1") return false;
			Out = S == "1" ? 1 : 0;
			return true;
		}
	}

	bool Parse(const std::string& Line, FRow& Out, std::string* Error)
	{
		Out = FRow();
		auto No = [&](const std::string& Why) { if (Error) *Error = Why + ": " + Line; return false; };
		std::vector<std::string> W;
		std::stringstream In(Line);
		for (std::string P; In >> P;) W.push_back(P);
		if (W.size() < 4) return No("a row has an item, what to do, a mesh and a place");
		Out.Item = W[0];
		if (W[1] == "set") Out.Do = EDo::Set;
		else if (W[1] == "gone") Out.Do = EDo::Gone;
		else if (W[1] == "add") Out.Do = EDo::Add;
		else return No("not something to do (" + W[1] + ")");
		Out.Mesh = W[2];
		if (!Vector(W[3], Out.Where)) return No("not a place (" + W[3] + ")");
		if (Out.Do == EDo::Gone && W.size() > 4) return No("what is gone needs no more words");
		if (Out.Do == EDo::Set && W.size() < 5) return No("nothing to change");
		for (size_t I = 4; I < W.size(); ++I)
		{
			const size_t Eq = W[I].find('=');
			const std::string Key = W[I].substr(0, Eq), V = Eq == std::string::npos ? std::string() : W[I].substr(Eq + 1);
			bool bGood = !V.empty();
			if (!bGood) return No("a word without its value (" + W[I] + ")");
			if (Key == "rot") bGood = Out.bRot = Vector(V, Out.Rot);
			else if (Key == "scale")
			{
				if (V.find(',') == std::string::npos) { bGood = Number(V, Out.Scale.X); Out.Scale.Y = Out.Scale.Z = Out.Scale.X; }
				else bGood = Vector(V, Out.Scale);
				bGood = bGood && std::fabs(Out.Scale.X * Out.Scale.Y * Out.Scale.Z) > 1e-9;
				Out.bScale = bGood;
			}
			else if (Key == "mat") Out.Mat = V;
			else if (Key == "but") Out.But = V;
			else if (Key == "tint") bGood = Out.bTint = Vector(V, Out.Tint);
			else if (Key == "num")
				for (const std::string& P : Split(V, ','))
				{
					const std::vector<std::string> KV = Split(P, ':');
					double N = 0.0;
					if (KV.size() != 2 || KV[0].empty() || !Number(KV[1], N)) { bGood = false; break; }
					Out.Nums.emplace_back(KV[0], N);
				}
			else if (Key == "solid") bGood = Switch(V, Out.Solid);
			else if (Key == "shadow") bGood = Switch(V, Out.Shadow);
			else if (Key == "draw") bGood = Switch(V, Out.Draw);
			else if (Out.Do == EDo::Set && Key == "at") bGood = Out.bAt = Vector(V, Out.At);
			else if (Out.Do == EDo::Set && Key == "by") bGood = Number(V, Out.By);
			else if (Out.Do == EDo::Set && Key == "mesh") Out.NewMesh = V;
			else return No("not a word of a row (" + Key + ")");
			if (!bGood) return No("not a value (" + W[I] + ")");
		}
		if (!Out.But.empty() && Out.Mat.empty()) return No("but= spares a slot from mat=, and there is none");
		if (Out.bAt && Out.By != 0.0) return No("at= and by= both say where");
		return true;
	}

	bool SameName(const std::string& A, const std::string& B)
	{
		return A.size() == B.size() && std::equal(A.begin(), A.end(), B.begin(), [](unsigned char X, unsigned char Y) { return std::tolower(X) == std::tolower(Y); });
	}

	int Find(const FRow& Row, const std::vector<FThing>& Things, double TolCm)
	{
		int Found = None;
		for (size_t I = 0; I < Things.size(); ++I)
		{
			const FThing& T = Things[I];
			const double Dx = T.At.X - Row.Where.X, Dy = T.At.Y - Row.Where.Y, Dz = T.At.Z - Row.Where.Z;
			if (Dx * Dx + Dy * Dy + Dz * Dz > TolCm * TolCm || !SameName(T.Mesh, Row.Mesh)) continue;
			if (Found != None) return Many;
			Found = static_cast<int>(I);
		}
		return Found;
	}
}
