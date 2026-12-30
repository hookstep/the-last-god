// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// The combo machine in a program of its own: a few presses go in, moves with their times come out. No engine and no picture.
//
//   python3 try.py combo          L L L L: four presses of the light button
//   python3 try.py combo LLH      light, light, heavy: another move comes at the end
//
// Take this file as a start when you want the combos in your own game. You write a ComboHost, which is told what happens, and
// you call Press, Release and Tick. docs/USE-IT-IN-YOUR-GAME.md lists the files that belong to it.
#include "LGCore/LGComboCore.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>

using namespace LGCore;

static std::string Read(const char* Path) { std::ifstream F(Path); std::stringstream S; S << F.rdbuf(); return S.str(); }

// what your game does when the machine speaks. Here it only prints
struct FPrinter : ComboHost
{
	double Now = 0, Reach = 0;
	bool bCutting = false;
	void OnMoveStarted(const MoveSpec& Move, double) override
	{
		bCutting = false; Reach = 0;
		std::printf("  %.2f s  %s begins (%s, %.2f s long, %.0f damage)\n", Now, Move.Name.c_str(), Move.Id.c_str(), Move.Total, Move.Damage);
	}
	// Called several times a frame while a blade is dangerous. Your game asks here: does a foe stand between the hand and Head?
	void OnSweep(const MoveSpec&, int, int, const Vec3& Head, double) override
	{
		if (!bCutting) std::printf("  %.2f s    the blade can hit from now on\n", Now);
		bCutting = true;
		Reach = std::max(Reach, std::hypot(Head.X, Head.Z)); // metres on the ground, seen from where he stood
	}
	void OnMoveEnded(const MoveSpec& Move, bool bInterrupted) override
	{
		std::printf("  %.2f s    %s %s. It reached %.1f m\n", Now, Move.Name.c_str(), bInterrupted ? "gives way" : "is over", Reach);
	}
};

int main(int Argc, char** Argv)
{
	const std::string Presses = Argc > 1 ? Argv[1] : "LLLL";
	MoveTable Moves;
	if (!Moves.LoadMovesetCsv(Read("LastGod/Content/Data/Moveset.csv")) || !Moves.LoadRootsCsv(Read("LastGod/Content/Data/Roots.csv"))) { std::printf("The tables of moves are not here.\n"); return 1; }

	FPrinter Host;
	ComboMachine Arin;
	Arin.Init(&Moves, Tuning());
	Arin.SetHost(&Host);
	Arin.Weapon = EWeapon::Tethers;

	constexpr double FrameS = 1.0 / 60, ThumbS = 0.35; // a thumb that presses every 0.35 s
	size_t Next = 0;
	for (int Frame = 0; Frame < 60 * 20 && (Next < Presses.size() || Arin.IsAttacking()); ++Frame)
	{
		Host.Now = Frame * FrameS;
		if (Next < Presses.size() && Host.Now >= Next * ThumbS)
		{
			const EButton Button = Presses[Next] == 'H' || Presses[Next] == 'h' ? EButton::Heavy : EButton::Light;
			std::printf("  %.2f s  > %s\n", Host.Now, Button == EButton::Heavy ? "HEAVY" : "LIGHT");
			Arin.Press(Button);
			Arin.Release(Button);
			++Next;
		}
		Arin.Tick(FrameS);
	}
	std::printf("\nA press that comes too early is kept, and fires as soon as the move allows it.\nLastGod/Content/Data/Moveset.csv holds all of this: NextL and NextH say which move comes next. Change a line, run it again.\n");
	return 0;
}
