// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGClipMix.h"

#include "Animation/AnimNodeBase.h"
#include "Animation/AnimSequenceBase.h"
#include "Animation/AnimationPoseData.h"

void FLGClipMix::Add(const UAnimSequenceBase* Clip, float At, float InShare)
{
	if (!Clip || Num >= Max || (Num > 0 && InShare <= 0.001f)) return;
	Seq[Num] = Clip;
	Time[Num] = FMath::Clamp(At, 0.f, Clip->GetPlayLength());
	Share[Num] = FMath::Clamp(InShare, 0.f, 1.f);
	++Num;
}

bool FLGClipMix::Sample(FPoseContext& Output) const
{
	if (Num <= 0 || !Seq[0]) return false;
	FAnimationPoseData Base(Output);
	Seq[0]->GetAnimationPose(Base, FAnimExtractContext(static_cast<double>(Time[0])));
	for (int32 K = 1; K < Num; ++K)
	{
		if (!Seq[K]) continue;
		FPoseContext Over(Output);
		Over.ResetToRefPose();
		FAnimationPoseData Data(Over);
		Seq[K]->GetAnimationPose(Data, FAnimExtractContext(static_cast<double>(Time[K])));
		for (const FCompactPoseBoneIndex I : Output.Pose.ForEachBoneIndex()) Output.Pose[I].BlendWith(Over.Pose[I], Share[K]);
	}
	Output.Pose.NormalizeRotations();
	return true;
}
