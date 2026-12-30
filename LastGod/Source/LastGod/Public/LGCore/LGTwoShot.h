// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#pragma once
// (the scene audit: in the Chapter I awakening the lying father is off the screen for all of "Father! Don't
// die!"; the listener was in the frame for 0 of 8 Chapter I lines and 16 of 21 in the Rimegorge): a spoken line with a
// listener in the scene is filmed as a two-shot, both in the frame, never a solo close-up of the speaker. The solo close-up
// is left for a line nobody else is part of, and for a pair no lens can hold at the size the face check needs (a listener
// far ahead of the speaker: see FarGapM). Plain C++ (Tests/LGTwoShotTests.cpp); ULGCameraGuard::R36SpeakerShot gives it
// the bodies and the world's line checks.
//
// A shot passes when, through the lens:
//   - the speaker's eyes, crown and chest sit inside the frame (SpeakerFrame), the face turned to the lens (MinToward)
//     and the head-to-chest span at MinSpan of the frame's height or more (the face check's 0.25, LGCameraGuard R36FaceOk);
//   - the listener's head and crown sit inside the frame too (ListenerFrame), and, lying, the chest as well, so the body
//     reads as a body and not a head on the ground (the father in the awakening);
//   - a listener nearer the lens fills at most ListenerHeadMax of the frame's height;
//   - the view tilts between PitchMin and PitchMax (down far enough to see a body on the ground, never up a nose);
//   - nothing in the world or of either body stands between the lens and the speaker's eyes or the listener's head.
// The best of the rest: the speaker's face most toward the lens, the scene's side of the line between the two (the
// 180-degree rule), the face at about TargetSpan of the frame, a level view.
#include <algorithm>
#include <cmath>
#include <vector>

namespace LGCore
{
	namespace TwoShot
	{
		struct V3 { double X = 0, Y = 0, Z = 0; };
		inline V3 operator+(const V3& A, const V3& B) { return { A.X + B.X, A.Y + B.Y, A.Z + B.Z }; }
		inline V3 operator-(const V3& A, const V3& B) { return { A.X - B.X, A.Y - B.Y, A.Z - B.Z }; }
		inline V3 operator*(const V3& A, double K) { return { A.X * K, A.Y * K, A.Z * K }; }
		inline double Dot(const V3& A, const V3& B) { return A.X * B.X + A.Y * B.Y + A.Z * B.Z; }
		inline double Len(const V3& A) { return std::sqrt(Dot(A, A)); }
		inline V3 Unit(const V3& A) { const double L = Len(A); return L > 1e-9 ? A * (1.0 / L) : V3{}; }

		constexpr double Pi = 3.14159265358979323846;
		inline double Rad(double D) { return D * Pi / 180.0; }
		inline double Deg(double R) { return R * 180.0 / Pi; }

		constexpr double MinSpan = 0.27, TargetSpan = 0.34;
		constexpr double MinToward = 0.3;
		constexpr double SpeakerFrame = 0.8, ListenerFrame = 0.9;
		constexpr double ListenerHeadMax = 0.3;
		// when two people stand within NearGapCm, a listener nearer the lens than the speaker shows at most this share
		// of the frame's width (his shoulders and Arin's pelt, ShoulderHalfCm each side of his head); no such lens: no
		// two-shot, the speaker's own close-up
		constexpr double ListenerWidthMax = 0.15, ShoulderHalfCm = 40.0, NearGapCm = 255.0, SpeakerXSoft = 0.5, EdgeCost = 6.0, NearSpeakerXMax = 0.6;
		constexpr double PitchMin = -45.0, PitchMax = 20.0;
		constexpr double FovMin = 18.0, FovMax = 62.0; // horizontal degrees
		// past this many metres (times the speaker's size) between the two, with the listener ahead of the speaker's face,
		// no lens frames both at MinSpan: the solo close-up stays (the tests measure it)
		constexpr double FarGapM = 5.0;

		// one body, in centimetres (UE axes: X forward, Y right, Z up). Head: the head bone; Chest: the face check's point
		// under it (the head less a fifth of the height); Eye and Face: the eyes and the way the face looks (unit)
		struct Body
		{
			V3 Head, Chest, Eye, Face;
			double Height = 180.0;
			bool bLying = false;
			double Scale() const { return std::clamp(Height / 180.0, 0.8, 3.0); }
			V3 Crown() const { return Head + V3{ 0, 0, 16.0 * Scale() }; }
			V3 Top() const { return Head + V3{ 0, 0, 14.0 }; }
		};

