// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// The long beard on bones (v7t), engine-free. ULGHeadAnimInstance runs it each frame; Tests/LGFaceTests.cpp
// checks it.
//
// From v7t the hanging part of Arin's long beard is weighted to a chain of three bones under the head: beard_01 at the
// chin, beard_02 at 40% of the hang, beard_03 at 80%. Rigid on the head, a beard 11 cm long follows a nod into the
// chest and a turn into the mantle's fur; on the chest's bones (v7o to v7s) it stayed over the sternum and sheared.
// Here it stays the head's, as a beard does (it turns with the head whole: on the chest's bones it sheared), with three
// things on top: the hang leans forward from beard_01, a little at rest, more as the head nods down, and as much more as
// it takes to clear the chest, a capsule on the bone that carries the chest's skin (spine_04), sized to the body plus
// 8 mm; a damped spring carries the joints, so the hang lags a sudden move and settles; and a joint the swing carries
// into the chest is pushed out of it.
//
// Everything is in the CHEST's frame: the body's component space as that bone carries it from the reference pose.
// Centimetres, +X his left, +Y his front, +Z up (the engine's component space of the reference pose). So the whole
// body turning, running or leaning takes the beard with it, and only the head's move against the chest, and a share of
// the chin's acceleration, moves the chain.
#pragma once

namespace LGCore
{
namespace Beard
{
	struct V3 { double X = 0.0, Y = 0.0, Z = 0.0; };
	// a rotation, v' = q v q*: the engine's FQuat, component for component
	struct Q4 { double X = 0.0, Y = 0.0, Z = 0.0, W = 1.0; };

	V3 Rotate(const Q4& Q, const V3& V);
	// A after B (B is applied first), as the engine's A * B
	Q4 Mul(const Q4& A, const Q4& B);
	// the shortest turn that takes the direction From to the direction To
	Q4 Between(const V3& From, const V3& To);
	// T of the way from no turn to Q (T 0..1)
	Q4 Part(const Q4& Q, double T);
	// Q as Swing after Twist, Twist the turn about Axis (a unit vector)
	void SwingTwist(const Q4& Q, const V3& Axis, Q4& Swing, Q4& Twist);
	double AngleDeg(const Q4& Q);

	// a capsule: every point within R of the segment A..B
	struct Capsule { V3 A, B; double R = 0.0; };
	// The chest under the beard, in the chest's frame: fitted to the front of the body's skin in its reference pose
	// (between the collar bones and the pectorals: within 5 mm of the skin from
	// 134 to 148 cm up), lying across the chest HalfWidth cm either side of the middle, with 8 mm added. That skin is
	// weighted to spine_04 (0.64 to 0.95 of it; none of it to spine_05), so that is the bone the frame is taken from.
	Capsule Chest(double HalfWidth = 5.0);
	// A shoulder under the mantle's fur, in the reference pose (round F): from the base of the neck at the back, A, down
	// the trapezius to the shoulder joint, B, fitted to the skin the chest's capsule does not cover between the neck and
	// the arm (nine tenths of it inside, the rest out by 1.1 cm at most), with 8 mm added. The fur stands 2.4 cm above it
	// on average. In the game A rides spine_05 and B the clavicle (ULGHeadAnimInstance), since that skin is shared between
	// spine_04, the clavicle and the neck.
	Capsule Shoulder(bool bLeft);
	// Round G: an arm's radius under its skin and bracer, fitted on the body's mesh, plus 8 mm: the upper arm (shoulder to
	// elbow, 27.8 cm: the skin lies 6.1 cm from the bone at the median, 8.5 at nine tenths) and the forearm (elbow to
	// wrist: its leather 4.2 and 5.2). The game lays them from the arm's own joints while he swings.
	double UpperArmRadius();
	double ForearmRadius();
	// how far outside a capsule a point is (negative: inside), cm
	double Outside(const Capsule& C, const V3& P);

	struct Params
	{
		// the hang leans forward from beard_01 (about the head's own left-right axis) by Bias degrees, by PerDown more
		// for every degree the head is nodded down from the chest, and then by as much more as it takes to bring the
		// lower two joints out of the chest; never past BiasMax
		double Bias = 15.0, PerDown = 0.5, BiasMax = 80.0;
		// round G: the lean and the turn about the chin are shared down the chain, so the hang curves where it broke at
		// beard_01: how much of each a bone has by its end (beard_01 0.45, beard_02 0.35 more, beard_03 the last 0.20;
		// at 0.40 / 0.35 / 0.25 the turned and nodded pose ran out of turn at 65 degrees, 0.8 cm short of clear).
		// The angles above and SwingMax are the tip's; 1, 1, 1 is the straight hang of rounds E and F
		double Share[3] = { 0.45, 0.80, 1.0 };
		// a head tipped up takes PerUp degrees of the lean back per degree, down to DropMax degrees toward the chest
		double PerUp = 1.25, DropMax = 10.0;
		// the spring that carries a joint to where it belongs: its rate (rad/s) and damping (1 = no overshoot at all)
		double Rate = 14.0, Damping = 0.8;
		// the share of the chin's acceleration the joints feel (they lag a sudden start and run on at a stop), and its cap
		double Inertia = 0.35, MaxAccel = 1500.0;
		// with the lean set, the hang is turned about the chin, by the least turn that brings the lower two joints out of
		// every capsule (the shoulders, when the chin is carried over one), up to SwingMax degrees
		double SwingMax = 80.0;
		// a bone may swing this far off where it belongs, degrees
		double ConeDeg = 20.0;
		// the beard's body behind each joint, cm (beard_02's head, beard_03's head, the tip): that much is kept between
		// the joint and the chest's capsule. Under what it rests at (1.9 cm at beard_03's head, 0.4 at the tip, which
		// lies past the mesh's end), so the reference pose is left alone. The first joint is not held off the chest: it is
		// the beard under the chin, which lies on the throat as made
		double Body[3] = { 0.0, 0.8, 0.3 };
		// a jump of the chain's first joint by more than this in one frame starts it afresh (a cut, a teleport), cm
		double Reset = 30.0;
	};

	// the chain as it rests: beard_01's head (the chin), beard_02's, beard_03's, and the tip, in the chest's frame
	struct Rest { V3 J[4]; };

	struct Chain
	{
		V3 P[3];        // the joints below the chin: beard_02's head, beard_03's head, the tip
		V3 Vel[3];
		bool bLive = false;
	};

	struct Pose
	{
		V3 J[4];            // the chin and the three joints
		Q4 Turn[3];         // each bone's turn from its reference orientation, in the chest's frame
		double MinClear = 0.0;   // the least distance of a lower joint's body from any capsule, cm (0 = touching)
		double Clear[8] = { 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0 };   // the same against each capsule given (the first eight)
		double SwingDeg = 0.0;   // the turn about the chin that took the hang out of them
		double LeanDeg = 0.0;    // beard_01's forward lean this frame
		double DownDeg = 0.0;    // the head's nod down from the chest it was worked out from
	};

	// One frame. Chin: where the head has the chain's first joint now. HeadFromChest: the head's turn against the chest
	// beyond the reference pose. Accel: the chin's acceleration in the chest's axes, cm/s2. A frame longer than 0.1 s is
	// taken as 0.1 s (a hitch is not simulated through).
	// Bodies: the capsules the hang is kept out of, the chest first (the lean is worked out against it alone); one with
	// no radius is left out.
	Pose Step(Chain& C, const Rest& R, const Params& P, const Capsule* Bodies, int Count, const V3& Chin, const Q4& HeadFromChest, const V3& Accel, double Dt);
}
}
