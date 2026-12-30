// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// a body that draws no legs is measured by the hem of its shroud (LGCore/LGHem.h: the six hem points of SKM_Hollow, a
// frame's reading, the float and the sink, a fight's probe, the summary and its verdict), and the wiring in ALGEnemy,
// the gates and the gate document. The grounds are the runs' own: what a line says is under foot_l and foot_r, as the
// ground over the body's sole plane (the line's gap turned: "19.0 cm under X" is X 19.0 cm over the sole). A log has no
// hem yet: the hem's own heights here are the mesh's (the reference pose) and the body's own clips' (veyrhem
// verify/hemclips.py, the clips' FBX through the six points at Veyr's 1.45). Run by Tests/run-tests.sh: hem-tests
// <ue5>.
#include "LGCore/LGHem.h"

#include <cmath>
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
static std::string ReadFile(const std::string& P) { std::ifstream F(P); std::stringstream S; S << F.rdbuf(); return S.str(); }
static bool Has(const std::string& Hay, const std::string& Needle) { return Hay.find(Needle) != std::string::npos; }
static bool Near(float A, float B, float Tol = 0.05f) { return std::fabs(A - B) < Tol; }

namespace Ft = LGCore::Feet;
namespace Hm = LGCore::Hem;
static const float Wz = 0.71f; // (a foe's walkable floor, the engine's 44.8 degrees)

// a hem point: where the pose has it over the sole plane, the ground's top over that plane, how steep
static Hm::Seen Pt(float OverSole, float Ground, float NormalZ = 1.f) { Hm::Seen S; S.bHit = true; S.OverSoleCm = OverSole; S.GroundCm = Ground; S.NormalZ = NormalZ; return S; }
static Hm::Seen Air(float OverSole) { Hm::Seen S; S.OverSoleCm = OverSole; return S; }

