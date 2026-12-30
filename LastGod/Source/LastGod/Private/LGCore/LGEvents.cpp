// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGCore/LGEvents.h"

#include <algorithm>
#include <cstdlib>
#include <sstream>

namespace LGCore
{
	namespace
	{
		const char* const EventsFileHead = "tlgev1";
		bool EventsAllDigits(const std::string& S) { return !S.empty() && S.size() <= 18 && std::all_of(S.begin(), S.end(), [](char C) { return C >= '0' && C <= '9'; }); }
		void EventsField(std::string& Out, const char* Key, const std::string& Value)
		{
			if (!Value.empty()) Out += std::string(",\"") + Key + "\":\"" + Events::Clean(Value) + "\"";
		}
		// one event as a line of the file: name|time|chapter|sku|store|tier|reason|from|items
		std::string EventsLine(const Events::Event& E)
		{
			return Events::Clean(E.Name) + "|" + std::to_string(E.At) + "|" + std::to_string(E.Chapter) + "|" + Events::Clean(E.Sku) + "|" + Events::Clean(E.Store) + "|"
				+ Events::Clean(E.Tier) + "|" + Events::Clean(E.Reason) + "|" + Events::Clean(E.From) + "|" + std::to_string(E.Items);
		}
		bool EventsFromLine(const std::string& L, Events::Event& E)
		{
			std::vector<std::string> P;
			std::stringstream In(L);
			std::string Part;
			while (std::getline(In, Part, '|')) P.push_back(Part);
			if (L.size() && L.back() == '|') P.push_back("");
			if (P.size() != 9 || !Events::IsName(P[0]) || !EventsAllDigits(P[1]) || !EventsAllDigits(P[2])) return false;
			if (P[8] != "-1" && !EventsAllDigits(P[8])) return false;
			E.Name = P[0];
			E.At = std::atoll(P[1].c_str());
			E.Chapter = std::atoi(P[2].c_str());
			E.Sku = Events::Clean(P[3]);
			E.Store = Events::Clean(P[4]);
			E.Tier = Events::Clean(P[5]);
			E.Reason = Events::Clean(P[6]);
			E.From = Events::Clean(P[7]);
			E.Items = std::atoi(P[8].c_str());
			return E.At > 0;
		}
	}

	const std::vector<std::string>& Events::Names()
	{
		static const std::vector<std::string> N = { SessionStart, ChapterReached, PaidGateSeen, ShopOpened, PurchaseStarted, PurchaseCompleted, PurchaseFailed, PurchaseCancelled, RestoreCompleted, UncleanExit, StageReached, PlayerDied, SessionHeartbeat, SessionEnd };
		return N;
	}

	bool Events::IsName(const std::string& Name) { return std::find(Names().begin(), Names().end(), Name) != Names().end(); }

	std::string Events::Clean(const std::string& S)
	{
		std::string Out;
		for (char C : S)
		{
			if (C >= 'A' && C <= 'Z') C = static_cast<char>(C - 'A' + 'a');
			if ((C >= 'a' && C <= 'z') || (C >= '0' && C <= '9') || C == '_' || C == '.' || C == '-') Out += C;
			if (Out.size() >= 32) break;
		}
		return Out;
	}

	Events::Event Events::SessionEvent(long long Now) { Event E; E.Name = SessionStart; E.At = Now; return E; }
	Events::Event Events::ChapterEvent(int Part, long long Now) { Event E; E.Name = ChapterReached; E.At = Now; E.Chapter = Part; return E; }
	Events::Event Events::PaidGateEvent(const std::string& From, long long Now) { Event E; E.Name = PaidGateSeen; E.At = Now; E.From = From; return E; }
	Events::Event Events::ShopEvent(const std::string& From, long long Now) { Event E; E.Name = ShopOpened; E.At = Now; E.From = From; return E; }
	Events::Event Events::StartedEvent(const std::string& Sku, long long Now) { Event E; E.Name = PurchaseStarted; E.At = Now; E.Sku = Sku; return E; }
	Events::Event Events::CompletedEvent(const std::string& Sku, const std::string& Store, long long Now)
	{
		Event E;
		E.Name = PurchaseCompleted;
		E.At = Now;
		E.Sku = Sku;
		E.Store = Store;
		E.Tier = PriceTier(Sku);
		return E;
	}
	Events::Event Events::FailedEvent(const std::string& Sku, const std::string& Reason, long long Now) { Event E; E.Name = PurchaseFailed; E.At = Now; E.Sku = Sku; E.Reason = Reason; return E; }
	Events::Event Events::CancelledEvent(const std::string& Sku, const std::string& Reason, long long Now) { Event E; E.Name = PurchaseCancelled; E.At = Now; E.Sku = Sku; E.Reason = Reason; return E; }
	Events::Event Events::UncleanExitEvent(int Part, long long Now) { Event E; E.Name = UncleanExit; E.At = Now; E.Chapter = Part < 0 ? 0 : Part; return E; }

