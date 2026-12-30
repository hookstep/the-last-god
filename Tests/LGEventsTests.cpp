// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// the anonymous usage events (LGCore/LGEvents): what is sent and what never is, the queue (batching, offline,
// the Settings switch), the purchase outcomes, and the wiring. Run by Tests/run-tests.sh.
#include "LGCore/LGEvents.h"
#include "LGCore/LGShop.h"

#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

static int GChecks = 0, GFailed = 0;
static void Check(bool bOk, const std::string& What)
{
	++GChecks;
	if (!bOk) { ++GFailed; std::printf("FAIL: %s\n", What.c_str()); }
}
static bool Has(const std::string& Hay, const std::string& Needle) { return Hay.find(Needle) != std::string::npos; }
static std::string ReadFile(const std::string& P) { std::ifstream F(P); std::stringstream S; S << F.rdbuf(); return S.str(); }
static size_t Count(const std::string& Hay, const std::string& Needle)
{
	size_t N = 0;
	for (size_t At = Hay.find(Needle); At != std::string::npos; At = Hay.find(Needle, At + Needle.size())) ++N;
	return N;
}

using LGCore::Events;
static Events::Queue NewQueue()
{
	Events::Queue Q;
	const unsigned char R[16] = { 0x01, 0x23, 0x45, 0x67, 0x89, 0xab, 0xcd, 0xef, 0x10, 0x32, 0x54, 0x76, 0x98, 0xba, 0xdc, 0xfe };
	Q.InstallId = Events::InstallIdFrom(R);
	return Q;
}

