// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// A strip of skin for the bodies whose own mesh has a hole under the bracer: numbers made from the game's body meshes. The
// meshes are art and not in this repository, and neither is the strip: the table below has one empty row, which fits no body.
// LG::CloseForearms (LGAnim.cpp) hangs a strip on its bone as a mesh of its own in the body's skin material.
#pragma once

namespace LGCore
{
namespace Forearm
{
	struct Vert { float X, Y, Z, NX, NY, NZ, U, V; };
	// the strip lies on the forearm: further than this from the bone it rides, the body is not the one the table was made from
	constexpr float MaxFromBoneCm = 30.f;
	struct Patch
	{
		const char* Mesh;        // the body's file
		const char* Bone;        // the bone it rides
		const Vert* Verts;
		int NumVerts, NumRim;
		const unsigned short* Tris;   // three a triangle
		int NumTris, NumFill;
	};

	constexpr Patch Patches[] = {
		{ "", "", nullptr, 0, 0, nullptr, 0, 0 },
	};
}
}