	std::string Events::StageKey(const std::string& S)
	{
		std::string Out;
		for (char C : S)
		{
			if (C >= 'A' && C <= 'Z') C = static_cast<char>(C - 'A' + 'a');
			if (C == '-' || C == ' ' || C == '.') C = '_';
			if ((C >= 'a' && C <= 'z') || (C >= '0' && C <= '9') || C == '_') Out += C;
			if (Out.size() >= 24) break;
		}
		return !Out.empty() && Out[0] >= 'a' && Out[0] <= 'z' ? Out : std::string();
	}
	Events::Event Events::StageEvent(int Part, const std::string& Stage, long long Now) { Event E; E.Name = StageReached; E.At = Now; E.Chapter = Part; E.From = StageKey(Stage); return E; }
	Events::Event Events::DiedEvent(int Part, const std::string& Stage, long long Now) { Event E; E.Name = PlayerDied; E.At = Now; E.Chapter = Part; E.From = StageKey(Stage); return E; }

	Events::Event Events::HeartbeatEvent(int Seconds, int Part, const std::string& Stage, long long Now)
	{
		Event E;
		E.Name = SessionHeartbeat;
		E.At = Now;
		E.Chapter = Part >= 1 && Part <= 63 ? Part : 0;
		E.Items = Seconds;
		// (a step belongs to a part: none outside one)
		if (E.Chapter > 0) E.From = StageKey(Stage);
		return E;
	}

	Events::Event Events::SessionEndEvent(int Seconds, int Part, const std::string& Stage, const std::string& How, long long Now)
	{
		Event E;
		E.Name = SessionEnd;
		E.At = Now;
		E.Chapter = Part >= 1 && Part <= 63 ? Part : 0;
		E.Items = Seconds < 0 ? 0 : Seconds > HeartbeatMaxSeconds ? HeartbeatMaxSeconds : Seconds;
		if (E.Chapter > 0) E.From = StageKey(Stage);
		E.Reason = How;
		return E;
	}

	int Events::NextHeartbeatMark(int Seconds)
	{
		if (Seconds < 30) return 30;
		const int Next = (Seconds / HeartbeatEverySeconds + 1) * HeartbeatEverySeconds;
		return Next <= HeartbeatMaxSeconds ? Next : 0;
	}

	int Events::AdvanceClock(PlayClock& C, double DeltaSeconds)
	{
		if (!(DeltaSeconds > 0.0) || DeltaSeconds > MaxTickSeconds) return 0;
		C.Seconds += DeltaSeconds;
		const int Mark = NextHeartbeatMark(C.LastMark);
		if (Mark == 0 || C.Seconds < static_cast<double>(Mark)) return 0;
		C.LastMark = Mark;
		return Mark;
	}

	int Events::UncleanPart(const std::string& Marker)
	{
		if (Marker.rfind("running ", 0) != 0) return -1;
		int P = 0;
		for (size_t I = 8; I < Marker.size() && Marker[I] >= '0' && Marker[I] <= '9' && P < 1000; ++I) P = P * 10 + (Marker[I] - '0');
		return P > 63 ? 0 : P;
	}

	Events::Event Events::RestoredEvent(int Items, long long Now) { Event E; E.Name = RestoreCompleted; E.At = Now; E.Items = std::max(0, Items); return E; }

