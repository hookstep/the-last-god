// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// the proven high tier, and the cheap quality it gets. Engine-free so Tests/LGHighTierTests.cpp checks it.
// Proven = measured or well-evidenced headroom, nothing else:
//   iOS      the device profiles that already offer 60 fps (lg.Allow60=1: iPhone 15 Pro and every iPhone after it, the
//            A16 / A17 Pro / M-series iPads). Measured: memory and GPU time to spare
//   Android  this year's and last year's flagship GPUs (Adreno 740-799 and 820+, Mali-G715 and later, any Immortalis, Xclipse
//            940+) with 7 GiB of memory or more, once AndroidMeasured is true. Off until then: not measured on our build, and
//            the value is set at the device profile's priority, so neither a Graphics preset nor the frame-rate governor can
//            take it back on a phone that heats up (no frame-time regression on phones). The GPU list stays ready for it
// Every other phone (the low, mid and plain High tiers) keeps exactly what it had.
// What the tier gets: anisotropic filtering at 4x. The mobile scalability runs 1x at Balanced (the iPhone's preset) and 2x
// at HD, so ground and walls seen at a slant blur into their small mips; 4x samples the larger ones. No memory (the same
// textures), a small texture-sampling cost the measured GPU margin covers. The texture sizes themselves are not raised:
// they are fixed by the cook, every iPhone shares one package, and Android's larger textures are the HD pack the player
// opts into (Graphics > HD / Ultra).
#pragma once

#include <string>

namespace LGCore
{
	struct HighTier
	{
		static constexpr int Anisotropy = 4;
		// the Android flagships join the tier once a frame-time run on one (Tools/perfgate.py, the thermal scenes) shows the
		// 4x costs nothing that matters
		static constexpr bool AndroidMeasured = false;
		// 7 GiB: every 8 GB phone (7.2-7.6 GiB reported), no 6 GB one
		static constexpr long long MinRamBytes = 7516192768LL;

		// the GPU family as the engine reports it ("Adreno (TM) 750", "Mali-G715", "Mali-G720-Immortalis MC12",
		// "Samsung Xclipse 940")
		static bool AndroidFlagshipGpu(const std::string& GpuFamily);
		// bIOSProven: the iOS device profile sets lg.Allow60=1
		static bool IsProven(bool bIOS, bool bIOSProven, const std::string& GpuFamily, long long RamBytes);
		// the anisotropy this device runs: Anisotropy on the proven tier, else 0 (leave the scalability's own value)
		static int AnisotropyFor(bool bOn, bool bIOS, bool bIOSProven, const std::string& GpuFamily, long long RamBytes);
	};
}
