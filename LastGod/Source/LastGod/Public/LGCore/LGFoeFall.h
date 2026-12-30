// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#pragma once
// a foe that falls into a chasm. A fight ("until": {"kill": true}) ends when nobody of it is alive, and a
// fall cost a foe nothing: thrown, juggled or driven over the lip of a swing chasm (14 to 106 m deep), or running straight
// after Arin who had swung across, he stood at the bottom unhurt, out of reach, for good. The story stood still and only
// Quit and Continue helped. Now such a fall is his death, and Arin's fight counts it.
//
// What is a fall into the depth, and what is not:
//   - it is measured from the ground he last stood on, never from the top of a flight: an uppercut, a juggle and their
//     landing on the same ground are nothing, however high they went
//   - in the air AirDropM under that ground he is gone there (nobody sees him that far down, and a chasm may have no floor)
//   - landed LandDropM or more under it he dies on landing, if he came down in a fall and not sliding along a slope
//     (LandShare of the speed a free fall from that height has)
//   - a body somebody else moves does not fall: held, lifted, rising out of the snow (Carried), the ground he is measured
//     from goes down with him; set down somewhere else in one step (a scene, a respawn, the net under a beat), it is
//     forgotten until he stands again; and one who came into the world in the air has none yet
// Never a boss, a dummy of the practice, or a foe whose own last scene follows his death: the caller leaves them out.
// Plain C++ (Tests/LGFoeFallTests.cpp); the game's side is ALGEnemy::WatchFall and ALGEnemy::Landed (switch lg.FoeFall).
#include <algorithm>
#include <cmath>

namespace LGCore
{
	namespace FoeFall
	{
		constexpr double AirDropM = 12.0;
		constexpr double LandDropM = 4.0;     // Arin's hard landing (LGCore::Fall::HardLandM); a foe's jump down a step is less
		constexpr double LandShare = 0.8;     // of a free fall's speed from that height, at the world's own gravity
		constexpr double WorldG = 9.8;        // m/s^2 (a thrown foe falls at 18, he is faster still)
		constexpr double SetDownM = 1.5;      // a step down in one frame this much longer than his own speed makes: he was set down
		constexpr double DoomS = 0.35;        // landed deep he lies this long before he is dead: down first, as anyone thrown is

		// what his body does this frame. Carried: something else has it (held, lifted, rising, a scene)
		enum class EFoot { Ground, Air, Carried };

		inline double LandSpeedMs(double DropM) { return DropM <= 0.0 ? 0.0 : LandShare * std::sqrt(2.0 * WorldG * DropM); }

		class Watch
		{
		public:
			// once a frame: the height of his feet (m), his own speed (m/s, down is negative), the frame's seconds
			void See(EFoot Foot, double FeetM, double VzMs, double Dt)
			{
				const double Down = VzMs < 0.0 ? -VzMs : 0.0;
				if (bSeen && Foot != EFoot::Carried && Was != EFoot::Carried && LastM - FeetM > std::max(Down, LastDown) * Dt + SetDownM) bKnown = false;
				if (Foot == EFoot::Ground) { bKnown = true; EdgeM = FeetM; }
				else if (Foot == EFoot::Carried && bKnown) EdgeM = std::min(EdgeM, FeetM);
				bSeen = true;
				Was = Foot;
				LastM = FeetM;
				LastDown = Down;
			}
			// he is set down somewhere else on purpose
			void Forget() { bKnown = bSeen = false; }
			bool Known() const { return bKnown; }
			// how far his feet are under the ground he last stood on (0 when there is none to measure from)
			double UnderM(double FeetM) const { return bKnown ? EdgeM - FeetM : 0.0; }
			// gone in the air
			bool Gone(EFoot Foot, double FeetM) const { return Foot == EFoot::Air && UnderM(FeetM) >= AirDropM; }
			// landed too deep. Speed: how fast he came down (m/s, positive)
			bool LandsDead(double FeetM, double SpeedMs) const { const double D = UnderM(FeetM); return D >= LandDropM && SpeedMs >= LandSpeedMs(D); }
		private:
			double EdgeM = 0.0, LastM = 0.0, LastDown = 0.0;
			EFoot Was = EFoot::Carried;
			bool bKnown = false, bSeen = false;
		};
	}
}