		struct View { V3 Lens; double Yaw = 0, Pitch = 0, Fov = 40; };

		// (Saska's first close-up had a large ornate body over the left third of the frame, Edrun's two a dark wall
		// right behind him where the earlier lens had the lit cabin): the speaker's close-up also weighs what stands
		// behind and around the face. BackCm: how far past the head the view runs before it meets the world (a wall at
		// 1 m reads as a dark slab, the village at 10 m as a set); Clutter: how many of the frame's side rays meet
		// scenery nearer the lens than the speaker (a prop between the lens and the set). Worth at most SetDepthWorth
		// (three steps of 20 degrees round the face) and SetClutterCost a ray
		constexpr double SetDepthFullCm = 900.0, SetDepthWorth = 2.0, SetClutterCost = 1.5, SetLightWorth = 2.0, SetPropCost = 18.0;
		constexpr int SetLightsMax = 2;
		// the set's worth counts only for a lens the face is turned to at least this much (face. to-lens); a close-up is cut
		// again mid-line only for a prop over this share of the frame's width
		constexpr double SetFaceToward = 0.6, SetPropRecut = 0.12;
		// a line's close-up chosen again keeps the lens it holds unless another scores this much more
		constexpr double SetHold = 1.5;
		// a solo close-up chosen again within its line keeps its lens and aim when the new lens is within this of it
		constexpr double LineLockCm = 60.0;
		// a prop behind the speaker counts when it is within this far behind the face and covers at least SetPropBehindMin of
		// the frame's width, at SetPropBehindWeight of a prop in front, and stands at least SetPropBehindTallCm (no ground slabs)
		constexpr double SetPropBehindCm = 800.0, SetPropBehindMin = 0.15, SetPropBehindWeight = 0.6, SetPropBehindTallCm = 100.0;
		// Lights: the set's own lights (torches, fires, lit windows) in the frame behind the speaker, the lit cabin of the
		// earlier lens; PropShare: the share of the frame's width that scenery or another body beside, before or (large)
		// behind the face covers (the one over Saska's frame had no collision, so no ray met it: its bounds are counted)
		inline double SetScore(double BackCm, int Clutter, int Lights = 0, double PropShare = 0.0)
		{
			return std::clamp(BackCm / SetDepthFullCm, 0.0, 1.0) * SetDepthWorth + std::min(Lights, SetLightsMax) * SetLightWorth
				- Clutter * SetClutterCost - std::clamp(PropShare, 0.0, 1.0) * SetPropCost;
		}
		// the most the set can move a lens: worth at most this many 20-degree steps round the face
		constexpr double SetWorthMax = SetDepthWorth + SetLightsMax * SetLightWorth;
		// a line whose two-shot found no lens is searched again this many times, these seconds apart: over the line's first
		// 3.9 s as before (a scene's first line starts before its sequence has posed the bodies), the settled pose last. It
		// was 13 times, every 0.3 s: up to 240 lenses each, on the game thread
		constexpr int TwoRetries = 3;
		constexpr double TwoRetryWaits[TwoRetries] = { 0.3, 0.9, 2.7 };
		inline double TwoRetryWait(int Left) { return TwoRetryWaits[std::clamp(TwoRetries - Left, 0, TwoRetries - 1)]; }
		// the scenery round a line's speaker is gathered once for the line; again only when actors were spawned since, or
		// the speaker has gone further than this (what stands still is kept only within this much more than its reach)
		constexpr double SetGatherSlackCm = 400.0;
		inline bool SetGatherHolds(bool bSameLine, bool bSameActors, double MovedCm) { return bSameLine && bSameActors && MovedCm <= SetGatherSlackCm; }
		// the frame's side rays the clutter is counted on (across, up; -1..1 of the frame)
		// (and the frame's edges: a post at Edrun's roof close-up filled the left 15% between the old rays)
		constexpr double SetRays[8][2] = { { -0.7, 0.0 }, { -0.4, -0.3 }, { 0.4, -0.3 }, { 0.7, 0.0 }, { -0.7, -0.5 }, { 0.7, -0.5 }, { -0.92, 0.1 }, { 0.92, 0.1 } };

