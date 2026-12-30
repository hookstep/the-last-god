// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// Part 13: Arin on one knee before the Girl (LGCore/LGKneel.h; drawn by FLGAnimProxy::ApplyKneel, driven by FLGCoast::TickPose).
// The first look at the real game had him bent double with his face to the ground and the pot over his head, for three scenes.
// Held here: a knee and an instep on the ground and a foot flat on it, bones that keep their length, hips between what carries
// them, a back that is upright while he speaks and bent only at the pot, a head that is up, and the chapter's words for it
// (a hand held out stays out; a look down ends with the next word). And that the chapter says the words at the right lines.
#include "LGCore/LGKneel.h"

#include <cmath>
#include <cstdio>
#include <string>

static int GChecks = 0, GFailed = 0;
static void Check(bool bOk, const std::string& What)
{
	++GChecks;
	if (!bOk) { ++GFailed; std::printf("FAIL: %s\n", What.c_str()); }
}
static bool Near(float A, float B, float Slack = 0.02f) { return std::fabs(A - B) <= Slack; }
static float Dist(float Y0, float Z0, float Y1, float Z1) { return std::sqrt((Y1 - Y0) * (Y1 - Y0) + (Z1 - Z0) * (Z1 - Z0)); }

namespace K = LGCore::Kneel;

static void Body()
{
	const K::FNumbers N;
	// the skeleton's own legs, and a longer and a shorter man
	for (const float Scale : { 1.f, 0.85f, 1.2f })
	{
		const float Thigh = 42.5f * Scale, Shin = 40.5f * Scale, Ankle = 13.5f * Scale;
		const K::FLegs L = K::Legs(Thigh, Shin, Ankle, N);
		const std::string Of = " (legs x " + std::to_string(Scale) + ")";
		Check(Near(Dist(L.HipY, L.HipZ, L.DownKneeY, L.DownKneeZ), Thigh) && Near(Dist(L.DownKneeY, L.DownKneeZ, L.DownAnkleY, L.DownAnkleZ), Shin), "the leg that is down keeps its bones' lengths" + Of);
		Check(Near(Dist(L.HipY, L.HipZ, L.FrontKneeY, L.FrontKneeZ), Thigh) && Near(Dist(L.FrontKneeY, L.FrontKneeZ, L.FrontAnkleY, L.FrontAnkleZ), Shin), "the leg in front keeps its bones' lengths" + Of);
		Check(L.DownKneeZ > 3.f && L.DownKneeZ < 11.f && L.DownAnkleZ > 3.f && L.DownAnkleZ < 12.f, "knee and instep lie on the ground, not in it and not over it" + Of);
		Check(Near(L.FrontAnkleZ, Ankle), "the front foot stands on the ground as it does when he stands" + Of);
		Check(L.FrontKneeZ > L.HipZ + 0.3f * Thigh && std::fabs(L.FrontKneeY - L.FrontAnkleY) < 0.25f * Shin, "the front knee is up, over its foot: a shin that stands" + Of);
		Check(L.HipZ < 0.5f * (Thigh + Shin) && L.HipZ > L.DownAnkleZ + 0.3f * Thigh, "he is down: the hips rest over the heel, not in the ground" + Of);
		Check(L.DownAnkleY < L.HipY && L.HipY < L.FrontAnkleY && L.DownKneeY > L.HipY, "the hips lie between what carries them: the heel behind, knee and foot before" + Of);
		Check(L.DownKneeY < L.FrontAnkleY + 18.f * Scale, "the knee on the ground is not put out past the toes of the other foot" + Of);
	}
	// the pot has room: before the knee that is down and the toes of the front foot stand beside it, not in it
	const K::FLegs L = K::Legs(42.5f, 40.5f, 13.5f, N);
	Check(N.FootOut + 9.f - 5.f > N.PotHalfWideM * 100.f / 1.12f, "the front foot stands beside the pot he mends");
	Check(N.PotAheadM * 100.f / 1.12f > L.DownKneeY, "the pot stands before the knee that is down");
	Check(N.Ahead > 0.f && N.Ahead < 20.f, "his eyes stay about 0.36 m before his place, as every lens of the three scenes counts");
}

static void Words()
{
	const K::FNumbers N;
	K::FState S;
	Check(!S.bKneels && !K::Say(S, "down") && !S.bDown && !K::Say(S, "swallow"), "a man who stands neither looks down on a word nor swallows");
	Check(!K::Say(S, "up") && !S.bKneels, "nor up");
	Check(K::Say(S, "kneel") && S.bKneels && !S.bMends && !S.bHand, "kneel");
	Check(K::Lean(S, N) <= 20.f && K::Nod(S, -1.f, N) == 0.f, "while he speaks his back is upright and his head is up: no line is said by the top of a head");
	Check(K::Say(S, "down") && S.bDown && K::Nod(S, -1.f, N) >= 15.f && K::Nod(S, -1.f, N) <= 35.f, "down: his eyes go down, and his face is still there");
	Check(K::Say(S, "kneel") && !S.bDown && K::Nod(S, -1.f, N) == 0.f, "the next word brings his eyes up again");
	Check(K::Say(S, "hand") && S.bHand && S.bKneels, "the hand is held out, and he stays on his knee");
	Check(K::Say(S, "down") && S.bHand && K::Say(S, "swallow") && S.bHand, "it stays open through a look down and a swallow");
	Check(S.bDown && K::Say(S, "up") && !S.bDown && S.bHand && S.bKneels && K::Nod(S, -1.f, N) == 0.f, "up: his eyes come up from his open hand, and the hand stays open");
	Check(K::Say(S, "kneel") && !S.bHand && S.bKneels, "and is taken back at the next word for his body");
	Check(K::Say(S, "mend") && S.bMends && S.bKneels && K::Lean(S, N) >= 30.f && K::Lean(S, N) <= 50.f, "mend: bent to the pot, and no further than a back bends");
	S.bDown = true;
	Check(K::Nod(S, -1.f, N) == 0.f, "bent to the pot his eyes are on it already");
	Check(K::Say(S, "stand") && !S.bKneels && !S.bMends && !S.bHand && !S.bDown, "stand");
	Check(K::Say(S, "hand") && S.bHand && !S.bKneels, "a hand held out by a man who stands (the scenes Dry and Snow)");
	Check(!K::Say(S, "dance") && !S.bHand, "a word nobody knows is no pose, and says so");
	// a swallow is short and small, and over
	Check(K::Nod(K::FState(), 0.5f * N.SwallowS, N) > 2.f && K::Nod(K::FState(), 0.5f * N.SwallowS, N) < 8.f && K::Nod(K::FState(), N.SwallowS + 0.01f, N) == 0.f && K::Nod(K::FState(), -1.f, N) == 0.f, "a swallow");
	float Most = 0.f;
	for (float T = 0.f; T < 9.f; T += 0.05f) Most = std::fmax(Most, std::fabs(K::Breath(T, N)));
	Check(Most > 0.5f && Most < 1.5f && N.BreathS > 3.f && N.BreathS < 6.f, "he breathes: one sees it, and it is no heaving");
}

int main()
{
	Body(); Words();
	std::printf("LGKneelTests: %d checks, %d failed\n", GChecks, GFailed);
	return GFailed ? 1 : 0;
}