	std::string Events::PriceTier(const std::string& Sku)
	{
		const Shop::Product* P = Shop::Find(Sku);
		if (!P) return "";
		std::string Digits;
		for (const char* C = P->PriceUsd; C && *C; ++C)
			if (*C >= '0' && *C <= '9') Digits += *C;
		return Digits.empty() ? std::string() : "t" + Digits;
	}

	std::string Events::BillingReason(int Code)
	{
		switch (Code)
		{
		case -3: return "service_timeout";
		case -2: return "feature_not_supported";
		case -1: return "service_disconnected";
		case 1: return ReasonUserCancelled;
		case 2: return "service_unavailable";
		case 3: return "billing_unavailable";
		case 4: return "item_unavailable";
		case 5: return "developer_error";
		case 6: return "error";
		case BillingAlreadyOwned: return ReasonAlreadyOwned;
		case 8: return "item_not_owned";
		case 12: return "network_error";
		case ReasonNotReady: return "store_not_ready";
		case ReasonThrew: return "call_failed";
		// (five digits at most: the form the service accepts)
		default: return Code < 0 ? "code_m" + std::to_string(std::min(-(Code + 1), 99998) + 1) : "code_" + std::to_string(std::min(Code, 99999));
		}
	}

	Events::EOutcome Events::Outcome(Shop::EFlow Flow, int ReasonCode, bool bOwned, std::string& OutReason)
	{
		OutReason.clear();
		if (Flow == Shop::EFlow::Done && ReasonCode == BillingAlreadyOwned)
		{
			OutReason = ReasonAlreadyOwned;
			return EOutcome::Failed;
		}
		if (Flow == Shop::EFlow::Done) return bOwned ? EOutcome::Completed : EOutcome::None;
		if (Flow == Shop::EFlow::Cancelled)
		{
			OutReason = ReasonCode != 0 ? BillingReason(ReasonCode) : std::string(ReasonUserCancelled);
			return EOutcome::Cancelled;
		}
		if (Flow == Shop::EFlow::Failed)
		{
			OutReason = ReasonCode != 0 ? BillingReason(ReasonCode) : std::string(ReasonStoreError);
			return EOutcome::Failed;
		}
		return EOutcome::None;
	}

	std::string Events::Version(const std::string& V)
	{
		// digits.digits.digits, each part short: what the service accepts
		int Parts = 0, Digits = 0;
		for (size_t I = 0; I <= V.size(); ++I)
		{
			const char C = I < V.size() ? V[I] : '.';
			if (C >= '0' && C <= '9') { if (++Digits > 3) return "0.0.0"; }
			else if (C == '.' && Digits > 0) { ++Parts; Digits = 0; }
			else return "0.0.0";
		}
		return Parts == 3 && V.size() <= 10 && V.find('.') <= 2 ? V : std::string("0.0.0");
	}

	std::string Events::InstallIdFrom(const unsigned char Random[16])
	{
		static const char* const Hex = "0123456789abcdef";
		std::string Id;
		for (int I = 0; I < 16; ++I)
		{
			Id += Hex[Random[I] >> 4];
			Id += Hex[Random[I] & 15];
		}
		return Id;
	}

	bool Events::IsInstallId(const std::string& Id)
	{
		if (Id.size() != 32) return false;
		// (all zeros is what a failed random source gives: never an id)
		bool bAnySet = false;
		for (char C : Id)
		{
			if (!((C >= '0' && C <= '9') || (C >= 'a' && C <= 'f'))) return false;
			bAnySet = bAnySet || C != '0';
		}
		return bAnySet;
	}