		// the share of the frame's width a listener's shoulders fill, centred at X across the frame (-1..1) at Depth cm, through
		// a lens of this horizontal FOV (0 when he stands as far off as the speaker or behind: the far one, not a foreground
		// mass)
		constexpr double ForeDepth = 1.0;
		inline double ForeWidth(double X, double Depth, double SpeakerDepth, double Fov, double Scale)
		{
			if (Depth >= SpeakerDepth * ForeDepth || Depth <= 1.0) return 0.0;
			const double T = std::tan(Fov * Pi / 360.0);
			const double W = ShoulderHalfCm * Scale / (Depth * T);
			const double Lo = std::max(-1.0, X - W), Hi = std::min(1.0, X + W);
			return std::max(0.0, Hi - Lo) * 0.5;
		}

		// a point through the view: X, Y across the frame in -1..1 (Y up), as LGUE3::Project; false behind the lens
		inline bool Project(const V3& P, const View& Vw, double Aspect, double& OutX, double& OutY, double* OutDepth = nullptr)
		{
			const double Cy = std::cos(Rad(Vw.Yaw)), Sy = std::sin(Rad(Vw.Yaw)), Cp = std::cos(Rad(Vw.Pitch)), Sp = std::sin(Rad(Vw.Pitch));
			const V3 F{ Cp * Cy, Cp * Sy, Sp }, R{ -Sy, Cy, 0 }, U{ -Sp * Cy, -Sp * Sy, Cp };
			const V3 D = P - Vw.Lens;
			const double X = Dot(D, F);
			if (X <= 1.0) return false;
			const double T = std::tan(Rad(std::clamp(Vw.Fov, 5.0, 170.0)) * 0.5);
			OutX = Dot(D, R) / (X * T);
			OutY = Dot(D, U) / (X * T / std::max(0.1, Aspect));
			if (OutDepth) *OutDepth = X;
			return true;
		}

		// how far the face turns to the lens: 1 straight at it
		inline double Toward(const Body& B, const V3& Lens) { return Dot(B.Face, Unit(Lens - B.Eye)); }
		// the face check's head-to-chest span through the view, a share of the frame's height
		inline double Span(const Body& B, const View& Vw, double Aspect)
		{
			double X0, Y0, X1, Y1;
			if (!Project(B.Top(), Vw, Aspect, X0, Y0) || !Project(B.Chest, Vw, Aspect, X1, Y1)) return 0.0;
			return std::fabs(Y0 - Y1) * 0.5;
		}

		struct Shot
		{
			View Vw;
			double Score = -1e9, Span = 0, Toward = 0, SpX = 9, SpY = 9, LiX = 9, LiY = 9, Fore = 0;
			bool bSide = false;
		};

		// the points that have to be in the frame, the speaker's first (the frame each must sit in: Lim)
		struct Pt { V3 P; double Lim; };
		inline void FramePoints(const Body& S, const Body& L, std::vector<Pt>& Out)
		{
			Out.clear();
			Out.push_back({ S.Eye, SpeakerFrame });
			Out.push_back({ S.Crown(), SpeakerFrame + 0.06 });
			Out.push_back({ S.Chest, SpeakerFrame + 0.1 });
			Out.push_back({ L.Head, ListenerFrame });
			Out.push_back({ L.Crown(), ListenerFrame + 0.06 });
			if (L.bLying) Out.push_back({ L.Chest, ListenerFrame });
		}

		// the view from Lens that holds every point, turned to centre them and opened just wide enough; false if no
		// FOV up to FovMax holds them
		inline bool Fit(const V3& Lens, const std::vector<Pt>& Pts, double Aspect, View& Out)
		{
			// start on the middle of the points' directions
			V3 Mid{};
			for (const Pt& P : Pts) Mid = Mid + Unit(P.P - Lens);
			Mid = Unit(Mid);
			Out.Lens = Lens;
			Out.Yaw = Deg(std::atan2(Mid.Y, Mid.X));
			Out.Pitch = Deg(std::asin(std::clamp(Mid.Z, -1.0, 1.0)));
			Out.Fov = 90.0;
			for (int Pass = 0; Pass < 3; ++Pass)
			{
				const double T = std::tan(Rad(Out.Fov) * 0.5);
				double MinX = 1e9, MaxX = -1e9, MinY = 1e9, MaxY = -1e9, Need = 0.0;
				for (const Pt& P : Pts)
				{
					double X, Y;
					if (!Project(P.P, Out, Aspect, X, Y)) return false;
					MinX = std::min(MinX, X); MaxX = std::max(MaxX, X); MinY = std::min(MinY, Y); MaxY = std::max(MaxY, Y);
				}
				// centre: turn by the middle of the spread (in the lens's own tangent space)
				Out.Yaw += Deg(std::atan((MinX + MaxX) * 0.5 * T));
				Out.Pitch += Deg(std::atan((MinY + MaxY) * 0.5 * T / std::max(0.1, Aspect)));
				// and the narrowest lens that still holds each point inside its own limit
				for (const Pt& P : Pts)
				{
					double X, Y;
					if (!Project(P.P, Out, Aspect, X, Y)) return false;
					Need = std::max({ Need, std::fabs(X) * T / P.Lim, std::fabs(Y) * T / P.Lim });
				}
				Out.Fov = std::max(FovMin, Deg(2.0 * std::atan(Need)));
				if (Out.Fov > FovMax + 1e-6) return false;
			}
			return true;
		}

