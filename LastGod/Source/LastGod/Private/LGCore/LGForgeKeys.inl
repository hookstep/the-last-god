// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// Written by Scripts/forge_keys.py from the design notes: change it there, not here.
// {second of the scene, value}, straight lines between them; a piece is drawn from its first second to its second one

constexpr FNum SwordFront[] = { { 33.55, 0.0 }, { 34.65, 1.0 }, { 35.0, 1.55 } };
constexpr FNum SwordSoft[] = { { 33.55, 0.55 } };
constexpr FNum SwordBehind[] = { { 33.55, 0.95 }, { 34.45, 1.0 }, { 35.0, 1.1 } };
constexpr FNum SwordAhead[] = { { 33.55, 0.0 } };
constexpr FNum SwordKeepFrom[] = { { 33.55, 0.0 } };
constexpr FNum SwordKeepTo[] = { { 33.55, 1.0 } };
constexpr FNum SwordRun[] = { { 34.45, 0.0 }, { 35.0, 1.0 } };
constexpr FNum HalfFront[] = { { 35.18, 2.0 } };
constexpr FNum HalfSoft[] = { { 35.18, 0.55 } };
constexpr FNum HalfBehind[] = { { 35.18, 1.1 } };
constexpr FNum HalfAhead[] = { { 35.18, 1.1 } };
constexpr FNum HalfKeepFrom[] = { { 36.15, 0.0 }, { 36.4, 0.14 } };
constexpr FNum HalfKeepTo[] = { { 35.46, 1.0 }, { 36.05, 0.5 }, { 36.4, 0.14 } };
constexpr FNum HalfRun[] = { { 35.18, 1.0 } };
constexpr FNum FlowFront[] = { { 35.68, 0.08 }, { 36.25, 1.08 } };
constexpr FNum FlowSoft[] = { { 35.5, 0.25 } };
constexpr FNum FlowBehind[] = { { 35.5, 0.7 } };
constexpr FNum FlowAhead[] = { { 35.5, 1.1 } };
constexpr FNum FlowKeepFrom[] = { { 35.68, 0.0 }, { 36.25, 1.0 } };
constexpr FNum FlowKeepTo[] = { { 35.5, 0.0 }, { 36.05, 1.0 } };
constexpr FNum FlowRun[] = { { 35.5, 1.0 } };
constexpr FNum CoilFront[] = { { 35.68, 0.0 }, { 36.25, 1.0 }, { 36.5, 1.7 } };
constexpr FNum CoilSoft[] = { { 35.68, 0.6 } };
constexpr FNum CoilBehind[] = { { 36.25, 0.5 }, { 36.6, 0.46 }, { 37.1, 0.26 }, { 37.6, 0.0 } };
constexpr FNum CoilAhead[] = { { 35.68, 0.85 } };
constexpr FNum CoilKeepFrom[] = { { 35.68, 0.0 } };
constexpr FNum CoilKeepTo[] = { { 35.68, 0.0 }, { 36.25, 1.0 } };
constexpr FNum CoilRun[] = { { 35.68, 0.0 } };
constexpr FNum BrandFront[] = { { 35.95, -0.25 }, { 36.45, 1.0 }, { 36.5, 1.45 } };
constexpr FNum BrandSoft[] = { { 35.95, 0.45 } };
constexpr FNum BrandBehind[] = { { 35.95, 0.85 }, { 36.5, 0.8 } };
constexpr FNum BrandAhead[] = { { 35.95, 1.1 } };
constexpr FNum BrandKeepFrom[] = { { 35.95, 0.0 } };
constexpr FNum BrandKeepTo[] = { { 35.95, 0.0 }, { 36.45, 1.0 } };
constexpr FNum BrandRun[] = { { 35.95, 1.0 }, { 36.45, 0.0 } };
constexpr FNum FistFront[] = { { 32.55, 0.0 }, { 33.4, 1.0 }, { 34.4, 3.0 } };
constexpr FNum FistTail[] = { { 33.2, 0.35 } };
constexpr FNum FistStay[] = { { 33.2, 0.5 }, { 34.65, 0.75 }, { 36.05, 0.75 }, { 36.6, 0.35 }, { 37.1, 0.0 } };
constexpr FNum FistStrength[] = { { 33.2, 1.0 } };
constexpr FNum VeinsFront[] = { { 32.55, 0.0 }, { 33.4, 1.0 }, { 34.4, 3.0 } };
constexpr FNum VeinsTail[] = { { 32.55, 0.35 } };
constexpr FNum VeinsStay[] = { { 32.55, 0.35 }, { 33.4, 0.5 }, { 35.4, 0.45 }, { 35.9, 0.0 } };
constexpr FNum VeinsStrength[] = { { 32.55, 1.0 } };
constexpr FNum RealBrandHeat[] = { { 36.5, 0.8 }, { 36.8, 0.7 }, { 37.27, 0.56 }, { 37.76, 0.0 } };