	bool Events::Add(Queue& Q, const Event& E, long long Now)
	{
		if (!Q.bEnabled || !IsInstallId(Q.InstallId) || !IsName(E.Name) || E.At <= 0) return false;
		if (Q.bNoSessionEvents && IsSessionEvent(E.Name)) return false;
		if (IsStepEvent(E.Name) && (E.Chapter < 1 || E.Chapter > 63 || E.From.empty())) return false;
		if (E.Name == SessionHeartbeat && (E.Items < 1 || E.Items > HeartbeatMaxSeconds || E.Chapter < 0 || E.Chapter > 63)) return false;
		if (E.Name == SessionEnd && (E.Items < 0 || E.Items > HeartbeatMaxSeconds || E.Chapter < 0 || E.Chapter > 63 || !IsEndHow(E.Reason))) return false;
		// (a step key without a part, or one the service would refuse, never goes out: the service refuses the whole batch)
		if ((E.Name == SessionHeartbeat || E.Name == SessionEnd) && !E.From.empty() && (E.Chapter == 0 || StageKey(E.From) != E.From)) return false;
		auto Count = std::find_if(Q.Counts.begin(), Q.Counts.end(), [&E](const std::pair<std::string, size_t>& C) { return C.first == E.Name; });
		if (Count == Q.Counts.end()) { Q.Counts.push_back({ E.Name, 0 }); Count = Q.Counts.end() - 1; }
		if (Count->second >= (E.Name == SessionHeartbeat ? MaxHeartbeatsPerSession : E.Name == StageReached ? MaxStepsPerSession : MaxPerSession)) return false;
		++Count->second;
		// the first one waiting sets the clock; a heartbeat alone waits longer, and anything else brings the send forward
		const long long Delay = E.Name == SessionHeartbeat ? HeartbeatBatchDelaySeconds : BatchDelaySeconds;
		if (Q.Pending.size() == Q.InFlight) Q.ReadyAt = Now + Delay;
		else if (Q.ReadyAt > Now + Delay) Q.ReadyAt = Now + Delay;
		Q.Pending.push_back(E);
		// (too many heartbeats waiting, offline: the oldest heartbeat not out in a request goes, never another event)
		if (E.Name == SessionHeartbeat)
		{
			size_t Beats = 0;
			for (size_t I = Q.InFlight; I < Q.Pending.size(); ++I) Beats += Q.Pending[I].Name == SessionHeartbeat ? 1 : 0;
			if (Beats > MaxQueuedHeartbeats)
				for (size_t I = Q.InFlight; I < Q.Pending.size(); ++I)
					if (Q.Pending[I].Name == SessionHeartbeat) { Q.Pending.erase(Q.Pending.begin() + static_cast<long>(I)); break; }
		}
		// (full: the oldest that is not out in a request goes)
		if (Q.Pending.size() > MaxQueued) Q.Pending.erase(Q.Pending.begin() + static_cast<long>(Q.InFlight));
		return true;
	}

	bool Events::AddChapter(Queue& Q, int Part, long long Now)
	{
		if (Part < 1 || Part > 63) return false;
		const unsigned long long Bit = 1ull << Part;
		if (Q.ChaptersSent & Bit) return false;
		if (!Add(Q, ChapterEvent(Part, Now), Now)) return false;
		Q.ChaptersSent |= Bit;
		return true;
	}

	bool Events::AddSession(Queue& Q, long long Now)
	{
		return Add(Q, SessionEvent(Now), Now);
	}

	void Events::SetEnabled(Queue& Q, bool bOn)
	{
		if (Q.bEnabled == bOn) return;
		Q.bEnabled = bOn;
		if (bOn) return;
		// (a request already out cannot be called back; its answer finds nothing to remove)
		Q.Pending.clear();
		Q.InFlight = 0;
		Q.Failures = 0;
		Q.NextTryAt = Q.ReadyAt = 0;
	}

	bool Events::ShouldSend(const Queue& Q, long long Now, bool bOnline)
	{
		if (!Q.bEnabled || !bOnline || Q.InFlight > 0 || Q.Pending.empty() || !IsInstallId(Q.InstallId)) return false;
		if (Now < Q.NextTryAt && Q.NextTryAt - Now <= BackoffMaxSeconds) return false; // (a clock set far back never wedges it)
		return Q.Pending.size() >= MaxBatch || Now >= Q.ReadyAt || Q.ReadyAt - Now > HeartbeatBatchDelaySeconds;
	}

	std::string Events::EventJson(const Event& E)
	{
		std::string J = "{\"n\":\"" + Clean(E.Name) + "\",\"t\":" + std::to_string(E.At);
		if (E.Name == ChapterReached || ((E.Name == UncleanExit || E.Name == SessionHeartbeat || E.Name == SessionEnd) && E.Chapter > 0) || IsStepEvent(E.Name)) J += ",\"ch\":" + std::to_string(E.Chapter);
		if (E.Name == SessionHeartbeat || E.Name == SessionEnd) J += ",\"s\":" + std::to_string(E.Items);
		EventsField(J, "sku", E.Sku);
		EventsField(J, "store", E.Store);
		EventsField(J, "tier", E.Tier);
		EventsField(J, E.Name == SessionEnd ? "how" : "reason", E.Reason);
		EventsField(J, CarriesStep(E.Name) ? "st" : "from", E.From);
		if (E.Name == RestoreCompleted && E.Items >= 0) J += ",\"items\":" + std::to_string(E.Items);
		return J + "}";
	}