int main(int Argc, char** Argv)
{
	const std::string Ue5 = Argc > 1 ? Argv[1] : "..";
	const Hm::Body* Hollow = Hm::BodyFor("SKM_Hollow");
	Check(Hollow != nullptr && Hollow->N == 6 && Hm::MaxPoints == 6, "SKM_Hollow has six hem points");
	Check(Hm::BodyFor("SKM_Briar") == nullptr && Hm::BodyFor("SKM_Mardun") == nullptr && Hm::BodyFor(nullptr) == nullptr && Hm::BodyFor("") == nullptr, "no other mesh has any: its hem is not measured");
	if (!Hollow) { std::printf("hem: %d checks, %d failed\n", GChecks, GFailed); return 1; }
	const float Veyr = Hm::RestCm(*Hollow, 1.45f), Small = Hm::RestCm(*Hollow, 1.25f);
	{
		// the points: the mesh's own (Tests/hem_points_test.py finds each in the asset). The lowest is the front tatter,
		// 14.736 cm over the sole in the reference pose; left and right mirror each other; none is a leg's bone
		Check(Near(Veyr, 21.37f) && Near(Small, 18.42f), "the lowest hem point at rest: Veyr 21.4 cm (drawn at 1.45), a later boss 18.4 (at 1.25)");
		Check(Near(Hm::FloatCm(Veyr), 36.37f) && Near(Hm::FloatCm(Small), 33.42f) && Hm::TolCm == Ft::TolCm && Hm::TolCm == 15.f, "the float's line: the reference pose's own gap and the gate's 15 cm (36.4, 33.4)");
		bool bCloth = true, bMirror = true;
		float Out = 0.f;
		for (int I = 0; I < Hollow->N; ++I)
		{
			const std::string B = Hollow->Points[I].Bone;
			bCloth = bCloth && Has(B, "_cloth_") && !Has(B, "thigh") && !Has(B, "calf") && !Has(B, "foot") && !Has(B, "upperarm");
			Out = std::fmax(Out, std::hypot(Hollow->Points[I].X, Hollow->Points[I].Y));
		}
		for (int I = 1; I < 5; I += 2)
			bMirror = bMirror && Near(Hollow->Points[I].X, -Hollow->Points[I + 1].X, 0.001f) && Near(Hollow->Points[I].Y, Hollow->Points[I + 1].Y, 0.001f) && Near(Hollow->Points[I].Z, Hollow->Points[I + 1].Z, 0.001f);
		Check(bCloth, "each point hangs on a cloth bone of the pelvis or the spine (not a sleeve's, not a leg's)");
		Check(bMirror, "the side tatters mirror each other");
		Check(Out > 30.f && Out < 40.f && Hollow->Points[0].Y > 0.f && Hollow->Points[5].Y < 0.f, "the points ring the body, 17-36 cm out at a scale of 1, the front one in front (+Y)");
	}
	{
		// ---- one frame ----
		// a flat floor at his sole, the reference pose: the hem its rest height over it, nothing in
		Hm::Seen P[6];
		for (int I = 0; I < 6; ++I) P[I] = Pt(Hollow->Points[I].Z * 1.45f, 0.f);
		Hm::Measure M = Hm::Read(P, 6, Wz);
		Check(!M.bNoGround && Near(M.LowCm, Veyr) && M.LowBy == 0 && M.GroundInCm == 0.f && M.DrawnInCm == 0.f && M.PoseInCm == 0.f && !Hm::Floats(M, Hm::FloatCm(Veyr)) && !Hm::Sunk(M),
			"the reference pose on a flat floor: the front tatter 21.4 cm over it, no float, no sink");
		// the same floor, his ready stance (A_Hollow_Idle: the lowest tatter 6.7-24.8 cm under the sole plane on every frame)
		// and his heavy (Swing3: 23.8-70.1): in the floor as drawn, by the pose alone. Not the ground's: no sink
		for (const float Dip : { 6.7f, 16.1f, 24.8f, 35.5f, 70.1f })
		{
			for (int I = 0; I < 6; ++I) P[I] = Pt(Hollow->Points[I].Z * 1.45f - Veyr - Dip, 0.f);
			M = Hm::Read(P, 6, Wz);
			Check(Near(M.DrawnInCm, Dip) && Near(M.PoseInCm, Dip) && M.GroundInCm == 0.f && !Hm::Sunk(M) && !Hm::Floats(M, Hm::FloatCm(Veyr)) && Near(M.LowCm, -Dip),
				"a flat floor, the pose's own dip: drawn in the floor by it, and none of it the ground's");
		}
		// the same on a floor 2 cm over or under his sole
		for (const float G : { -1.6f, 1.7f })
		{
			for (int I = 0; I < 6; ++I) P[I] = Pt(Hollow->Points[I].Z * 1.25f, G);
			M = Hm::Read(P, 6, Wz);
			Check(!Hm::Floats(M, Hm::FloatCm(Small)) && !Hm::Sunk(M) && Near(M.LowCm, Small - G) && M.GroundInCm == 0.f, "a later boss on her hall's floor passes, at rest");
			for (int I = 0; I < 6; ++I) P[I] = Pt(-30.f, G);
			M = Hm::Read(P, 6, Wz);
			Check(!Hm::Floats(M, Hm::FloatCm(Small)) && !Hm::Sunk(M) && Near(M.GroundInCm, std::fmax(0.f, G)), "and in her own clips: the floor's 1.7 cm is all the ground adds");
		}
	}
	{
		// the terrain 50.5 and 44.5 cm under his sole under foot_l and foot_r. The hem at its rest height over that:
		// 65.9 cm of air under the lowest tatter
		Hm::Seen P[2] = { Pt(Veyr, -50.5f), Pt(Veyr, -44.5f) };
		Hm::Measure M = Hm::Read(P, 2, Wz);
		Check(Near(M.LowCm, Veyr + 44.5f, 0.1f) && M.LowBy == 1 && Hm::Floats(M, Hm::FloatCm(Veyr)) && !Hm::Sunk(M), "a body held up 44.5 cm with its hem at rest floats: 65.9 cm");
		// the same ground with the hem where his strike's first frame has it (Swing1: 35.4 cm under the sole plane): 9.1 cm
		// over the ground. The pose reaches down: what a player sees is not a float
		P[0].OverSoleCm = P[1].OverSoleCm = -35.4f;
		M = Hm::Read(P, 2, Wz);
		Check(Near(M.LowCm, 9.1f, 0.1f) && !Hm::Floats(M, Hm::FloatCm(Veyr)) && M.GroundInCm == 0.f && Near(M.PoseInCm, 35.4f), "the same ground under a pose that hangs the hem 35.4 cm lower: 9.1 cm over it, no float");
		// one tatter over the rock he stands on, the others over the ground beside it: he stands on the rock
		Hm::Seen R[3] = { Pt(Veyr, -1.0f), Pt(Veyr + 2.f, -45.f), Pt(Veyr + 16.f, -52.f) };
		M = Hm::Read(R, 3, Wz);
		Check(Near(M.LowCm, Veyr + 1.f) && M.LowBy == 0 && !Hm::Floats(M, Hm::FloatCm(Veyr)), "a hem with one tatter over the rock under him is not floating");
		// at the line, and a hair over it
		Hm::Seen E[1] = { Pt(Veyr, -15.f) };
		Check(!Hm::Floats(Hm::Read(E, 1, Wz), Hm::FloatCm(Veyr)), "15 cm more air than the reference pose shows: at the line, no float");
		E[0].GroundCm = -15.2f;
		Check(Hm::Floats(Hm::Read(E, 1, Wz), Hm::FloatCm(Veyr)), "15.2 cm more: a float");
	}
	{
		// The feet read 26.2 cm under
		Hm::Seen P[2] = { Pt(Veyr, 6.9f, 0.95f), Pt(Veyr, 26.2f, 0.86f) };
		Hm::Measure M = Hm::Read(P, 2, Wz);
		Check(Near(M.GroundInCm, 26.2f - Veyr, 0.1f) && Near(M.DrawnInCm, 26.2f - Veyr, 0.1f) && M.PoseInCm == 0.f && M.InBy == 1 && !Hm::Sunk(M), "the hem at rest has 21.4 cm of room: the rock takes it 4.8 cm in, under the line");
		// the same rock with the hem at his sole plane (his own clips): the rock has it in by its whole 26.2
		P[0].OverSoleCm = P[1].OverSoleCm = 0.f;
		M = Hm::Read(P, 2, Wz);
		Check(Near(M.GroundInCm, 26.2f) && Hm::Sunk(M), "with the hem at his sole plane the rock has it 26.2 cm in: a sink");
		// and with the pose's own dip under it (the ready stance, 16.1 cm): drawn 42.3 in, 26.2 of it the ground's
		P[0].OverSoleCm = P[1].OverSoleCm = -16.1f;
		M = Hm::Read(P, 2, Wz);
		Check(Near(M.DrawnInCm, 42.3f) && Near(M.GroundInCm, 26.2f) && Near(M.PoseInCm, 16.1f) && Hm::Sunk(M), "under the pose's own dip the ground's share is still its 26.2");
		// ground under his sole plane takes nothing in past the pose, however deep the pose hangs the hem
		Hm::Seen D[1] = { Pt(-40.f, -10.f) };
		M = Hm::Read(D, 1, Wz);
		Check(Near(M.DrawnInCm, 30.f) && M.GroundInCm == 0.f && !Hm::Sunk(M), "a dip under him buries less of the hem than a flat floor would: nothing is the ground's");
		// what the pose clears is not in: a tatter the pose holds 30 cm up over ground that rises 25 is 5 cm clear of it
		Hm::Seen U[2] = { Pt(30.f, 25.f), Pt(30.f, 0.f) };
		M = Hm::Read(U, 2, Wz);
		Check(M.GroundInCm == 0.f && Near(M.LowCm, 5.f), "a tatter the pose holds over what rises under it is not in it");
		// at the line and over it
		Hm::Seen E[1] = { Pt(0.f, 15.f) };
		Check(!Hm::Sunk(Hm::Read(E, 1, Wz)), "15 cm in past the pose's own: at the line");
		E[0].GroundCm = 15.2f;
		Check(Hm::Sunk(Hm::Read(E, 1, Wz)), "15.2: a sink");
	}
	{
		// foot_r over the terrain 6.4 cm under it. The side is beside him: not his ground
		Hm::Seen P[2] = { Pt(0.f, 20.7f, 0.41f), Pt(0.f, -6.4f, 0.98f) };
		Hm::Measure M = Hm::Read(P, 2, Wz);
		Check(Hm::KindOf(P[0], Wz) == Ft::EKind::Side && !M.bNoGround && M.GroundInCm == 0.f && Near(M.LowCm, 6.4f) && M.LowBy == 1, "the side of a rock beside him takes no tatter in");
		Hm::Seen Q[2] = { Pt(0.f, -11.2f, 0.93f), Pt(0.f, 35.1f, 0.95f) };
		M = Hm::Read(Q, 2, Wz);
		Check(Hm::KindOf(Q[1], Wz) == Ft::EKind::Prop && M.GroundInCm == 0.f && Near(M.LowCm, 11.2f), "a top more than 30 cm over his sole is beside him while a tatter has a floor");
		// every tatter under such a top: he is in it
		Hm::Seen B[2] = { Pt(0.f, 41.f), Pt(0.f, 35.1f) };
		M = Hm::Read(B, 2, Wz);
		Check(!M.bNoGround && Near(M.GroundInCm, 41.f) && Hm::Sunk(M), "with no floor under any tatter the tops are his ground: sunk");
		// nothing under the hem, or only sides
		Hm::Seen N[2] = { Air(10.f), Pt(10.f, 22.f, 0.3f) };
		M = Hm::Read(N, 2, Wz);
		Check(M.bNoGround && M.LowBy < 0 && !Hm::Floats(M, Hm::FloatCm(Veyr)) && !Hm::Sunk(M), "no ground of its own under the hem: nothing is read");
		Check(Near(Hm::Read(N, 2, Wz).PoseInCm, 0.f) && Hm::PoseInCm(Air(-12.f)) == 12.f, "the pose's own dip is the pose's, ground or none");
	}
	{
		// ---- a fight ----
		Hm::Probe Pr;
		const float Float = Hm::FloatCm(Veyr);
		Hm::Seen Flat[1] = { Pt(Veyr, 0.f) }, Dip[1] = { Pt(-24.8f, 0.f) }, Up[1] = { Pt(Veyr, -44.5f) }, In[1] = { Pt(0.f, 26.2f) }, None[1] = { Air(5.f) };
		bool bAnyOff = false;
		for (int I = 0; I < 100; ++I) bAnyOff = Pr.Frame(Hm::Read(Flat, 1, Wz), Float, false, false, "chase@1.0s") || bAnyOff;
		Check(!bAnyOff, "a flat frame is not off");
		Pr.Frame(Hm::Read(Dip, 1, Wz), Float, false, false, "idle@2.0s");
		Check(Pr.Frames == 101 && Pr.GroundFrames == 101 && Pr.OffFrames == 0 && Near(Pr.MaxOverCm, Veyr) && Pr.MaxInCm == 0.f && Near(Pr.DrawnMaxInCm, 24.8f) && Near(Pr.PoseMaxInCm, 24.8f) && Pr.MaxWhat == "chase@1.0s",
			"a fight on a flat floor: no frame off, the pose's dip kept as drawn and as the pose's own");
		Check(Hm::Verdict(Pr, Veyr).empty(), "it passes");
		Hm::Probe Fl = Pr;
		Check(Fl.Frame(Hm::Read(Up, 1, Wz), Float, false, false, "windup@7.4s") && Fl.OffFrames == 1 && Near(Fl.MaxOverCm, Veyr + 44.5f, 0.1f) && Fl.MaxWhat == "windup@7.4s", "a grounded frame that floats is off, and named");
		Check(Has(Hm::Verdict(Fl, Veyr), "the hem 65.9 cm over the ground (36.4 at most: 21.4 in the reference pose and 15)") && Has(Hm::Verdict(Fl, Veyr), "1 grounded frame(s) off (none)"), "the verdict says the float and its line");
		Hm::Probe Sk = Pr;
		Check(Sk.Frame(Hm::Read(In, 1, Wz), Float, false, false, "stagger@5.5s") && Sk.OffFrames == 1 && Near(Sk.MaxInCm, 26.2f), "a grounded frame the ground has in is off");
		Check(Has(Hm::Verdict(Sk, Veyr), "the ground has the hem 26.2 cm in past the pose's own (15 at most)"), "the verdict says the sink");
		// the air (a leap, a fall, held, lying): no float is read; a sink is, as the feet's "below"; the dive: nothing
		Hm::Probe A = Pr;
		Check(!A.Frame(Hm::Read(Up, 1, Wz), Float, false, true, "") && A.GroundFrames == 101 && Near(A.MaxOverCm, Veyr) && A.OffFrames == 0, "in the air a hem over the ground is no float");
		Check(!A.Frame(Hm::Read(In, 1, Wz), Float, false, true, "") && Near(A.MaxInCm, 26.2f) && A.OffFrames == 0 && !Hm::Verdict(A, Veyr).empty(), "in the air the ground in the hem still counts for the sink");
		Hm::Probe Dv = Pr;
		Check(!Dv.Frame(Hm::Read(In, 1, Wz), Float, true, false, "") && Dv.MaxInCm == 0.f && Dv.Frames == 102 && Hm::Verdict(Dv, Veyr).empty(), "the dive's frames are not read");
		Hm::Probe Ng = Pr;
		Check(!Ng.Frame(Hm::Read(None, 1, Wz), Float, false, false, "") && Ng.NoGroundFrames == 1 && Ng.GroundFrames == 101, "a frame with no ground under the hem is counted as that, not as a grounded one");
		// the summary's counts, as Tools/mardun_gate.py reads them
		const std::string S = Hm::Counts(Fl, Veyr);
		Check(S == "frames=102 ground_frames=102 hem_max_over_cm=65.9 hem_max_in_cm=0.0 hem_off_frames=1 drawn_max_in_cm=24.8 pose_max_in_cm=24.8 rest_cm=21.4 float_cm=36.4 no_ground_frames=0 worst=windup@7.4s",
			"the summary's counts: " + S);
		Check(Has(Hm::Counts(Hm::Probe(), Small), "rest_cm=18.4 float_cm=33.4") && Has(Hm::Counts(Hm::Probe(), Small), "worst=-"), "a later boss's line carries her own rest height; no worst moment reads -");
	}
	{
		// ---- the wiring ----
		const std::string Run = ReadFile(Ue5 + "/LastGod/Source/LastGod/Private/LGMardunRuntime.cpp"), Hdr = ReadFile(Ue5 + "/LastGod/Source/LastGod/Public/LGEnemy.h");
		const size_t Fn = Run.find("bool ALGEnemy::HemBones() const"), End = Run.find("float ALGEnemy::HemRestCm() const", Fn);
		const std::string Bones = Fn != std::string::npos && End != std::string::npos ? Run.substr(Fn, End - Fn) : std::string();
		Check(Has(Bones, "Ref.FindBoneIndex(FName(TEXT(\"foot_l\"))), Ref.FindBoneIndex(FName(TEXT(\"foot_r\")))") && Has(Bones, "RD->LODRenderData[L].ActiveBoneIndices")
			&& Has(Bones, "bDrawn = Active.Contains(static_cast<FBoneIndexType>(Feet[0])) || Active.Contains(static_cast<FBoneIndexType>(Feet[1]));") && Has(Bones, "bHemNoLegs = !bDrawn && HemLods > 0;"),
			"a body draws no legs when its foot bones are in no LOD's active bones: by the mesh, every LOD looked at");
		Check(Has(Bones, "bool bDrawn = Feet[0] == INDEX_NONE || Feet[1] == INDEX_NONE || !RD;") && Has(Bones, "if (Active.Num() == 0) continue;"), "a skeleton with no foot bones, or a mesh with no LOD to read, is not taken for one");
		Check(Has(Bones, "LGCore::Hem::BodyFor(TCHAR_TO_UTF8(*Asset->GetName()))") && !Has(Bones, "ELGFoeKind::"), "the hem points are the mesh's, by its asset's name: no boss is named");
		const size_t See = Run.find("void ALGEnemy::HemSee("), SeeEnd = Run.find("FString ALGEnemy::HemDetail(", See);
		const std::string Body = See != std::string::npos && SeeEnd != std::string::npos ? Run.substr(See, SeeEnd - See) : std::string();
		Check(Has(Body, "const float Sole = static_cast<float>(C.Z - Half) + BodyDropCm();") && Has(Body, "Seen[I].OverSoleCm = static_cast<float>(At.Z) - Sole;") && Has(Body, "Seen[I].GroundCm = static_cast<float>(Hit.ImpactPoint.Z) - Sole;"),
			"each point and the ground under it against the body's own sole plane, the body's drop in it, as the feet's");
		Check(Has(Body, "FloorTrace(GetWorld(), this, Hit, FVector(At.X, At.Y, C.Z + Half), FVector(At.X, At.Y, C.Z - Half - 800.f), Q) && !Hit.bStartPenetrating"), "the ground under a point is traced as under a foot: what stops his body, from his hips down");
		Check(Has(Body, "FAnimationRuntime::GetComponentSpaceTransformRefPose(Ref, B).InverseTransformPosition(FVector(P.X, P.Y, P.Z))") && Has(Body, "M->GetBoneTransform(B).TransformPosition(HemLocal[I])"),
			"a point goes where its bone goes: the vertex's place in the reference pose, carried by the bone's transform this frame");
		Check(Has(Body, "while (B > 0 && Active && !Active->Contains(static_cast<FBoneIndexType>(B))) B = Ref.GetParentIndex(B);") && Has(Body, "const int32 Lod = M->GetPredictedLODLevel();") && Has(Body, "&RD->LODRenderData[Lod].ActiveBoneIndices"),
			"a LOD that skins nothing to the tatter's bone: read from the nearest bone up the chain that the LOD he is drawn at does skin to");
		Check(Has(Body, "if (!HemBones() || !M || M->GetNumComponentSpaceTransforms() == 0) return;"), "a body with no pose yet is not read");
		Check(!Has(Body, "SetRelativeLocation") && !Has(Body, "FeetSnapCm") && !Has(Bones, "SetRelativeLocation"), "a measure only: nothing here moves him");
		const size_t Pb = Run.find("void ALGEnemy::TickMardunProbe("), PbEnd = Run.find("void ALGEnemy::LogMardunSummary(", Pb);
		const std::string Probe = Pb != std::string::npos && PbEnd != std::string::npos ? Run.substr(Pb, PbEnd - Pb) : std::string();
		Check(Has(Probe, "if (bAll && !IsHidden() && HemBones())") && Has(Probe, "HemProbe.Frame(Hm, Float, bDive, bOffFeet,") && Has(Probe, "const bool bOffFeet = bInAir || State == ELGFoeState::Finished;"),
			"measured on the feet probe's own frames, under lg.QAFeetProbe, with its dive and its air (and the finisher on him, for the float); never while he is out of sight");
		Check(Has(Probe, "const bool bLog = bOff && HemProbe.OffFrames < 5;") && Has(Probe, "TEXT(\"FeetProbe: %s hem %.1f cm over the ground (%s) %s\")") && Has(Probe, "TEXT(\"FeetProbe: %s hem %.1f cm in the ground past the pose's own (%s) %s\")"),
			"the first five off frames are logged, a float or a sink");
		Check(Has(Probe, "TEXT(\"FeetProbe: %s hem measured (the body draws no legs: foot_l and foot_r in none of %d LODs' active bones): %d points of %s, the lowest %.1f cm over the sole in the reference pose, drawn at %.2f; a float over %.1f cm, a sink %.0f cm past the pose's own\")")
			&& Has(Probe, "TEXT(\"FeetProbe: %s hem not measured (the body draws no legs: foot_l and foot_r in none of %d LODs' active bones; LGCore/LGHem.h has no hem points for %s)\")"),
			"once a fight the log says the body draws no legs and what is measured of it");
		const std::string Sum = PbEnd != std::string::npos ? Run.substr(PbEnd, 6000) : std::string();
		const size_t FeetSum = Sum.find("TEXT(\"FeetProbe: %s summary frames=%d"), HemSum = Sum.find("TEXT(\"FeetProbe: %s hem summary %s (%s)\")");
		Check(FeetSum != std::string::npos && HemSum != std::string::npos && FeetSum < HemSum && Has(Sum, "LGCore::Hem::Counts(HemProbe, HemRestCm())") && Has(Sum, "if (HemProbe.Frames > 0)"),
			"the hem's summary follows the feet's, only for a body whose hem was measured");
		Check(Has(Sum, "TEXT(\"FeetProbe: %s hem highest %s\")") && Has(Sum, "TEXT(\"FeetProbe: %s hem deepest %s\")") && Has(Sum, "TEXT(\"FeetProbe: %s hem drawn deepest %s\")"), "and where its highest, deepest and deepest as drawn were");
		Check(Has(Hdr, "#include \"LGCore/LGHem.h\"") && Has(Hdr, "LGCore::Hem::Probe HemProbe;") && Has(Hdr, "mutable FHemSeen HemSeen[LGCore::Hem::MaxPoints];"), "ALGEnemy keeps the hem's probe and its last reading");
		// (the legs' rule is as it was: the Hollow body is never on it, whatever the hem's measure says)
		Check(Has(Run, "if (Kind == ELGFoeKind::Veyr) return false;"), "lg.BossLegs still leaves the Hollow body out");
		// Bosses.json: who wears this mesh
		const std::string Looks = ReadFile(Ue5 + "/LastGod/Content/Data/Bosses.json");
		size_t N = 0;
		for (size_t At = Looks.find("\"mesh\": \"/Game/Characters/V06/Hollow/SKM_Hollow\""); At != std::string::npos; At = Looks.find("\"mesh\": \"/Game/Characters/V06/Hollow/SKM_Hollow\"", At + 1)) ++N;
		Check(N == 1 && Has(Looks, "\"Veyr\": {\n  \"mesh\": \"/Game/Characters/V06/Hollow/SKM_Hollow\""), "one boss wears SKM_Hollow, Veyr");
	}

	{
		// the stagger clip lifts the front tatter 68.9 cm over a later boss's sole on her flat hall floor
		const Hm::Seen Lift[1] = { { true, 68.9f, 0.f, 1.f } };
		const Hm::Measure L = Hm::Read(Lift, 1, Wz, 18.4f);
		Check(!Hm::Floats(L, Hm::FloatCm(18.4f)) && L.LowCm == 18.4f, "read as the reference pose hangs it, a clip's lift of the cloth on a flat floor is no float");
		const Hm::Seen Ledge[2] = { { true, 21.f, -50.f, 1.f }, { true, 21.f, -44.f, 1.f } };
		const Hm::Measure E = Hm::Read(Ledge, 2, Wz, 21.4f);
		Check(Hm::Floats(E, Hm::FloatCm(21.4f)) && E.LowCm > 65.f && E.LowCm < 65.6f && E.LowBy == 1, "ground 44 cm and more under his sole under every point: the hem is held up (21.4 + 44)");
		const Hm::Seen Half[2] = { { true, 21.f, -50.f, 1.f }, { true, 21.f, 0.f, 1.f } };
		Check(!Hm::Floats(Hm::Read(Half, 2, Wz, 21.4f), Hm::FloatCm(21.4f)), "one point over his own floor: he stands on it, no float");
	}

	{
		// veyrsink a tatter over the snow hill's flank, its top 40 cm over his capsule's foot, the pose's tatter 4 cm
		// over his sole: the sole comes up onto it
		const Hm::Seen Hill[3] = { { true, 4.f, 25.f, 0.95f }, { true, 21.f, 0.f, 1.f }, { true, 30.f, -2.f, 1.f } };
		Check(Near(Hm::LiftCm(Hill, 3, Wz, 0.f), 25.f), "a tatter over a rising flank 25 cm up: the sole up onto it");
		const Hm::Seen Rock[2] = { { true, 4.f, 45.f, 0.95f }, { true, 21.f, 0.f, 1.f } };
		Check(Hm::LiftCm(Rock, 2, Wz, 0.f) == 0.f, "b43: a rock top 45 cm up beside him with a floor under the rest: not his ground, no rise");
		{
			// judged from the capsule's foot, not the moved sole: raised 20 cm by the flank, the rock 45 cm up still is
			// not his ground, so the raise stays 20 and does not climb to the cap
			const Hm::Seen Flank[2] = { { true, 4.f, 45.f - 20.f, 0.95f }, { true, 21.f, 20.f - 20.f, 1.f } };
			const Hm::Seen Flank0[2] = { { true, 4.f, 45.f, 0.95f }, { true, 21.f, 20.f, 1.f } };
			Check(Near(Hm::LiftCm(Flank0, 2, Wz, 0.f), 20.f) && Near(Hm::LiftCm(Flank, 2, Wz, 20.f), 20.f), "the raise does not ratchet: the same ground read before and after the 20 cm raise gives 20 both times");
		}
		const Hm::Seen Down[3] = { { true, 4.f, 28.5f, 0.95f }, { true, 21.f, 13.5f, 1.f }, { true, 30.f, 11.5f, 1.f } };
		Check(Near(Hm::LiftCm(Down, 3, Wz, -13.5f), 15.f), "the same ground read with the body 13.5 cm down (the old snap), its top 28.5 cm over that sole: 15 cm over the capsule's foot");
		const Hm::Seen Flat[2] = { { true, 21.f, 0.f, 1.f }, { true, -40.f, 0.f, 1.f } };
		Check(Hm::LiftCm(Flat, 2, Wz, 0.f) == 0.f, "a flat floor, a clip that swings a tatter under the sole: the body stays on it (the clip's share)");
		const Hm::Seen Rim[3] = { { true, 18.f, -39.f, 1.f }, { true, 10.f, -60.f, 0.97f }, { true, 40.f, -70.f, 0.99f } };
		Check(Near(Hm::LiftCm(Rim, 3, Wz, 0.f), -39.f), "b41: the capsule held up on the embankment's rim, every point over ground 39-70 cm under his sole: the sole down onto the highest of it (39)");
		const Hm::Seen Deep[1] = { { true, 18.f, -200.f, 1.f } };
		Check(Hm::LiftCm(Deep, 1, Wz, 0.f) >= -Hm::LiftMaxCm, "never more than 45 cm down");
		const Hm::Seen None[1] = { { false, 18.f, 0.f, 1.f } };
		Check(Hm::LiftCm(None, 1, Wz, 0.f) == 0.f, "no ground under the hem: the capsule's own height");
		const Hm::Seen Wall[2] = { { true, 10.f, 150.f, 0.1f }, { true, 21.f, 0.f, 1.f } };
		Check(Hm::LiftCm(Wall, 2, Wz, 0.f) <= 0.f, "a rock face beside him is not his ground: no rise up a wall");
		const Hm::Seen Tall[2] = { { true, 0.f, 29.f, 1.f }, { true, 0.f, 80.f, 0.99f } };
		Check(Hm::LiftCm(Tall, 2, Wz, 0.f) <= Hm::LiftMaxCm, "never more than 45 cm up");
	}

	std::printf("hem: %d checks, %d failed\n", GChecks, GFailed);
	return GFailed ? 1 : 0;
}
