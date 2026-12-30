// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// see LGBrickwall.h
#include "LGBrickwall.h"

void FLGBrickwall::Init(const FSoundEffectSubmixInitData& InData)
{
	SampleRate = InData.SampleRate > 0.f ? InData.SampleRate : 48000.f;
	FLGBrickwallSettings S;
	if (ULGBrickwallPreset* P = Cast<ULGBrickwallPreset>(Preset.Get())) S = P->Settings;
	Configure(S);
}

void FLGBrickwall::OnPresetChanged()
{
	GET_EFFECT_SETTINGS(LGBrickwall);
	Configure(Settings);
}

void FLGBrickwall::Configure(const FLGBrickwallSettings& S)
{
	Ceiling = FMath::Pow(10.f, FMath::Min(S.CeilingDb, 0.f) / 20.f);
	ReleaseCoef = 1.f - FMath::Exp(-1.f / (FMath::Max(S.ReleaseMs, 1.f) * 0.001f * SampleRate));
	const int32 NewL = FMath::Clamp(FMath::RoundToInt(S.LookAheadMs * 0.001f * SampleRate), 2, 4096);
	if (NewL != L) { L = NewL; NumCh = 0; }  // buffers rebuilt on the next block
}

void FLGBrickwall::OnProcessAudio(const FSoundEffectSubmixInputData& InData, FSoundEffectSubmixOutputData& OutData)
{
	const float* In = InData.AudioBuffer->GetData();
	float* Out = OutData.AudioBuffer->GetData();
	const int32 C = InData.NumChannels;
	const int32 N = InData.NumFrames;
	if (C <= 0) return;
	if (C != NumCh)
	{
		NumCh = C;
		Delay.Init(0.f, (L - 1) * C); DelayPos = 0;
		MinIdx.Init(0, L + 1); MinVal.Init(1.f, L + 1); MinHead = MinTail = 0;
		Box.Init(1.f, L); BoxPos = 0; BoxSum = L;
		Frame = 0; Gain = 1.f;
	}
	const int32 Q = L + 1;
	for (int32 f = 0; f < N; ++f, ++Frame)
	{
		const float* X = In + f * C;
		float Peak = 0.f;
		for (int32 c = 0; c < C; ++c) Peak = FMath::Max(Peak, FMath::Abs(X[c]));
		const float Need = Peak > Ceiling ? Ceiling / Peak : 1.f;
		// running minimum over the last L frames' needs
		while (MinHead != MinTail && MinVal[(MinTail + Q - 1) % Q] >= Need) MinTail = (MinTail + Q - 1) % Q;
		MinIdx[MinTail] = Frame; MinVal[MinTail] = Need; MinTail = (MinTail + 1) % Q;
		while (MinIdx[MinHead] <= Frame - L) MinHead = (MinHead + 1) % Q;
		const float M = MinVal[MinHead];
		// box average of the minimum over L frames
		BoxSum += M - Box[BoxPos]; Box[BoxPos] = M; BoxPos = (BoxPos + 1) % L;
		const float Avg = FMath::Min(1.f, static_cast<float>(BoxSum / L));
		// falls at once (already ramped by the box), rises at the release rate
		Gain = Avg < Gain ? Avg : Gain + (Avg - Gain) * ReleaseCoef;
		// the frame L-1 behind goes out: every minimum in the box covered it, so Gain is at most what it needs
		float* D = Delay.GetData() + DelayPos * C;
		float* Y = Out + f * C;
		for (int32 c = 0; c < C; ++c)
		{
			const float Old = D[c];
			D[c] = X[c];
			Y[c] = FMath::Clamp(Old * Gain, -Ceiling, Ceiling);
		}
		DelayPos = (DelayPos + 1) % (L - 1);
	}
}