		// Fit opens the lens just wide enough for the two, so they always stood at the frame's two edges (0.8 of its half
		// width) with a fence and snow in the middle of it (every line of the father's in Chapter One). The shot that is taken is
		// opened on, from the same place, until both heads are within MiddleX, and never so far that the speaker's face comes
		// under MiddleSpan (the face check's own line is 0.25). A head that would still stand past MiddleEdge costs its lens
		// EdgeCost, as a near speaker's does: a lens further round, from which the two stand closer together, wins
		constexpr double MiddleX = 0.55, MiddleSpan = 0.30, MiddleEdge = 0.60;
		inline void Middle(const Body& S, const Body& L, double Aspect, Shot& C)
		{
			const double More = std::min(std::max(std::fabs(C.SpX), std::fabs(C.LiX)) / MiddleX, C.Span / MiddleSpan);
			if (More <= 1.0) return;
			C.Vw.Fov = std::min(FovMax, Deg(2.0 * std::atan(std::tan(Rad(C.Vw.Fov) * 0.5) * More)));
			C.Span = Span(S, C.Vw, Aspect);
			double SD = 0.0, LD = 0.0;
			Project(S.Eye, C.Vw, Aspect, C.SpX, C.SpY, &SD);
			Project(L.Head, C.Vw, Aspect, C.LiX, C.LiY, &LD);
			C.Fore = ForeWidth(C.LiX, LD, SD, C.Vw.Fov, L.Scale());
		}

