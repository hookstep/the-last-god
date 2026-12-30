// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGCore/LGTalk.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>

namespace LGCore
{
namespace Talk
{
	namespace
	{
		constexpr double Pi = 3.14159265358979323846;
		double Smooth(double X)
		{
			X = std::clamp(X, 0.0, 1.0);
			return X * X * (3.0 - 2.0 * X);
		}
		std::string Lower(const std::string& S)
		{
			std::string O;
			O.reserve(S.size());
			for (const char C : S) O.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(C))));
			return O;
		}
		bool IsWordChar(char C) { return std::isalnum(static_cast<unsigned char>(C)) || C == '\'' || C == '-'; }
		struct Token { size_t At = 0; std::string Word; bool bFirst = false; };
		// the line's sentences (split at. ! ? ;), each a list of its words with the byte each starts at
		std::vector<std::vector<Token>> Sentences(const std::string& Text)
		{
			std::vector<std::vector<Token>> Out(1);
			size_t I = 0;
			while (I < Text.size())
			{
				const char C = Text[I];
				if (C == '.' || C == '!' || C == '?' || C == ';')
				{
					if (!Out.back().empty()) Out.emplace_back();
					++I;
					continue;
				}
				if (!IsWordChar(C)) { ++I; continue; }
				const size_t B = I;
				while (I < Text.size() && IsWordChar(Text[I])) ++I;
				std::string W = Text.substr(B, I - B);
				while (!W.empty() && (W.back() == '\'' || W.back() == '-')) W.pop_back();
				if (W.empty()) continue;
				Token T;
				T.At = B;
				T.Word = W;
				T.bFirst = Out.back().empty();
				Out.back().push_back(T);
			}
			if (Out.back().empty()) Out.pop_back();
			return Out;
		}
		bool In(const std::string& W, std::initializer_list<const char*> Set)
		{
			for (const char* S : Set) if (W == S) return true;
			return false;
		}
		bool Small(const std::string& Lw)
		{
			return Lw.size() < 3 || In(Lw, { "the", "and", "but", "for", "nor", "you", "your", "you're", "you've", "you'll", "yours", "his", "her", "hers",
				"him", "she", "they", "them", "their", "they're", "they've", "its", "it's", "that", "that's", "this", "these", "those", "there", "there's",
				"here", "what", "what's", "who", "whom", "when", "where", "why", "how", "was", "were", "are", "is", "be", "been", "being", "have", "has",
				"had", "having", "does", "did", "doing", "done", "can", "can't", "could", "couldn't", "will", "won't", "would", "wouldn't", "shall",
				"should", "shouldn't", "may", "might", "must", "not", "don't", "doesn't", "didn't", "isn't", "aren't", "wasn't", "weren't", "with",
				"from", "into", "onto", "upon", "over", "under", "about", "than", "then", "too", "very", "just", "only", "also", "all", "any", "some",
				"one", "own", "our", "ours", "we're", "we've", "i'm", "i've", "i'll", "i'd", "mine", "myself", "yourself", "itself", "let", "let's",
				"got", "get", "say", "said", "ever", "never", "still", "now", "out", "off", "yes", "yet", "so", "or", "if", "of", "to", "in", "on",
				"at", "by", "up", "an", "as", "no", "it", "me", "my", "we", "us", "he" });
		}
		const std::vector<Token>* StressSentence(const std::vector<std::vector<Token>>& S)
		{
			for (const std::vector<Token>& One : S)
				if (One.size() >= 3) return &One;
			return S.empty() ? nullptr : &S.front();
		}
		uint32_t Hash(const std::string& S)
		{
			uint32_t H = 2166136261u;
			for (const char C : S) { H ^= static_cast<unsigned char>(C); H *= 16777619u; }
			return H;
		}
		double ClipAt(const Phase& P, double U)
		{
			const double F = P.Seconds > 0.0 ? std::clamp(U / P.Seconds, 0.0, 1.0) : 1.0;
			return P.From + (P.To - P.From) * F;
		}
	}

	const char* ClipOf(Kind K)
	{
		switch (K)
		{
		case Kind::Offer: return "UAL1_Standard_Anim_Armature_Interact";
		case Kind::Point: return "UAL1_Standard_Anim_Armature_Interact";
		case Kind::Chest: return "UAL2_Standard_Armature_Consume";
		default: return "";
		}
	}

	const char* ClipOf(Rest) { return HangClip; }

	const Shape& ShapeOf(Kind K)
	{
		// (times in each clip from its own bone track, dumped from the editor: Interact's left hand leaves the side at
		// 0.15 s, is out 52 cm in front at chest height by 0.62 s and holds to 1.07 s, back at the side by 1.95 s;
		// Consume's left hand rises from 0.05 s, at the face 0.45-0.93 s, down by 1.3 s. The peaks keep each smaller than
		// its clip: the open hand short of chest height, the hand at the chest and not at the mouth. Round 1 on the Mac
		//: Spell_Simple_Enter as the point swung the whole arm out to the side and at the lens, a reach and not a
		// point; the point is now Interact's reach, smaller and quicker, toward what the line is about)
		static const Shape None{};
		static const Shape Offer{ { 0.15, 0.62, 0.50 }, { 0.62, 1.07, 0.50 }, { 1.07, 1.95, 0.85 }, 0.75 };
		static const Shape Point{ { 0.15, 0.55, 0.40 }, { 0.55, 0.85, 0.35 }, { 0.85, 1.95, 0.80 }, 0.60 };
		static const Shape Chest{ { 0.05, 0.45, 0.45 }, { 0.45, 0.93, 0.60 }, { 0.93, 1.30, 0.55 }, 0.55 };
		switch (K)
		{
		case Kind::Offer: return Offer;
		case Kind::Point: return Point;
		case Kind::Chest: return Chest;
		default: return None;
		}
	}

	const Cast* Plan::Find(const std::string& Name) const
	{
		for (const Cast& C : People) if (C.Name == Name) return &C;
		return nullptr;
	}

	Rest RestFor(const std::string& Name)
	{
		// the elder stands still (the father, Edrun, in every part he speaks in); and the old woman of the pen, who keeps her
		// hands under her shawl in the snow (the lifted arm came through the wool)
		return Name == "Edrun" || Name == "Old woman" ? Rest::Still : Rest::Hang;
	}

	int Words(const std::string& Text)
	{
		int N = 0;
		for (const std::vector<Token>& S : Sentences(Text)) N += static_cast<int>(S.size());
		return N;
	}

	size_t Stress(const std::string& Text)
	{
		const std::vector<std::vector<Token>> S = Sentences(Text);
		const std::vector<Token>* One = StressSentence(S);
		if (!One) return std::string::npos;
		size_t Best = std::string::npos;
		for (const Token& T : *One)
		{
			const std::string Lw = Lower(T.Word);
			if (Small(Lw)) continue;
			// (a capital inside the sentence is a name: "Arin", "Pass", "Thornhand" are said to someone, not stressed)
			if (!T.bFirst && std::isupper(static_cast<unsigned char>(T.Word[0]))) continue;
			Best = T.At;
		}
		return Best;
	}

	double SaidAt(const Line& L, double End, size_t Byte)
	{
		const double Len = static_cast<double>(std::max<size_t>(1, L.Text.size()));
		const double F = std::clamp(static_cast<double>(Byte) / Len, 0.0, 1.0);
		return L.At + (End - L.At) * F;
	}

	Kind KindFor(const std::string& Text, Rest R, Kind Last)
	{
		const std::vector<std::vector<Token>> S = Sentences(Text);
		const std::vector<Token>* One = StressSentence(S);
		if (!One) return Kind::None;
		bool bSelf = false, bThere = false;
		for (const Token& T : *One)
		{
			const std::string Lw = Lower(T.Word);
			if (In(Lw, { "i", "i'm", "i've", "i'll", "i'd", "my", "me", "mine", "myself" })) bSelf = true;
			if (In(Lw, { "that", "that's", "those", "there", "there's", "this", "these", "look", "yonder" })) bThere = true;
		}
		// (the elder's head speaks for him. Round 1 on the Mac: his arm swung out wide to point, a clawed hand at arm's length)
		if (R == Rest::Still) return Kind::None;
		Kind K = bSelf ? Kind::Chest : bThere ? Kind::Point : Kind::Offer;
		// (two points close together read as a scolding: the second is an open hand)
		if (K == Kind::Point && Last == Kind::Point && R == Rest::Hang) K = Kind::Offer;
		return K;
	}

	std::string Addressee(const Plan& P, int I)
	{
		if (I < 0 || I >= static_cast<int>(P.Lines.size())) return std::string();
		const Line& L = P.Lines[static_cast<size_t>(I)];
		// a name said in the line ("(line)", "(line)"): the one it is said to
		std::vector<std::string> Names;
		for (const Line& O : P.Lines) if (!O.Speaker.empty()) Names.push_back(O.Speaker);
		for (const Cast& C : P.People) Names.push_back(C.Name);
		Names.push_back("Arin");
		for (const std::vector<Token>& S : Sentences(L.Text))
			for (const Token& T : S)
				for (const std::string& N : Names)
					if (N != L.Speaker && T.Word == N) return N;
		// else the scene is played to Arin (the lens rides with him): the people speak to him, and he answers the last
		// one who spoke to him
		if (L.Speaker != "Arin") return "Arin";
		for (int J = I - 1; J >= 0; --J)
			if (!P.Lines[static_cast<size_t>(J)].Speaker.empty() && P.Lines[static_cast<size_t>(J)].Speaker != L.Speaker) return P.Lines[static_cast<size_t>(J)].Speaker;
		for (int J = I + 1; J < static_cast<int>(P.Lines.size()); ++J)
			if (!P.Lines[static_cast<size_t>(J)].Speaker.empty() && P.Lines[static_cast<size_t>(J)].Speaker != L.Speaker) return P.Lines[static_cast<size_t>(J)].Speaker;
		return std::string();
	}

	Plan Make(const std::vector<Line>& InLines, const std::vector<std::string>& People)
	{
		Plan P;
		P.Lines = InLines;
		std::stable_sort(P.Lines.begin(), P.Lines.end(), [](const Line& A, const Line& B) { return A.At < B.At; });
		for (size_t I = 0; I < P.Lines.size(); ++I)
		{
			double E = P.Lines[I].At + std::max(0.0, P.Lines[I].Seconds);
			if (I + 1 < P.Lines.size() && P.Lines[I + 1].At > P.Lines[I].At) E = std::min(E, P.Lines[I + 1].At);
			P.Ends.push_back(E);
		}
		for (const std::string& N : People)
		{
			if (N.empty() || P.Find(N)) continue;
			Cast C;
			C.Name = N;
			C.R = RestFor(N);
			C.RestPhase = static_cast<double>(Hash(N) % 1000u) / 1000.0;
			P.People.push_back(C);
		}
		struct Track { bool bLastOwnHad = false; Kind Last = Kind::None; };
		std::vector<Track> Tracks(P.People.size());
		const auto Index = [&P](const std::string& N) -> int
		{
			for (size_t I = 0; I < P.People.size(); ++I) if (P.People[I].Name == N) return static_cast<int>(I);
			return -1;
		};
		const auto AddNod = [](Cast& C, const Nod& N)
		{
			// (one head move at a time: a nod that would start inside the last one is left out)
			if (!C.Nods.empty() && N.Start < C.Nods.back().Start + C.Nods.back().Seconds) return;
			C.Nods.push_back(N);
		};
		for (size_t I = 0; I < P.Lines.size(); ++I)
		{
			const Line& L = P.Lines[I];
			const double E = P.Ends[I];
			const double Dur = E - L.At;
			if (L.Speaker.empty() || Dur <= 0.0) continue;
			const size_t S = Stress(L.Text);
			const double Said = S != std::string::npos ? SaidAt(L, E, S) : L.At + 0.4 * Dur;
			const int Who = Index(L.Speaker);
			if (Who >= 0)
			{
				Cast& C = P.People[static_cast<size_t>(Who)];
				Track& Tr = Tracks[static_cast<size_t>(Who)];
				const Kind Recent = !C.Gestures.empty() && Said - C.Gestures.back().Apex < 2.0 * MinGap ? Tr.Last : Kind::None;
				const Kind K = KindFor(L.Text, C.R, Recent);
				const Shape& Sh = ShapeOf(K);
				bool bMade = false;
				if (K != Kind::None && Words(L.Text) >= MinWords && Dur >= MinLineSeconds && !Tr.bLastOwnHad)
				{
					const double Lo = L.At + Sh.Rise.Seconds + 0.05, Hi = E - 0.25;
					const double Apex = std::min(std::max(Said - ApexLead, Lo), Hi);
					const bool bGap = C.Gestures.empty() || Apex - C.Gestures.back().Apex >= MinGap;
					if (Hi >= Lo && bGap)
					{
						Gesture G;
						G.Line = static_cast<int>(I);
						G.K = K;
						G.Apex = Apex;
						G.Start = Apex - Sh.Rise.Seconds;
						G.End = Apex + Sh.Hold.Seconds + Sh.Fall.Seconds;
						C.Gestures.push_back(G);
						Tr.Last = K;
						bMade = true;
					}
				}
				Tr.bLastOwnHad = bMade;
				// (a line said without a gesture: the head marks its stress, a little)
				if (!bMade && S != std::string::npos && Dur >= 1.2)
				{
					Nod B;
					B.Line = static_cast<int>(I);
					B.Seconds = BeatSeconds;
					B.Start = std::clamp(Said - BeatSeconds * 0.4, L.At, std::max(L.At, E - BeatSeconds));
					B.Deg = BeatDeg;
					AddNod(C, B);
				}
			}
			// the one it is said to nods once near its end (a longer line only; one listener, never the whole group)
			const int To = Index(Addressee(P, static_cast<int>(I)));
			if (To >= 0 && To != Who && Dur >= MinLineSeconds)
			{
				Nod N;
				N.Line = static_cast<int>(I);
				N.Seconds = NodSeconds;
				N.Start = std::max(L.At + 1.0, E - NodSeconds - 0.15);
				N.Deg = NodDeg;
				AddNod(P.People[static_cast<size_t>(To)], N);
			}
		}
		return P;
	}

	Pose At(const Cast& C, double T)
	{
		Pose O;
		for (const Gesture& G : C.Gestures)
		{
			if (T < G.Start || T > G.End) continue;
			const Shape& Sh = ShapeOf(G.K);
			const double U = T - G.Start;
			O.K = G.K;
			if (U <= Sh.Rise.Seconds) O.ClipTime = ClipAt(Sh.Rise, U);
			else if (U <= Sh.Rise.Seconds + Sh.Hold.Seconds) O.ClipTime = ClipAt(Sh.Hold, U - Sh.Rise.Seconds);
			else O.ClipTime = ClipAt(Sh.Fall, U - Sh.Rise.Seconds - Sh.Hold.Seconds);
			O.Weight = Sh.Peak * Smooth(U / EdgeRamp) * Smooth((G.End - T) / EdgeRamp);
			break;
		}
		for (const Nod& N : C.Nods)
			if (T >= N.Start && T <= N.Start + N.Seconds && N.Seconds > 0.0) O.NodDeg = std::max(O.NodDeg, N.Deg * std::sin(Pi * (T - N.Start) / N.Seconds));
		return O;
	}

	std::string LookAt(const Plan& P, const std::string& Who, double T)
	{
		int Now = -1, Before = -1;
		for (size_t I = 0; I < P.Lines.size(); ++I)
		{
			if (P.Lines[I].Speaker.empty() || P.Lines[I].At > T) continue;
			if (T <= P.Ends[I] + 0.3) Now = static_cast<int>(I);
			Before = static_cast<int>(I);
		}
		int Ref = Now >= 0 ? Now : Before;
		if (Ref < 0)
			for (size_t I = 0; I < P.Lines.size(); ++I)
				if (!P.Lines[I].Speaker.empty()) { Ref = static_cast<int>(I); break; }
		if (Ref < 0) return std::string();
		const std::string& S = P.Lines[static_cast<size_t>(Ref)].Speaker;
		if (S != Who) return S;
		const std::string To = Addressee(P, Ref);
		return To == Who ? std::string() : To;
	}


	bool Speaking(const Plan& P, const std::string& Who, double T)
	{
		for (size_t I = 0; I < P.Lines.size() && I < P.Ends.size(); ++I)
			if (P.Lines[I].Speaker == Who && P.Lines[I].At <= T && T <= P.Ends[I] + 0.3) return true;
		return false;
	}

	bool ShouldStand(double D) { return D <= ConverseReach && (D > ConverseFar || D < ConverseNear); }

	std::vector<Spot> StandAt(const Spot& A, const Spot& Me, const std::vector<Spot>& Others, const std::vector<bool>& OtherSpeakers)
	{
		std::vector<Spot> Out;
		const double Dx = Me.X - A.X, Dy = Me.Y - A.Y;
		if (!ShouldStand(std::sqrt(Dx * Dx + Dy * Dy))) return Out;
		const double Base = std::atan2(Dy, Dx);
		const auto Bearing = [&A](const Spot& P) { return std::atan2(P.Y - A.Y, P.X - A.X); };
		const auto Off = [](double R1, double R2) { double D = std::fabs(R1 - R2); while (D > 2.0 * Pi) D -= 2.0 * Pi; return std::min(D, 2.0 * Pi - D) * 180.0 / Pi; };
		for (double Step = 0.0; Step <= ConverseTurnMaxDeg + 1e-9; Step += ConverseTurnStepDeg)
			for (const double Sign : { 1.0, -1.0 })
			{
				if (Step == 0.0 && Sign < 0.0) continue;
				const double B = Base + Sign * Step * Pi / 180.0;
				const Spot P{ A.X + ConverseAt * std::cos(B), A.Y + ConverseAt * std::sin(B) };
				bool bOk = true;
				for (size_t I = 0; I < Others.size() && bOk; ++I)
				{
					const double Ox = Others[I].X - P.X, Oy = Others[I].Y - P.Y;
					if (std::sqrt(Ox * Ox + Oy * Oy) < ConverseClear) bOk = false;
					const double Ax = Others[I].X - A.X, Ay = Others[I].Y - A.Y;
					if (bOk && I < OtherSpeakers.size() && OtherSpeakers[I] && std::sqrt(Ax * Ax + Ay * Ay) <= ConverseFar + 0.5 && Off(Bearing(Others[I]), B) < ConverseSpreadDeg) bOk = false;
				}
				if (bOk) Out.push_back(P);
			}
		return Out;
	}

	double Ease(double Now, double Want, double Dt)
	{
		if (Dt <= 0.0) return Now;
		return Now + (Want - Now) * (1.0 - std::exp(-3.0 * Dt / LookTau));
	}
}
}
