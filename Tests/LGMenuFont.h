// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// The advance widths of the menu's and the HUD's face (Roboto Bold, the engine's default), thousandths of an em, letters 32 to
// 126, read from the engine's own font file: a test measures a line as the game draws it. A size S draws S x 4/3 units to the em
#pragma once
#include <string>
namespace LGMenuFont
{
	constexpr int Wide[] = {
		249, 272, 406, 595, 594, 739, 657, 216, 347, 348, 418, 545, 258, 436, 291, 403,
		574, 574, 574, 574, 574, 574, 574, 574, 574, 574, 284, 274, 509, 577, 517, 499,
		887, 636, 637, 636, 662, 556, 556, 666, 706, 293, 555, 637, 556, 870, 706, 688,
		637, 704, 637, 618, 574, 687, 636, 881, 636, 636, 568, 278, 421, 278, 438, 446,
		331, 537, 564, 516, 564, 523, 349, 564, 564, 267, 265, 536, 267, 865, 564, 564,
		564, 564, 352, 516, 348, 564, 511, 736, 511, 511, 511, 330, 253, 330, 648,
	};
	inline float Width(const std::string& T, int Size)
	{
		int Sum = 0;
		for (const unsigned char C : T) Sum += C >= 32 && C < 127 ? Wide[C - 32] : C >= 0xC0 ? 600 : 0;
		return static_cast<float>(Sum) * 0.001f * static_cast<float>(Size) * 4.f / 3.f;
	}
}