		// the two-shot from the candidates round the speaker's face. Clear(Lens) answers the world's and the bodies' checks
		// (true: nothing between the lens and the speaker's eyes or the listener's head, the lens in no body or wall).
		// Side: +1 / -1 the scene's side of the line from speaker to listener (the 180-degree rule), 0 either.
		// Tried: how many candidates passed the geometry (for the log). bMiddle: the shot taken is opened by Middle
		template <class FClear>
		bool Best(const Body& S, const Body& L, double Aspect, double Side, FClear&& Clear, Shot& Out, int* Tried = nullptr, bool bMiddle = true)
		{
			// (the caps hold for two people at talking distance; a boss, or anyone across the yard, is still filmed over Arin's shoulder)
			const bool bNear = !S.bLying && !L.bLying && std::max(S.Scale(), L.Scale()) <= 1.2 && Len(V3{ L.Head.X - S.Head.X, L.Head.Y - S.Head.Y, 0 }) <= NearGapCm;
			std::vector<Pt> Pts;
			FramePoints(S, L, Pts);
			const V3 FaceH = Unit(V3{ S.Face.X, S.Face.Y, 0 });
			const V3 Axis = Unit(V3{ L.Head.X - S.Head.X, L.Head.Y - S.Head.Y, 0 });
			const V3 Perp{ -Axis.Y, Axis.X, 0 };
			const V3 Base = Len(FaceH) > 0.1 ? FaceH : Axis;
			const double BaseYaw = Deg(std::atan2(Base.Y, Base.X));
			const double K = S.Scale();
			std::vector<Shot> Ok;
			auto Try = [&](const V3& Lens, double Turn)
			{
				Shot C;
				if (!Fit(Lens, Pts, Aspect, C.Vw)) return;
				if (C.Vw.Pitch < PitchMin || C.Vw.Pitch > PitchMax) return;
				C.Toward = Toward(S, Lens);
				if (C.Toward < MinToward) return;
				double LD = 0.0, Ignore = 0.0;
				if (!Project(L.Head, C.Vw, Aspect, Ignore, Ignore, &LD)) return;
				// a listener between the lens and the speaker: his head no more than ListenerHeadMax of the frame (the lens
				// opened wider for it if need be: every point stays in, nearer the middle)
				const double HeadVT = 30.0 * L.Scale() / (2.0 * ListenerHeadMax * std::max(30.0, LD));
				C.Vw.Fov = std::max(C.Vw.Fov, Deg(2.0 * std::atan(HeadVT * std::max(0.1, Aspect))));
				if (C.Vw.Fov > FovMax + 1e-6) return;
				C.Span = Span(S, C.Vw, Aspect);
				if (C.Span < MinSpan) return;
				if (!Project(S.Eye, C.Vw, Aspect, C.SpX, C.SpY) || !Project(L.Head, C.Vw, Aspect, C.LiX, C.LiY)) return;
				C.bSide = Side == 0.0 || Dot(Lens - S.Head, Perp) * Side > 0.0;
				const double LT = Toward(L, Lens);
				double SD = 0.0, Sx = 0.0, Sy = 0.0;
				Project(S.Eye, C.Vw, Aspect, Sx, Sy, &SD);
				C.Fore = ForeWidth(C.LiX, LD, SD, C.Vw.Fov, L.Scale());
				if (bNear && C.Fore > ListenerWidthMax) return;
				// (and the speaker's face off the frame's edge: Arin's "(line)" sat at 0.8 with empty ground
				// filling the rest; no such lens: the clean single)
				if (bNear && std::fabs(C.SpX) > NearSpeakerXMax) return;
				C.Score = C.Toward * 4.0 + (C.bSide ? 2.0 : 0.0) - std::fabs(C.Span - TargetSpan) * 6.0 + std::max(0.0, LT) * 0.8
					- std::fabs(C.Vw.Pitch) / 30.0 - std::fabs(Turn) / 120.0
					// (a lens near 40 degrees, not a fisheye or a telephoto from the ground; and not looking up at the speaker)
					- std::fabs(C.Vw.Fov - 40.0) / 25.0 - std::max(0.0, C.Vw.Pitch - 6.0) / 6.0
					// (at talking distance her face toward a third where a lens allows, not on the frame's edge, half cut)
					- (bNear ? std::max(0.0, std::fabs(C.SpX) - SpeakerXSoft) * EdgeCost : 0.0);
				if (bMiddle)
				{
					Shot O = C;
					Middle(S, L, Aspect, O);
					C.Score -= std::max(0.0, std::max(std::fabs(O.SpX), std::fabs(O.LiX)) - MiddleEdge) * EdgeCost;
				}
				Ok.push_back(C);
			};
			// round the speaker's face: turned off its way, raised, nearer and further
			for (const double Turn : { 0.0, 15.0, -15.0, 30.0, -30.0, 45.0, -45.0, 60.0, -60.0, 75.0, -75.0 })
			for (const double Elev : { -8.0, 0.0, 8.0, 16.0, 26.0, 38.0, 50.0 })
			for (const double Dist : { 140.0, 180.0, 230.0, 290.0, 370.0, 470.0, 600.0 })
			{
				const double Y = Rad(BaseYaw + Turn), E = Rad(Elev);
				Try(S.Eye + V3{ std::cos(E) * std::cos(Y), std::cos(E) * std::sin(Y), std::sin(E) } * (Dist * K), Turn);
			}
			// and over the listener's shoulder: behind him on the line from the speaker, to either side (the listener's
			// head and shoulder near the frame's edge, a longer lens on the speaker's face: the reach past 3 m)
			const double KL = L.Scale();
			for (const double Back : { 40.0, 80.0, 130.0, 190.0, 260.0, 350.0, 450.0 })
			for (const double Off : { 45.0, 70.0, 100.0, 140.0 })
			for (const double Up : { -10.0, 15.0, 40.0 })
			for (const double SideK : { 1.0, -1.0 })
				Try(L.Head + Axis * (Back * KL) + Perp * (SideK * Off * KL) + V3{ 0, 0, Up * KL }, 30.0);
			if (Tried) *Tried = static_cast<int>(Ok.size());
			std::sort(Ok.begin(), Ok.end(), [](const Shot& A, const Shot& B) { return A.Score > B.Score; });
			// the world's checks only on the best few (each is a handful of traces)
			int Asked = 0;
			for (const Shot& C : Ok)
			{
				if (++Asked > 240) break;
				if (!Clear(C.Vw.Lens)) continue;
				Out = C;
				if (bMiddle) Middle(S, L, Aspect, Out);
				return true;
			}
			return false;
		}
	}
}
