// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// The QA recorder (shared since round 14 by the music director and the sound layer): a submix's buffers to a
// float WAV on the audio clock's own timeline. Private: only LGMusic.cpp and LGAudio.cpp record.
#pragma once

#include "CoreMinimal.h"
#include "HAL/FileManager.h"
#include "ISubmixBufferListener.h"
#include "Misc/ScopeLock.h"

class FLGAudioTap : public ISubmixBufferListener
{
public:
	FLGAudioTap(const FString& InPath, const FString& InName) : Path(InPath), Name(InName) {}
	virtual ~FLGAudioTap() override { Close(); }

	virtual void OnNewSubmixBuffer(const USoundSubmix*, float* AudioData, int32 NumSamples, int32 NumChannels, const int32 InSampleRate, double AudioClock) override
	{
		if (NumChannels <= 0 || NumSamples <= 0) return;
		FScopeLock Lock(&Section);
		if (Rate == 0) { Rate = InSampleRate; Channels = FMath::Min(NumChannels, 2); Clock0 = AudioClock; }
		const int32 Frames = NumSamples / NumChannels;
		// where this buffer sits on the clock: a gap (a submix that skipped buffers) is filled with silence
		const int64 At = FMath::RoundToInt64((AudioClock - Clock0) * Rate);
		if (At > Queued + Written && At - (Queued + Written) < Rate * 30)
		{
			const int64 Gap = At - (Queued + Written);
			Pending.AddZeroed(Gap * Channels);
			Queued += Gap;
			++Gaps;
		}
		for (int32 F = 0; F < Frames; ++F)
			for (int32 C = 0; C < Channels; ++C) Pending.Add(AudioData[F * NumChannels + FMath::Min(C, NumChannels - 1)]);
		Queued += Frames;
	}
	virtual bool IsRenderingAudio() const override { return true; }
	virtual const FString& GetListenerName() const override { return Name; }

	// game thread: the queued samples to the file
	void Drain()
	{
		TArray<float> Out;
		{
			FScopeLock Lock(&Section);
			if (Pending.Num() == 0) return;
			Out = MoveTemp(Pending);
			Pending.Reset();
			Written += Queued;
			Queued = 0;
		}
		if (!File)
		{
#if !UE_BUILD_SHIPPING // store builds carry no test writers (Tools/shipping_strip_gate.py)
			File = IFileManager::Get().CreateFileWriter(*Path);
#endif
			if (!File) return;
			WriteHeader(0);
		}
		File->Serialize(Out.GetData(), Out.Num() * sizeof(float));
		if (++Drains % 64 == 0) { File->Flush(); }
	}
	void Close()
	{
		Drain();
		if (!File) return;
		const int64 Bytes = File->Tell() - 44;
		File->Seek(0);
		WriteHeader(static_cast<uint32>(FMath::Min<int64>(Bytes, 0xFFFFFFF0ll)));
		File->Close();
		delete File;
		File = nullptr;
	}
	double GetClock0() const { return Clock0; }
	int32 GetRate() const { return Rate; }
	int32 GetGaps() const { return Gaps; }
	int64 GetFrames() const { return Written + Queued; }

private:
	void WriteHeader(uint32 DataBytes)
	{
		auto U32 = [this](uint32 V) { File->Serialize(&V, 4); };
		auto U16 = [this](uint16 V) { File->Serialize(&V, 2); };
		const int32 Ch = Channels > 0 ? Channels : 2, R = Rate > 0 ? Rate : 48000;
		File->Serialize((void*)"RIFF", 4); U32(36 + DataBytes); File->Serialize((void*)"WAVE", 4);
		File->Serialize((void*)"fmt ", 4); U32(16); U16(3); U16(static_cast<uint16>(Ch)); U32(R); U32(R * Ch * 4); U16(static_cast<uint16>(Ch * 4)); U16(32);
		File->Serialize((void*)"data", 4); U32(DataBytes);
	}
	FString Path, Name;
	FCriticalSection Section;
	TArray<float> Pending;
	int64 Queued = 0, Written = 0;
	int32 Rate = 0, Channels = 2, Gaps = 0, Drains = 0;
	double Clock0 = 0.0;
	FArchive* File = nullptr;
};