// Front, Soft, Behind, Ahead, KeepFrom, KeepTo, Run, Tail, Stay, Strength, Heat
constexpr FRow Rows[] = {
	{ 33.6, 35.18, { { SwordFront, 3 }, { SwordSoft, 1 }, { SwordBehind, 3 }, { SwordAhead, 1 }, { SwordKeepFrom, 1 }, { SwordKeepTo, 1 }, { SwordRun, 2 }, { nullptr, 0 }, { nullptr, 0 }, { nullptr, 0 }, { nullptr, 0 } } }, // Sword
	{ 35.18, 36.4, { { HalfFront, 1 }, { HalfSoft, 1 }, { HalfBehind, 1 }, { HalfAhead, 1 }, { HalfKeepFrom, 2 }, { HalfKeepTo, 3 }, { HalfRun, 1 }, { nullptr, 0 }, { nullptr, 0 }, { nullptr, 0 }, { nullptr, 0 } } }, // Half
	{ 35.5, 36.25, { { FlowFront, 2 }, { FlowSoft, 1 }, { FlowBehind, 1 }, { FlowAhead, 1 }, { FlowKeepFrom, 2 }, { FlowKeepTo, 2 }, { FlowRun, 1 }, { nullptr, 0 }, { nullptr, 0 }, { nullptr, 0 }, { nullptr, 0 } } }, // Flow
	{ 35.68, 37.6, { { CoilFront, 3 }, { CoilSoft, 1 }, { CoilBehind, 4 }, { CoilAhead, 1 }, { CoilKeepFrom, 1 }, { CoilKeepTo, 2 }, { CoilRun, 1 }, { nullptr, 0 }, { nullptr, 0 }, { nullptr, 0 }, { nullptr, 0 } } }, // Coil
	{ 35.95, 36.5, { { BrandFront, 3 }, { BrandSoft, 1 }, { BrandBehind, 2 }, { BrandAhead, 1 }, { BrandKeepFrom, 1 }, { BrandKeepTo, 2 }, { BrandRun, 2 }, { nullptr, 0 }, { nullptr, 0 }, { nullptr, 0 }, { nullptr, 0 } } }, // Brand
	{ 33.2, 37.1, { { FistFront, 3 }, { nullptr, 0 }, { nullptr, 0 }, { nullptr, 0 }, { nullptr, 0 }, { nullptr, 0 }, { nullptr, 0 }, { FistTail, 1 }, { FistStay, 5 }, { FistStrength, 1 }, { nullptr, 0 } } }, // Fist
	{ 32.55, 35.9, { { VeinsFront, 3 }, { nullptr, 0 }, { nullptr, 0 }, { nullptr, 0 }, { nullptr, 0 }, { nullptr, 0 }, { nullptr, 0 }, { VeinsTail, 1 }, { VeinsStay, 4 }, { VeinsStrength, 1 }, { nullptr, 0 } } }, // Veins
	{ 36.5, 37.76, { { nullptr, 0 }, { nullptr, 0 }, { nullptr, 0 }, { nullptr, 0 }, { nullptr, 0 }, { nullptr, 0 }, { nullptr, 0 }, { nullptr, 0 }, { nullptr, 0 }, { nullptr, 0 }, { RealBrandHeat, 4 } } }, // RealBrand
};