	std::string Events::TakeBatch(Queue& Q, const std::string& Platform, const std::string& AppVersion, bool bTest)
	{
		if (!Q.bEnabled || Q.InFlight > 0 || Q.Pending.empty() || !IsInstallId(Q.InstallId)) return "";
		const size_t N = std::min(Q.Pending.size(), MaxBatch);
		std::string J = "{\"v\":1,\"id\":\"" + Q.InstallId + "\",\"p\":\"" + Clean(Platform) + "\",\"av\":\"" + Version(AppVersion) + "\"";
		if (bTest) J += ",\"test\":true";
		J += ",\"ev\":[";
		for (size_t I = 0; I < N; ++I) J += (I ? "," : "") + EventJson(Q.Pending[I]);
		J += "]}";
		Q.InFlight = N;
		return J;
	}

	long long Events::Backoff(int Failures)
	{
		long long Wait = BackoffSeconds;
		for (int I = 1; I < Failures && Wait < BackoffMaxSeconds; ++I) Wait *= 2;
		return std::min(Wait, BackoffMaxSeconds);
	}

	void Events::OnResult(Queue& Q, int HttpStatus, long long Now)
	{
		const size_t N = std::min(Q.InFlight, Q.Pending.size());
		Q.InFlight = 0;
		const auto Session = [](const Event& E) { return IsSessionEvent(E.Name); };
		if (IsRefused(HttpStatus) && std::any_of(Q.Pending.begin(), Q.Pending.begin() + static_cast<long>(N), Session))
		{
			// (an events service older than the game: the purchase and progress events in the batch are kept and go again)
			Q.Pending.erase(std::remove_if(Q.Pending.begin(), Q.Pending.end(), Session), Q.Pending.end());
			Q.bNoSessionEvents = true;
			Q.Failures = 0;
			Q.NextTryAt = 0;
			Q.ReadyAt = Now;
			return;
		}
		if (IsStored(HttpStatus) || IsRefused(HttpStatus))
		{
			Q.Pending.erase(Q.Pending.begin(), Q.Pending.begin() + static_cast<long>(N));
			Q.Failures = 0;
			Q.NextTryAt = 0;
			Q.ReadyAt = Now; // what is still waiting goes with the next tick
			return;
		}
		++Q.Failures;
		Q.NextTryAt = Now + Backoff(Q.Failures);
	}

	std::string Events::ToFile(const Queue& Q)
	{
		std::string Out = std::string(EventsFileHead) + "\nid=" + Q.InstallId + "\nchapters=" + std::to_string(Q.ChaptersSent) + "\n";
		for (const Event& E : Q.Pending) Out += EventsLine(E) + "\n";
		return Out;
	}

	Events::Queue Events::FromFile(const std::string& Text)
	{
		Queue Q;
		std::stringstream In(Text);
		std::string L;
		if (!std::getline(In, L) || L != EventsFileHead) return Q;
		while (std::getline(In, L))
		{
			if (!L.empty() && L.back() == '\r') L.pop_back();
			if (L.rfind("id=", 0) == 0) { if (IsInstallId(L.substr(3))) Q.InstallId = L.substr(3); continue; }
			if (L.rfind("chapters=", 0) == 0) { if (EventsAllDigits(L.substr(9))) Q.ChaptersSent = std::strtoull(L.substr(9).c_str(), nullptr, 10); continue; }
			Event E;
			if (EventsFromLine(L, E) && Q.Pending.size() < MaxQueued) Q.Pending.push_back(E);
		}
		// (events without an id to send them under are nobody's)
		if (!IsInstallId(Q.InstallId)) { Q.Pending.clear(); Q.ChaptersSent = 0; }
		return Q;
	}
}