int main(int Argc, char** Argv)
{
	const std::string Ue5 = Argc > 1 ? Argv[1] : ".";
	const long long T0 = 1764500000;

	// --- the names: nine, and nothing else is ever queued
	{
		Check(Events::Names().size() == 14, "fourteen events (1.0.41: unclean_exit; 1.0.44: stage_reached, player_died; 1.0.45: session_heartbeat, session_end)");
		// a heartbeat at each mark of a session's time in front, with those seconds and the part it is in
		{
			Check(Events::IsName("session_heartbeat") && Events::IsName("session_end") && !Events::IsName("session_ended"), "session_heartbeat and session_end are the new names");
			int Mark = 0, Count = 0, Last = 0;
			std::string Seen;
			while ((Mark = Events::NextHeartbeatMark(Mark)) != 0 && Count < 1000) { ++Count; Check(Mark > Last, "the marks rise"); Check(Last < 60 || Mark - Last == 60, "every minute after the first minute"); Last = Mark; if (Count <= 9) Seen += std::to_string(Mark) + " "; }
			Check(Seen == "30 60 120 180 240 300 360 420 480 ", "the marks (1.0.45: 30 s, then every minute): " + Seen);
			Check(Last == Events::HeartbeatMaxSeconds && Count == 361 && static_cast<size_t>(Count) < Events::MaxHeartbeatsPerSession, "the last mark is six hours, and a whole session's heartbeats fit under the heartbeat cap of a launch (" + std::to_string(Count) + ")");
			Check(Events::NextHeartbeatMark(Events::HeartbeatMaxSeconds) == 0 && Events::NextHeartbeatMark(0) == 30 && Events::NextHeartbeatMark(29) == 30 && Events::NextHeartbeatMark(30) == 60 && Events::NextHeartbeatMark(59) == 60 && Events::NextHeartbeatMark(60) == 120 && Events::NextHeartbeatMark(1800) == 1860, "the next mark is always past the seconds given; none after the last");
			// the clock: one-second ticks, a mark exactly when its seconds have passed
			Events::PlayClock C;
			std::vector<int> Sent;
			for (int I = 0; I < 700; ++I) if (const int M = Events::AdvanceClock(C, 1.0)) { Sent.push_back(M); Check(I + 1 == M, "the mark comes when its seconds have passed (" + std::to_string(M) + " at " + std::to_string(I + 1) + ")"); }
			Check(Sent == std::vector<int>({ 30, 60, 120, 180, 240, 300, 360, 420, 480, 540, 600, 660 }), "700 s in front: a heartbeat at 30 s and every minute (12)");
			// time in the background (a long step), a clock set back or a stall is not play
			Events::PlayClock B;
			for (int I = 0; I < 20; ++I) Events::AdvanceClock(B, 1.0);
			Check(Events::AdvanceClock(B, 2000.0) == 0 && Events::AdvanceClock(B, -5.0) == 0 && Events::AdvanceClock(B, 0.0) == 0 && Events::AdvanceClock(B, Events::MaxTickSeconds + 0.1) == 0 && B.Seconds == 20.0 && B.LastMark == 0, "a step longer than a few seconds, or backwards, adds nothing");
			int After = 0;
			for (int I = 0; I < 10 && !After; ++I) After = Events::AdvanceClock(B, 1.0);
			Check(After == 30 && B.Seconds == 30.0, "and the session goes on from where it was");
			// a slow ticker never skips a mark or sends two at once
			Events::PlayClock Slow;
			std::vector<int> SlowSent;
			for (int I = 0; I < 40; ++I) if (const int M = Events::AdvanceClock(Slow, 4.9)) SlowSent.push_back(M);
			Check(SlowSent == std::vector<int>({ 30, 60, 120, 180 }), "4.9 s ticks for 196 s: 30, 60, 120 and 180, one a tick");
			// a new session starts from zero
			Check(Events::PlayClock().Seconds == 0.0 && Events::PlayClock().LastMark == 0, "a new clock is empty");
			// queued and sent like the rest; nothing outside its range
			Events::Queue S = NewQueue();
			Check(Events::Add(S, Events::HeartbeatEvent(600, 2, T0), T0) && Events::Add(S, Events::HeartbeatEvent(30, 0, T0 + 1), T0 + 1), "a heartbeat is queued, in a part or not");
			Check(!Events::Add(S, Events::HeartbeatEvent(0, 1, T0), T0) && !Events::Add(S, Events::HeartbeatEvent(-5, 1, T0), T0) && !Events::Add(S, Events::HeartbeatEvent(Events::HeartbeatMaxSeconds + 1, 1, T0), T0), "a heartbeat without seconds, or past six hours, is never queued");
			Check(Events::HeartbeatEvent(60, 99, T0).Chapter == 0 && Events::HeartbeatEvent(60, -3, T0).Chapter == 0, "a part out of range is no part");
			const Events::Queue Back = Events::FromFile(Events::ToFile(S));
			Check(Back.Pending.size() == 2 && Back.Pending[0].Name == "session_heartbeat" && Back.Pending[0].Items == 600 && Back.Pending[0].Chapter == 2 && Back.Pending[1].Items == 30, "a heartbeat waiting survives a restart with its seconds");
			const std::string Hb = Events::TakeBatch(S, "android", "1.0.45", true);
			Check(Has(Hb, "{\"n\":\"session_heartbeat\",\"t\":" + std::to_string(T0) + ",\"ch\":2,\"s\":600}") && Has(Hb, "{\"n\":\"session_heartbeat\",\"t\":" + std::to_string(T0 + 1) + ",\"s\":30}") && !Has(Hb, "items") && Has(Hb, "\"test\":true"), "a heartbeat goes out as s (and ch when in a part), under the batch's test mark: " + Hb);
			Events::Queue Off = NewQueue();
			Events::SetEnabled(Off, false);
			Check(!Events::Add(Off, Events::HeartbeatEvent(30, 1, T0), T0) && Off.Pending.empty(), "sharing off: no heartbeat is queued");
			Check(!Events::Add(Off, Events::SessionEndEvent(30, 1, "father", Events::EndBackground, T0), T0) && Off.Pending.empty(), "sharing off: no session_end is queued");
		}
		// the heartbeat names the step its part is at; a session's end (background or quit) with its seconds, part,
		// step and how; a background end flushes the queue
		{
			Check(Events::HeartbeatEvent(120, 1, "Tut-Dodge", T0).From == "tut_dodge" && Events::HeartbeatEvent(120, 0, "tut_dodge", T0).From.empty(), "a heartbeat's step is the step key, and only inside a part");
			const Events::Event End = Events::SessionEndEvent(131, 1, "tut_dodge", Events::EndBackground, T0 + 1);
			Check(End.Name == "session_end" && End.Items == 131 && End.Chapter == 1 && End.From == "tut_dodge" && End.Reason == "bg", "session_end keeps its seconds, part, step and how");
			Check(Events::SessionEndEvent(-4, 70, "boss", Events::EndQuit, T0).Items == 0 && Events::SessionEndEvent(-4, 70, "boss", Events::EndQuit, T0).Chapter == 0 && Events::SessionEndEvent(-4, 70, "boss", Events::EndQuit, T0).From.empty()
				&& Events::SessionEndEvent(99999, 1, "", Events::EndQuit, T0).Items == Events::HeartbeatMaxSeconds, "out-of-range seconds and parts are clamped (no part, no step)");
			// exactly what the events service's test accepts (the service's own tests)
			Events::Queue S = NewQueue();
			Check(Events::Add(S, Events::HeartbeatEvent(120, 1, "tut_dodge", T0), T0) && Events::Add(S, End, T0 + 1) && Events::Add(S, Events::SessionEndEvent(0, 0, "", Events::EndQuit, T0 + 2), T0 + 2), "a heartbeat with its step and two session ends are queued (0 s allowed for an end)");
			const std::string B = Events::TakeBatch(S, "android", "1.0.45", true);
			Check(B == "{\"v\":1,\"id\":\"0123456789abcdef1032547698badcfe\",\"p\":\"android\",\"av\":\"1.0.45\",\"test\":true,\"ev\":[{\"n\":\"session_heartbeat\",\"t\":1764500000,\"ch\":1,\"s\":120,\"st\":\"tut_dodge\"},{\"n\":\"session_end\",\"t\":1764500001,\"ch\":1,\"s\":131,\"how\":\"bg\",\"st\":\"tut_dodge\"},{\"n\":\"session_end\",\"t\":1764500002,\"s\":0,\"how\":\"quit\"}]}", "the body: " + B);
			Check(!Has(B, "reason") && !Has(B, "from") && !Has(B, "items"), "an end's how goes out as how, its step as st");
			// what the service would refuse is never queued (it refuses the whole batch)
			Events::Queue R = NewQueue();
			Events::Event Bad = End; Bad.Reason = "crash";
			Events::Event NoPart = End; NoPart.Chapter = 0;
			Events::Event BadStep = Events::HeartbeatEvent(60, 1, "", T0); BadStep.From = "Boss Fight";
			Events::Event Long = End; Long.Items = Events::HeartbeatMaxSeconds + 1;
			Check(!Events::Add(R, Bad, T0) && !Events::Add(R, NoPart, T0) && !Events::Add(R, BadStep, T0) && !Events::Add(R, Long, T0) && R.Pending.empty(), "an end without bg / quit, a step without its part, a step key the service refuses, past six hours: never queued");
			// a restart keeps an end waiting with everything it carries
			const Events::Queue Back = Events::FromFile(Events::ToFile(S));
			Check(Back.Pending.size() == 3 && Back.Pending[1].Name == "session_end" && Back.Pending[1].Items == 131 && Back.Pending[1].Reason == "bg" && Back.Pending[1].From == "tut_dodge" && Back.Pending[2].Items == 0, "a session_end waiting survives a restart");
			// a heartbeat alone waits for company; anything else (or a flush) brings the send forward
			Events::Queue L = NewQueue();
			Events::Add(L, Events::HeartbeatEvent(60, 1, "", T0), T0);
			Check(L.ReadyAt == T0 + Events::HeartbeatBatchDelaySeconds && !Events::ShouldSend(L, T0 + Events::BatchDelaySeconds, true) && Events::ShouldSend(L, T0 + Events::HeartbeatBatchDelaySeconds, true), "a heartbeat alone waits a minute");
			Events::Add(L, Events::StageEvent(1, "father", T0 + 5), T0 + 5);
			Check(L.ReadyAt == T0 + 5 + Events::BatchDelaySeconds, "a step queued behind it sends both after the usual 10 s");
			Events::Queue F = NewQueue();
			Events::Add(F, Events::HeartbeatEvent(60, 1, "", T0), T0);
			Events::Add(F, Events::SessionEndEvent(61, 1, "", Events::EndBackground, T0 + 1), T0 + 1);
			Check(!Events::ShouldSend(F, T0 + 1, true), "without a flush the end would wait");
			Events::Flush(F, T0 + 1);
			Check(Events::ShouldSend(F, T0 + 1, true) && Events::TakeBatch(F, "ios", "1.0.45", false).find("session_end") != std::string::npos, "a flush sends what is waiting at once");
			Events::Queue Fb = NewQueue();
			Events::Add(Fb, Events::SessionEndEvent(61, 1, "", Events::EndBackground, T0), T0);
			Events::TakeBatch(Fb, "ios", "1.0.45", false);
			Events::OnResult(Fb, 0, T0);
			Events::Add(Fb, Events::SessionEndEvent(70, 1, "", Events::EndBackground, T0 + 2), T0 + 2);
			Events::Flush(Fb, T0 + 2);
			Check(!Events::ShouldSend(Fb, T0 + 2, true) && Events::ShouldSend(Fb, T0 + Events::Backoff(1), true), "a flush never cuts a failed send's back-off short");
			Events::Queue E0 = NewQueue();
			Events::Flush(E0, T0);
			Check(E0.ReadyAt == 0 && !Events::ShouldSend(E0, T0, true), "a flush of an empty queue sends nothing");
			// offline for hours: heartbeats never push out the other events, and only the newest heartbeats wait
			Events::Queue O = NewQueue();
			Events::Add(O, Events::ChapterEvent(1, T0), T0);
			Events::Add(O, Events::StartedEvent("full_game", T0), T0);
			for (int I = 1; I <= 300; ++I) Events::Add(O, Events::HeartbeatEvent(30 + 60 * I, 1, "", T0 + 60 * I), T0 + 60 * I);
			size_t Beats = 0;
			for (const Events::Event& Ev : O.Pending) Beats += Ev.Name == "session_heartbeat" ? 1 : 0;
			Check(Beats == Events::MaxQueuedHeartbeats && O.Pending.size() == Events::MaxQueuedHeartbeats + 2 && O.Pending[0].Name == "chapter_reached" && O.Pending[1].Name == "purchase_started" && O.Pending.back().Items == 30 + 60 * 300, "300 heartbeats offline: the newest 30 wait, the chapter and the purchase are kept");
			// a launch may send a whole six-hour session of heartbeats, but no more than its own cap
			Events::Queue Cap = NewQueue();
			size_t Taken = 0;
			for (int I = 0; I < 500; ++I) { Taken += Events::Add(Cap, Events::HeartbeatEvent(30, 0, "", T0 + I), T0 + I) ? 1 : 0; if (Cap.Pending.size() > 20) Cap.Pending.clear(); }
			Check(Taken == Events::MaxHeartbeatsPerSession, "the heartbeat cap of a launch (" + std::to_string(Taken) + ")");
			Events::Queue Ends = NewQueue();
			size_t EndsTaken = 0;
			for (int I = 0; I < 100; ++I) EndsTaken += Events::Add(Ends, Events::SessionEndEvent(I, 0, "", Events::EndBackground, T0 + I), T0 + I) ? 1 : 0;
			Check(EndsTaken == Events::MaxPerSession, "a launch sent to the background in a loop sends 40 session ends at most");
		}
		// a step inside a part and a death, each with its part and a short key, nothing else
		{
			Events::Queue S = NewQueue();
			Check(Events::Add(S, Events::StageEvent(1, "Awakening", T0), T0) && Events::Add(S, Events::DiedEvent(1, "boss", T0 + 1), T0 + 1), "stage_reached and player_died are queued");
			Check(!Events::Add(S, Events::StageEvent(0, "boss", T0), T0) && !Events::Add(S, Events::StageEvent(1, "", T0), T0) && !Events::Add(S, Events::DiedEvent(64, "boss", T0), T0) && !Events::Add(S, Events::StageEvent(1, "9lives", T0), T0), "a step without a part or a key is never queued");
			Check(Events::StageKey("Tut-Pull 2") == "tut_pull_2" && Events::StageKey("a{\"x\":1}") == "ax1" && Events::StageKey(std::string(40, 'q')).size() == 24, "the key is short and plain");
			const std::string B = Events::TakeBatch(S, "android", "1.0.44", false);
			Check(Has(B, "{\"n\":\"stage_reached\",\"t\":" + std::to_string(T0) + ",\"ch\":1,\"st\":\"awakening\"}") && Has(B, "{\"n\":\"player_died\",\"t\":" + std::to_string(T0 + 1) + ",\"ch\":1,\"st\":\"boss\"}") && !Has(B, "from"), "a step goes out as ch and st: " + B);
		}
		// the running-session marker
		Check(Events::UncleanPart(Events::MarkerText(true, 4)) == 4 && Events::UncleanPart(Events::MarkerText(true, 0)) == 0, "a session left in front is an unclean exit, with its part");
		Check(Events::UncleanPart(Events::MarkerText(false, 4)) == -1 && Events::UncleanPart("") == -1 && Events::UncleanPart("garbage") == -1, "a session sent to the background, no file or a damaged one is not");
		Check(Events::UncleanPart("running 999") == 0, "a part out of range reports none");
		Check(!Events::CrashReports && std::string(Events::RowHint).find("crash") == std::string::npos, "crash reports are off, and the Settings line does not name them");
		Check(Events::EventJson(Events::UncleanExitEvent(4, T0)) == "{\"n\":\"unclean_exit\",\"t\":" + std::to_string(T0) + ",\"ch\":4}" && Events::EventJson(Events::UncleanExitEvent(0, T0)).find("ch") == std::string::npos, "unclean_exit carries its chapter only when in one");
		for (const char* N : { "session_start", "chapter_reached", "paid_gate_seen", "shop_opened", "purchase_started", "purchase_completed", "purchase_failed", "purchase_cancelled", "restore_completed" })
			Check(Events::IsName(N), std::string("event: ") + N);
		Check(!Events::IsName("") && !Events::IsName("level_up") && !Events::IsName("Session_Start"), "any other name is refused");
		Events::Queue Q = NewQueue();
		Events::Event Bad;
		Bad.Name = "level_up";
		Bad.At = T0;
		Check(!Events::Add(Q, Bad, T0) && Q.Pending.empty(), "an unknown event is never queued");
		Events::Event NoTime = Events::SessionEvent(0);
		Check(!Events::Add(Q, NoTime, T0), "an event without a time is not queued");
	}

	// --- the install id: random bytes as 32 hex characters, nothing else
	{
		const unsigned char Zero[16] = {};
		Check(!Events::IsInstallId(Events::InstallIdFrom(Zero)), "all zeros (a failed random source) is no id");
		const Events::Queue Q = NewQueue();
		Check(Q.InstallId == "0123456789abcdef1032547698badcfe" && Events::IsInstallId(Q.InstallId), "install id: 16 random bytes in hex: " + Q.InstallId);
		Check(!Events::IsInstallId("") && !Events::IsInstallId("0123456789ABCDEF1032547698BADCFE") && !Events::IsInstallId("g123456789abcdef1032547698badcfe") && !Events::IsInstallId("0123"), "anything else is no id");
		Events::Queue NoId;
		Check(!Events::Add(NoId, Events::SessionEvent(T0), T0), "nothing is queued without an install id");
	}

	// --- the batch: exactly the listed fields
	{
		Events::Queue Q = NewQueue();
		Check(Events::AddSession(Q, T0), "session_start at launch");
		Check(Events::AddChapter(Q, 3, T0 + 1), "chapter_reached");
		Check(Events::Add(Q, Events::PaidGateEvent("continue", T0 + 2), T0 + 2), "paid_gate_seen");
		Check(Events::Add(Q, Events::ShopEvent("main_menu", T0 + 3), T0 + 3), "shop_opened");
		Check(Events::Add(Q, Events::StartedEvent("full_game", T0 + 4), T0 + 4), "purchase_started");
		Check(Events::Add(Q, Events::CompletedEvent("full_game", "play", T0 + 5), T0 + 5), "purchase_completed");
		Check(Events::Add(Q, Events::FailedEvent("bld_ashbound", "network_error", T0 + 6), T0 + 6), "purchase_failed");
		Check(Events::Add(Q, Events::CancelledEvent("bld_stormglass", Events::ReasonUserCancelled, T0 + 7), T0 + 7), "purchase_cancelled");
		Check(Events::Add(Q, Events::RestoredEvent(2, T0 + 8), T0 + 8), "restore_completed");
		const std::string J = Events::TakeBatch(Q, "android", "1.0.39", false);
		const std::string Want = "{\"v\":1,\"id\":\"0123456789abcdef1032547698badcfe\",\"p\":\"android\",\"av\":\"1.0.39\",\"ev\":["
			"{\"n\":\"session_start\",\"t\":1764500000},"
			"{\"n\":\"chapter_reached\",\"t\":1764500001,\"ch\":3},"
			"{\"n\":\"paid_gate_seen\",\"t\":1764500002,\"from\":\"continue\"},"
			"{\"n\":\"shop_opened\",\"t\":1764500003,\"from\":\"main_menu\"},"
			"{\"n\":\"purchase_started\",\"t\":1764500004,\"sku\":\"full_game\"},"
			"{\"n\":\"purchase_completed\",\"t\":1764500005,\"sku\":\"full_game\",\"store\":\"play\"},"
			"{\"n\":\"purchase_failed\",\"t\":1764500006,\"sku\":\"bld_ashbound\",\"reason\":\"network_error\"},"
			"{\"n\":\"purchase_cancelled\",\"t\":1764500007,\"sku\":\"bld_stormglass\",\"reason\":\"user_cancelled\"},"
			"{\"n\":\"restore_completed\",\"t\":1764500008,\"items\":2}]}";
		Check(J == Want, "the batch is exactly: " + J);
		Check(J.size() < 900, "a full batch is a few hundred bytes (" + std::to_string(J.size()) + ")");
		// what never goes: a player id, a device or advertising id, a name, an email, a place, a model, a price
		for (const char* Banned : { "player", "device", "model", "email", "name\"", "advertising", "gaid", "idfa", "android_id", "lat", "lon", "ip\"", "country", "locale", "region", "currency", "price", "amount", "\xE2\x82\xB9", "$" })
			Check(!Has(J, Banned), std::string("the batch never carries ") + Banned);
		Check(!Has(J, "\"test\""), "a player's batch has no test mark");
		Events::Queue T = NewQueue();
		Events::AddSession(T, T0);
		Check(Has(Events::TakeBatch(T, "android", "1.0.39", true), "\"av\":\"1.0.39\",\"test\":true,\"ev\":["), "a QA build's batch is marked as test data");
	}

	// --- values are cleaned, so the JSON is valid by construction
	{
		Check(Events::Clean("Tlg_Full\"Game\\ {}\n") == "tlg_fullgame", "Clean: " + Events::Clean("Tlg_Full\"Game\\ {}\n"));
		Check(Events::Clean(std::string(80, 'a')).size() == 32, "values are at most 32 characters");
		Events::Queue Q = NewQueue();
		Events::Add(Q, Events::FailedEvent("bld\"x", "a\\b\"c\n", T0), T0);
		const std::string J = Events::TakeBatch(Q, "and\"roid", "1.0.39\n", false);
		Check(!Has(J, "\\") && !Has(J, "\n") && Count(J, "\"") % 2 == 0 && Has(J, "\"sku\":\"bldx\",\"reason\":\"abc\"") && Has(J, "\"p\":\"android\""), "nothing unescaped reaches the body: " + J);
	}

	// --- the app version: "1.0.39", or "0.0.0" when the platform gave nothing usable (the service refuses anything else)
	{
		Check(Events::Version("1.0.39") == "1.0.39" && Events::Version("12.345.678") == "12.345.678" && Events::Version("0.0.0") == "0.0.0", "a version passes as it is");
		for (const char* Bad : { "", "1.0", "1.0.39.1", "1.0.39-ue-r54", "1..39", "1.0.39.", ".1.0.39", "123.0.1", "1.0.1234", "v1.0.39", "1.0.39 ", "1,0,39" })
			Check(Events::Version(Bad) == "0.0.0", std::string("not a version: '") + Bad + "'");
		Events::Queue Q = NewQueue();
		Events::AddSession(Q, T0);
		Check(Has(Events::TakeBatch(Q, "android", "", false), "\"av\":\"0.0.0\""), "an empty version never makes a batch the service would refuse");
	}

	// --- reasons and the one outcome of a purchase
	{
		using F = LGCore::Shop::EFlow;
		using O = Events::EOutcome;
		Check(Events::BillingReason(1) == "user_cancelled" && Events::BillingReason(12) == "network_error" && Events::BillingReason(4) == "item_unavailable" && Events::BillingReason(3) == "billing_unavailable"
			&& Events::BillingReason(-1) == "service_disconnected" && Events::BillingReason(7) == "already_owned", "Play Billing's codes as words");
		Check(Events::BillingReason(Events::ReasonNotReady) == "store_not_ready" && Events::BillingReason(Events::ReasonThrew) == "call_failed", "the game's own codes");
		Check(Events::BillingReason(99) == "code_99" && Events::BillingReason(-9) == "code_m9", "an unknown code keeps its number");
		for (int Code : { -3, -2, -1, 1, 2, 3, 4, 5, 6, 7, 8, 12, 99, -9, 1001, 1002 })
			Check(Events::Clean(Events::BillingReason(Code)) == Events::BillingReason(Code) && !Events::BillingReason(Code).empty(), "a reason is a clean word: " + Events::BillingReason(Code));
		std::string Why;
		for (bool bOwned : { false, true })
			Check(Events::Outcome(F::Idle, 0, bOwned, Why) == O::None && Events::Outcome(F::Asking, 0, bOwned, Why) == O::None && Events::Outcome(F::Pending, 0, bOwned, Why) == O::None, "no outcome while the store is asked or the payment is pending");
		Check(Events::Outcome(F::Done, 0, true, Why) == O::Completed && Why.empty(), "the store said yes and holds the product: completed");
		Check(Events::Outcome(F::Done, 0, false, Why) == O::None, "a done flow for a product the store has not confirmed is another product's: no outcome");
		Check(Events::Outcome(F::Done, Events::BillingAlreadyOwned, false, Why) == O::Failed && Why == "already_owned", "already owned is no sale: failed, already_owned");
		Check(Events::Outcome(F::Done, Events::BillingAlreadyOwned, true, Why) == O::Failed && Why == "already_owned", "already owned, the store's list in the same moment: still no sale");
		Check(Events::Outcome(F::Cancelled, 1, false, Why) == O::Cancelled && Why == "user_cancelled", "cancelled with Play's code");
		Check(Events::Outcome(F::Cancelled, 0, false, Why) == O::Cancelled && Why == "user_cancelled", "cancelled by a store that gives no code");
		Check(Events::Outcome(F::Failed, 12, false, Why) == O::Failed && Why == "network_error", "failed with Play's code");
		Check(Events::Outcome(F::Failed, 0, false, Why) == O::Failed && Why == "store_error", "failed by a store that gives no code");
		Check(Events::Outcome(F::Failed, Events::ReasonNotReady, false, Why) == O::Failed && Why == "store_not_ready", "failed before the sheet opened");
		// a second tap on the same row while the sheet is opening is the same purchase
		Check(Events::IsSameAttempt("full_game", F::Asking, "full_game"), "the same product, still asking: the same attempt");
		Check(!Events::IsSameAttempt("full_game", F::Asking, "bld_ashbound") && !Events::IsSameAttempt("", F::Asking, "full_game")
			&& !Events::IsSameAttempt("full_game", F::Cancelled, "full_game") && !Events::IsSameAttempt("full_game", F::Failed, "full_game"), "another product, or a try after the first one ended: a new attempt");
	}

	// --- chapter_reached: once per part per install
	{
		Events::Queue Q = NewQueue();
		Check(Events::AddChapter(Q, 1, T0) && !Events::AddChapter(Q, 1, T0 + 5) && Events::AddChapter(Q, 11, T0 + 9), "a part is reported the first time only");
		Check(Q.Pending.size() == 2 && Q.Pending[1].Chapter == 11, "two parts, two events");
		Check(!Events::AddChapter(Q, 0, T0) && !Events::AddChapter(Q, 64, T0) && !Events::AddChapter(Q, -3, T0), "a part outside 1..63 is not an event");
		const Events::Queue Back = Events::FromFile(Events::ToFile(Q));
		Events::Queue Again = Back;
		Check(!Events::AddChapter(Again, 11, T0 + 99) && Events::AddChapter(Again, 12, T0 + 99), "the parts already reported survive a restart");
		Events::Queue Off = NewQueue();
		Events::SetEnabled(Off, false);
		Check(!Events::AddChapter(Off, 4, T0) && Off.ChaptersSent == 0, "with sharing off a part is not marked as reported");
		Events::SetEnabled(Off, true);
		Check(Events::AddChapter(Off, 4, T0), "so it is reported once sharing is on again");
	}

	// --- batching: events wait a moment for company, 25 a request
	{
		Events::Queue Q = NewQueue();
		Check(!Events::ShouldSend(Q, T0, true), "nothing to send from an empty queue");
		Events::AddSession(Q, T0);
		Check(!Events::ShouldSend(Q, T0, true) && !Events::ShouldSend(Q, T0 + 9, true), "an event waits 10 s for others");
		Events::Add(Q, Events::ShopEvent("main_menu", T0 + 4), T0 + 4);
		Check(!Events::ShouldSend(Q, T0 + 9, true) && Events::ShouldSend(Q, T0 + 10, true), "the first event's clock, not the latest's");
		const std::string J = Events::TakeBatch(Q, "ios", "1.0.39", false);
		Check(Count(J, "\"n\":") == 2 && Q.InFlight == 2, "both go in one request");
		Check(!Events::ShouldSend(Q, T0 + 60, true) && Events::TakeBatch(Q, "ios", "1.0.39", false).empty(), "one request at a time");
		Events::Add(Q, Events::StartedEvent("bld_ashbound", T0 + 11), T0 + 11);
		Check(Q.Pending.empty() == false && Q.InFlight == 2, "a 200 is not the service's answer: nothing is removed yet");
		Events::OnResult(Q, 204, T0 + 12);
		Check(Q.Pending.size() == 1 && Q.Pending[0].Name == "purchase_started" && Q.InFlight == 0, "a 204 removes exactly the batch that went; a newer event stays");
		Check(Events::ShouldSend(Q, T0 + 12, true), "and what is still waiting goes next");

		Events::Queue Big = NewQueue();
		for (int I = 0; I < 30; ++I) Events::Add(Big, Events::PaidGateEvent("continue", T0 + I), T0);
		Check(Events::ShouldSend(Big, T0, true), "a full batch does not wait");
		Check(Count(Events::TakeBatch(Big, "android", "1.0.39", false), "\"n\":") == 25, "25 events a request");
		Events::OnResult(Big, 204, T0 + 1);
		Check(Big.Pending.size() == 5 && Count(Events::TakeBatch(Big, "android", "1.0.39", false), "\"n\":") == 5, "the rest in the next one");
	}

	// --- offline: nothing is sent, nothing is lost, and a restart keeps it
	{
		Events::Queue Q = NewQueue();
		Events::AddSession(Q, T0);
		Events::AddChapter(Q, 1, T0 + 1);
		Events::Add(Q, Events::StartedEvent("full_game", T0 + 2), T0 + 2);
		for (long long T = T0; T < T0 + 7200; T += 600) Check(!Events::ShouldSend(Q, T, false), "offline: no send");
		Check(Q.Pending.size() == 3, "offline keeps the events");
		const std::string File = Events::ToFile(Q);
		Events::Queue Back = Events::FromFile(File);
		Check(Back.InstallId == Q.InstallId && Back.Pending.size() == 3 && Back.ChaptersSent == Q.ChaptersSent, "the queue survives a restart");
		Check(Events::EventJson(Back.Pending[2]) == Events::EventJson(Q.Pending[2]) && Events::EventJson(Back.Pending[1]) == "{\"n\":\"chapter_reached\",\"t\":1764500001,\"ch\":1}", "each event comes back as it was");
		Check(Events::ShouldSend(Back, T0 + 86400, true), "back online at the next launch: sent at once");
		const std::string J = Events::TakeBatch(Back, "android", "1.0.39", false);
		Check(Has(J, "\"t\":1764500002") && Count(J, "\"n\":") == 3, "with the times they happened at");
		// a request that got no answer (the network dropped): kept, tried again later, a little later each time
		Events::OnResult(Back, 0, T0 + 86401);
		Check(Back.Pending.size() == 3 && Back.InFlight == 0 && Back.Failures == 1, "no answer: the batch is kept");
		Check(!Events::ShouldSend(Back, T0 + 86401 + 29, true) && Events::ShouldSend(Back, T0 + 86401 + 30, true), "tried again after 30 s");
		Events::TakeBatch(Back, "android", "1.0.39", false);
		Events::OnResult(Back, 503, T0 + 86440);
		Check(!Events::ShouldSend(Back, T0 + 86440 + 59, true) && Events::ShouldSend(Back, T0 + 86440 + 60, true), "then after 60 s");
		Check(Events::Backoff(1) == 30 && Events::Backoff(2) == 60 && Events::Backoff(3) == 120 && Events::Backoff(8) == 3600 && Events::Backoff(60) == 3600, "the wait doubles, an hour at most");
		Events::TakeBatch(Back, "android", "1.0.39", false);
		Events::OnResult(Back, 429, T0 + 90000);
		Check(Back.Pending.size() == 3 && Back.Failures == 3, "429 (the service's rate limit): kept, waits longer");
		// answers that are not the events service's own (the address answered by something else while the service is
		// away, a firewall page): never taken as "stored" or as "refused"
		for (int Status : { 200, 201, 301, 401, 403, 404, 405, 408, 500, 502 })
		{
			Events::TakeBatch(Back, "android", "1.0.39", false);
			Events::OnResult(Back, Status, T0 + 90000);
			Check(Back.Pending.size() == 3 && Back.InFlight == 0, "http " + std::to_string(Status) + ": the batch is kept");
		}
		Check(Events::IsStored(204) && !Events::IsStored(200) && Events::IsRefused(400) && Events::IsRefused(413) && Events::IsRefused(422) && !Events::IsRefused(404) && !Events::IsRefused(429), "only 204 is stored; only 400, 413 and 422 are refusals");
		Events::TakeBatch(Back, "android", "1.0.39", false);
		Events::OnResult(Back, 400, T0 + 99000);
		Check(Back.Pending.empty() && Back.Failures == 0, "400 (the service refuses the batch for good): dropped, so it never blocks the queue");
		// a game newer than its events service only those two kinds go, the purchase and progress events in the batch
		// are sent again without them, and no more of them are queued this launch
		for (int Status : { 400, 413, 422 })
		{
			Events::Queue Old = NewQueue();
			Events::AddSession(Old, T0);
			Events::Add(Old, Events::StageEvent(1, "raid_fight", T0 + 1), T0 + 1);
			Events::Add(Old, Events::HeartbeatEvent(60, 1, "raid_fight", T0 + 2), T0 + 2);
			Events::Add(Old, Events::CompletedEvent("full_game", "play", T0 + 3), T0 + 3);
			Events::Add(Old, Events::SessionEndEvent(64, 1, "raid_fight", Events::EndBackground, T0 + 4), T0 + 4);
			Events::Add(Old, Events::PaidGateEvent("chapter_end", T0 + 5), T0 + 5);
			const std::string First = Events::TakeBatch(Old, "android", "1.0.45", false);
			Check(Count(First, "\"n\":") == 6 && Has(First, "session_end") && Has(First, "session_heartbeat"), "the batch as it first goes: six events");
			// a heartbeat that came in while the request was out
			Events::Add(Old, Events::HeartbeatEvent(120, 1, "raid_fight", T0 + 6), T0 + 6);
			Events::OnResult(Old, Status, T0 + 7);
			const std::string S = std::to_string(Status);
			Check(Old.Pending.size() == 4 && Old.bNoSessionEvents && Old.InFlight == 0 && Old.Failures == 0, "http " + S + " on a batch with session events: the four others are kept (" + std::to_string(Old.Pending.size()) + ")");
			bool bAnySession = false;
			for (const Events::Event& E : Old.Pending) bAnySession = bAnySession || Events::IsSessionEvent(E.Name);
			Check(!bAnySession && Old.Pending[0].Name == "session_start" && Old.Pending[1].Name == "stage_reached" && Old.Pending[2].Name == "purchase_completed" && Old.Pending[3].Name == "paid_gate_seen", "http " + S + ": in order, no heartbeat or session end left (the one queued during the request too)");
			Check(Events::ShouldSend(Old, T0 + 7, true), "http " + S + ": the rest goes again at once");
			Check(!Events::Add(Old, Events::HeartbeatEvent(180, 1, "", T0 + 8), T0 + 8) && !Events::Add(Old, Events::SessionEndEvent(70, 1, "", Events::EndQuit, T0 + 8), T0 + 8), "http " + S + ": no more heartbeats or session ends this launch");
			Check(Events::Add(Old, Events::StageEvent(1, "father", T0 + 8), T0 + 8), "http " + S + ": every other event is still queued");
			const std::string Again = Events::TakeBatch(Old, "android", "1.0.45", false);
			Check(Count(Again, "\"n\":") == 5 && Has(Again, "purchase_completed") && !Has(Again, "session_end") && !Has(Again, "session_heartbeat"), "the second try: the purchase and progress events only");
			Events::OnResult(Old, 204, T0 + 9);
			Check(Old.Pending.empty(), "stored: done");
			Check(!Events::FromFile(Events::ToFile(Old)).bNoSessionEvents, "the launch's flag is not kept in the file (the next launch tries them again)");
		}
		{
			// refused again without them: dropped as any refused batch (nothing loops)
			Events::Queue Bad = NewQueue();
			Events::Add(Bad, Events::HeartbeatEvent(60, 0, "", T0), T0);
			Events::Add(Bad, Events::ShopEvent("main_menu", T0 + 1), T0 + 1);
			Events::TakeBatch(Bad, "android", "1.0.45", false);
			Events::OnResult(Bad, 400, T0 + 2);
			Check(Bad.Pending.size() == 1, "a heartbeat's batch refused: the shop visit kept");
			Events::TakeBatch(Bad, "android", "1.0.45", false);
			Events::OnResult(Bad, 400, T0 + 3);
			Check(Bad.Pending.empty() && Bad.Failures == 0, "refused again without session events: dropped, never retried for ever");
			// a batch with no session events is dropped whole on a refusal, as before; a stored one with them is done
			Events::Queue Plain = NewQueue();
			Events::AddSession(Plain, T0);
			Events::Add(Plain, Events::ShopEvent("main_menu", T0 + 1), T0 + 1);
			Events::TakeBatch(Plain, "android", "1.0.45", false);
			Events::OnResult(Plain, 400, T0 + 2);
			Check(Plain.Pending.empty() && !Plain.bNoSessionEvents, "a refused batch without session events: dropped, and heartbeats still go");
			Events::Queue Fine = NewQueue();
			Events::Add(Fine, Events::HeartbeatEvent(60, 1, "", T0), T0);
			Events::Add(Fine, Events::SessionEndEvent(61, 1, "", Events::EndBackground, T0 + 1), T0 + 1);
			Events::TakeBatch(Fine, "android", "1.0.45", false);
			Events::OnResult(Fine, 204, T0 + 2);
			Check(Fine.Pending.empty() && !Fine.bNoSessionEvents && Events::Add(Fine, Events::HeartbeatEvent(120, 1, "", T0 + 3), T0 + 3), "a service that takes them (204): heartbeats go on");
			// a failed send (no answer, 5xx, 429) with session events keeps everything and stops nothing
			Events::Queue Net = NewQueue();
			Events::Add(Net, Events::HeartbeatEvent(60, 1, "", T0), T0);
			Events::TakeBatch(Net, "android", "1.0.45", false);
			Events::OnResult(Net, 503, T0 + 1);
			Check(Net.Pending.size() == 1 && !Net.bNoSessionEvents, "a 503 with a heartbeat: kept, and heartbeats still go");
		}
		// a clock set back never wedges the queue
		Events::Queue Clock = NewQueue();
		Events::AddSession(Clock, T0);
		Events::TakeBatch(Clock, "android", "1.0.39", false);
		Events::OnResult(Clock, 0, T0);
		Check(Events::ShouldSend(Clock, T0 - 86400 * 30, true), "a clock set far back still sends");
		// a long offline stretch keeps the newest 200
		Events::Queue Long = NewQueue();
		for (int Launch = 0; Launch < 12; ++Launch)
		{
			Long.Counts.clear(); // a new launch
			for (int I = 0; I < 30; ++I) Events::Add(Long, Events::PaidGateEvent("continue", T0 + Launch * 100 + I), T0);
		}
		Check(Long.Pending.size() == Events::MaxQueued && Long.Pending.back().At == T0 + 1129 && Long.Pending.front().At > T0 + 100, "the queue holds 200: the oldest go");
		Check(Events::ToFile(Long).size() < 16000, "the file stays small (" + std::to_string(Events::ToFile(Long).size()) + " bytes at most)");
	}

	// --- the Settings switch: off queues nothing, sends nothing, and drops what was waiting
	{
		Events::Queue Q = NewQueue();
		Events::AddSession(Q, T0);
		Events::Add(Q, Events::ShopEvent("main_menu", T0 + 1), T0 + 1);
		Events::SetEnabled(Q, false);
		Check(Q.Pending.empty(), "off: what was waiting is dropped");
		Check(!Events::AddSession(Q, T0 + 5000) && !Events::AddChapter(Q, 2, T0 + 2) && !Events::Add(Q, Events::StartedEvent("full_game", T0 + 3), T0 + 3)
			&& !Events::Add(Q, Events::CompletedEvent("full_game", "play", T0 + 4), T0 + 4) && !Events::Add(Q, Events::RestoredEvent(1, T0 + 5), T0 + 5), "off: nothing is queued");
		Check(Q.Pending.empty() && !Events::ShouldSend(Q, T0 + 9999, true) && Events::TakeBatch(Q, "android", "1.0.39", false).empty(), "off: nothing is sent");
		Check(!Has(Events::ToFile(Q), "session_start") && !Has(Events::ToFile(Q), "|"), "off: no event is written to the file either");
		// switched off while a request is out: its answer finds nothing to remove and nothing is sent after it
		Events::Queue Out = NewQueue();
		Events::AddSession(Out, T0);
		Events::TakeBatch(Out, "android", "1.0.39", false);
		Events::SetEnabled(Out, false);
		Events::OnResult(Out, 0, T0 + 20);
		Check(Out.Pending.empty() && !Events::ShouldSend(Out, T0 + 9999, true), "off during a request: still nothing waiting, nothing sent");
		Events::SetEnabled(Out, true);
		Check(Events::Add(Out, Events::ShopEvent("main_menu", T0 + 30), T0 + 30) && Out.Pending.size() == 1, "on again: events from now on, none from the time it was off");
		Check(Events::SettingsRow(true) == "Share anonymous usage   < On >" && Events::SettingsRow(false) == "Share anonymous usage   < Off >", "the Settings row");
		const std::string Hint = Events::RowHint;
		Check(Hint.size() <= 90 && Count(Hint, "\n") == 0 && Has(Hint, "No name") && Has(Hint, "purchase"), "one line of copy: " + Hint);
		// where nothing is sold the line says so: no shop, no purchase, no phone store
		const std::string NoStore = Events::RowHintNoStore;
		Check(NoStore.size() <= 90 && Count(NoStore, "\n") == 0 && Has(NoStore, "No name") && !Has(NoStore, "shop") && !Has(NoStore, "purchase") && Has(NoStore, "play time"), "the line where the game sells nothing: " + NoStore);
		Check(std::string(Events::RowHintFor(true)) == Hint && std::string(Events::RowHintFor(false)) == NoStore, "the line follows whether the game sells");
		Check(Events::Queue().bEnabled, "on by default");
	}

	// --- sessions: the launch, and a return from the background after half an hour
	{
		Events::Queue Q = NewQueue();
		Check(Events::AddSession(Q, T0) && Q.Pending.size() == 1, "session_start at launch");
		Check(!Events::NewSessionAfterBackground(0, T0 + 99999), "never in the background (a purchase sheet, the notification shade): the same session, however long the play");
		Check(!Events::NewSessionAfterBackground(T0 + 7200, T0 + 7260) && !Events::NewSessionAfterBackground(T0 + 7200, T0 + 7200 + 1799), "a short trip to the background is the same session, even after hours of play");
		Check(Events::NewSessionAfterBackground(T0 + 7200, T0 + 7200 + 1800) && Events::NewSessionAfterBackground(T0, T0 - 50), "back after half an hour in the background (or a clock set back): a new session");
		Check(Events::AddSession(Q, T0 + 9000) && Q.Pending.size() == 2, "which is queued as session_start");
		for (int I = 0; I < 100; ++I) Events::Add(Q, Events::ShopEvent("main_menu", T0 + I), T0 + I);
		size_t Shops = 0;
		for (const Events::Event& E : Q.Pending) Shops += E.Name == "shop_opened" ? 1 : 0;
		Check(Shops == Events::MaxPerSession, "a page reopened in a loop is capped at 40 events a launch");
		// a first play in one go has about 70 steps and moments, all of them stage_reached: every one goes out
		Events::Queue Play = NewQueue();
		size_t Steps = 0;
		for (int I = 0; I < 300; ++I)
		{
			Steps += Events::Add(Play, Events::StageEvent(1 + I / 60, "step_" + std::to_string(I), T0 + I), T0 + I) ? 1 : 0;
			if (Play.Pending.size() > 20) Play.Pending.clear();
			if (I == 99) Check(Steps == 100, "a hundred steps of one launch are all taken");
		}
		Check(Steps == Events::MaxStepsPerSession, "and a loop still ends at the steps' own cap (" + std::to_string(Steps) + ")");
	}

	// --- the file: anything malformed is dropped
	{
		Check(Events::FromFile("").InstallId.empty() && Events::FromFile("garbage\nid=0123456789abcdef1032547698badcfe\n").InstallId.empty(), "not the game's file: an empty queue");
		const Events::Queue Q = Events::FromFile("tlgev1\nid=0123456789abcdef1032547698badcfe\nchapters=6\nsession_start|1764500000|0|||||||-1\nevil|1|0||||||-1\nshop_opened|x|0||||||-1\npurchase_started|1764500001|0|full_game|||||-1\n|||\n");
		Check(Q.InstallId == "0123456789abcdef1032547698badcfe" && Q.ChaptersSent == 6 && Q.Pending.size() == 1 && Q.Pending[0].Sku == "full_game", "unknown names, bad numbers and short lines are dropped (" + std::to_string(Q.Pending.size()) + " kept)");
		Check(Events::FromFile("tlgev1\nid=nope\nsession_start|1764500000|0||||||-1\n").Pending.empty(), "events without a valid id are nobody's");
	}

	// --- wiring guards
	{
		const std::string Core = Ue5 + "/LastGod/Source/LastGod";
		const std::string Rt = ReadFile(Core + "/Private/LGEventsRuntime.cpp");
		const std::string Menu = ReadFile(Core + "/Private/LGMenu.cpp");
		const std::string Save = ReadFile(Core + "/Private/LGSave.cpp");
		const std::string SaveH = ReadFile(Core + "/Public/LGSave.h");
		const std::string Upl = ReadFile(Core + "/LastGod_UPL.xml");
		const std::string Head = ReadFile(Core + "/Public/LGCore/LGEvents.h");
		// where each event comes from
		Check(Has(Save, "LGEventsRuntime::Init(") && Has(Save, "bShareUsage"), "session_start: the save subsystem starts the events with the Settings switch");
		Check(Count(Save, "LGEventsRuntime::ChapterReached(Chapter)") == 2, "chapter_reached: at a checkpoint and when a chapter opens");
		Check(Has(Menu, "LGEventsRuntime::PaidGateSeen(") && Has(Menu, "LGEventsRuntime::ShopOpened("), "paid_gate_seen and shop_opened: where the menu opens the paywall and the Shop");
		Check(Has(Rt, "Events::RequestTimeoutSeconds") && Has(Rt, "Events::NewSessionAfterBackground(") && Has(Rt, "ApplicationWillEnterBackgroundDelegate"), "a request that never answers frees the queue; sessions are counted from the time in the background");
		Check(Has(Rt, "bTest = LGApple::IsSandboxReceipt();") && Has(ReadFile(Core + "/Private/IOS/LGApple.mm"), "isEqualToString:@\"sandboxReceipt\""), "iOS: a TestFlight or App Review copy sends as test data");
		// the switch
		Check(Has(SaveH, "bool bShareUsage = true;"), "Settings.sav: sharing on by default (and in every older file)");
		Check(Has(Menu, "LGCore::Events::SettingsRow(") && Has(Menu, "LGEventsRuntime::SetEnabled(Set->bShareUsage)") && Has(Menu, "LGCore::Events::RowHint"), "Settings has the row, the row switches it, and its line is shown");
		// privacy: the install id is the game's own random number; the file stays out of backups; no IP-ish or device calls
		Check(Has(Rt, "FGuid::NewGuid()") && Has(Rt, "Events::InstallIdFrom("), "the install id is random, made on the device");
		for (const char* Banned : { "GetDeviceId", "GetLoginId", "GetUniqueAdvertisingId", "GetDeviceMakeAndModel", "DeviceModel", "GetPlayerId", "GPlayerId", "LGAccountRuntime::State", "AdvertisingId", "ANDROID_ID", "GetCurrentLocale", "GetRegion" })
			Check(!Has(Rt, Banned), std::string("the events runtime never reads ") + Banned);
		Check(Has(Rt, "FString File() { return FPaths::ProjectSavedDir() / TEXT(\"Events.txt\"); }") && Count(Rt, "SaveStringToFile") == 2 && Has(Rt, "FString MarkerFile() { return FPaths::ProjectSavedDir() / TEXT(\"Running.txt\"); }") && Has(Rt, "LGApple::ExcludeFromBackup(Path)"), "the queue file is outside the backed-up SaveGames folder, and left out of iOS backups");
		Check(Has(ReadFile(Ue5 + "/LastGod/Build/Android/res/xml/lg_backup_rules.xml"), "Saved/SaveGames/\" />") && Count(ReadFile(Ue5 + "/LastGod/Build/Android/res/xml/lg_backup_rules.xml"), "<include") == 1, "Android backs up SaveGames only");
		Check(Has(Rt, "SetHeader(TEXT(\"User-Agent\"), TEXT(\"TheLastGod\"))"), "the request names no OS version");
		// never in the way of play: no blocking call, sends only when online, QA builds send nothing unless asked
		Check(!Has(Rt, "ProcessRequestUntilComplete") && !Has(Rt, "FPlatformProcess::Sleep") && !Has(Rt, "->Wait("), "no blocking network call");
		Check(Has(Rt, "Events::ShouldSend(GQ, T, true) && Online()") && Has(Rt, "ENetworkConnectionType::None"), "a batch goes only when the phone is online");
		Check(Has(Rt, "#if UE_BUILD_SHIPPING") && Has(Rt, "bActive = QA.StartsWith(TEXT(\"send\"));") && Has(Rt, "if (bAutomatedRun) bActive = false;"), "Development / Test builds and bot runs send nothing unless asked");
		Check(Has(Rt, "bTest = PLATFORM_ANDROID && !LGShopRuntime::InstalledByStore();"), "a Shipping copy the store did not install is test data");
		// the heartbeat runs on the events' own ticker and goes through Track (so the Settings switch, a bot run, a
		// build that sends nothing and the test mark all hold for it); a new session counts from zero
		Check(Has(Rt, "if (const int Mark = Events::AdvanceClock(GClock, Delta)) Track(Events::HeartbeatEvent(Mark, GPart.load(), CurrentStage(), Now()));") && Count(Rt, "Events::HeartbeatEvent(") == 1, "session_heartbeat: from the session's clock, with the part and step, through Track, in one place");
		// session_end from the background, terminate and exit delegates, through Track, once until the app is back in
		// front; a background end flushes the queue and (iOS) holds a few seconds of background time; a switch turns it off
		Check(Count(Rt, "Events::SessionEndEvent(") == 1 && Has(Rt, "Track(Events::SessionEndEvent(static_cast<int>(GClock.Seconds), GPart.load(), CurrentStage(), How, T));"), "session_end: from the session's clock, through Track, in one place");
		Check(Has(Rt, "ApplicationWillEnterBackgroundDelegate.AddLambda([] { GBackgroundAt = FDateTime::UtcNow().ToUnixTimestamp(); if (Events::CrashReports) WriteMarker(false); EndSession(Events::EndBackground); });")
			&& Has(Rt, "GetApplicationWillTerminateDelegate().AddLambda([] { EndSession(Events::EndQuit); });") && Has(Rt, "OnPreExit.AddLambda([] { EndSession(Events::EndQuit); });"), "session_end on the background (Android's pause too), on terminate and on exit");
		Check(Has(Rt, "if (!bActive || bEnded || CVarSessionEnd.GetValueOnGameThread() == 0) return;") && Has(Rt, "GForeground = true; bEnded = false;"), "one end per trip out of the foreground; lg.EventsSessionEnd 0 turns it off");
		Check(Has(Rt, "Events::Flush(GQ, T);") && Has(Rt, "LGApple::HoldBackgroundTime(10.0);") && Has(ReadFile(Core + "/Private/IOS/LGApple.mm"), "beginBackgroundTaskWithName:@\"LGEventsSessionEnd\""), "a background end flushes the queue at once, with background time on iOS");
		Check(Has(Rt, "if (!Stage.IsEmpty()) { GStage = Stage; GStagePart = Part; }") && Has(Rt, "if (GStagePart != Part) { GStage.Reset(); GStagePart = 0; }"), "the step is the last one reached in the part the session is in");
		Check(Has(Rt, "if (bActive && Events::Add(GQ, E, Now())) Save();") && Has(Rt, "GClock = Events::PlayClock();") && Has(Rt, "Heartbeat();\n"), "Track holds the off switch; back after half an hour in the background the clock starts again");
		Check(Has(Rt, "const double Delta = GLastTickAt > 0.0 ? At - GLastTickAt : 0.0;") && !Has(Rt, "GClock.Seconds +="), "the clock is fed real time between two ticks, and only by the tested rule");
		// three moments of the first minutes, as steps of the plain kind: a part and a key the service takes as it stands
		// (an unknown field would have the whole batch refused; the version and the platform go with every batch already)
		{
			const std::string Gm = ReadFile(Core + "/Private/LGGameMode.cpp");
			const size_t First = Gm.find("VeyrPhaseReached = 1;"), Again = Gm.find("else LGEventsRuntime::MomentReached(Chapter, TEXT(\"boss_again\"));");
			Check(First != std::string::npos && Again != std::string::npos && First < Again && Again - First < 900, "boss_again: he stands before Veyr again after a fall, not at the first meeting");
			Events::Queue S = NewQueue();
			for (const char* K : { "boss_again", "gate_ring" })
				Check(Events::StageKey(K) == K && std::string(K).size() <= 24 && Events::Add(S, Events::StageEvent(1, K, T0), T0), std::string("the moment ") + K);
			const std::string B = Events::TakeBatch(S, "android", "1.0.54", false);
			Check(Count(B, "\"n\":\"stage_reached\"") == 2 && Count(B, "\"st\":") == 2 && Has(B, "\"av\":\"1.0.54\"") && Has(B, "\"p\":\"android\""), "they go out with a part, a time and the key; version and platform once for the batch: " + B);
		}
		Check(Events::BillingReason(2000000000) == "code_99999" && Events::BillingReason(-2147483647 - 1) == "code_m99999" && Events::BillingReason(-99999) == "code_m99999", "a code without a word fits the service's code_<n> form (five digits at most)");
	}

	std::printf("events tests: %d checks, %d failed\n", GChecks, GFailed);
	return GFailed == 0 ? 0 : 1;
}
