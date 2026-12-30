// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// the words said in the Vishnu mandir (his "Pranam, Prabhu" on the kneel, the sentence after the bow, the most important
// one of Chapter One): as every other subtitle is drawn, large, on its dark plate and in the player's language. They were small
// canvas letters across his head, English for everybody. A widget of its own, because the scene puts the whole HUD out
// (ULGMandir::HideHud) and the ordinary subtitle with it. Made and fed by ULGMandir::ApplyWords; switch lg.TempleWords.
#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Fonts/SlateFontInfo.h"
#include "LGTempleWords.generated.h"

class UBorder;
class UTextBlock;
struct FCompositeFont;

UCLASS()
class LASTGOD_API ULGTempleWords : public UUserWidget
{
	GENERATED_BODY()
public:
	// these words at Alpha 0..1 (0: none, and no plate), at the top or the lower edge of the screen. Face: the Devanagari face
	// for words in Hindi (null: the widget's own)
	void Say(const FString& Words, const TSharedPtr<const FCompositeFont>& Face, float Alpha, bool bTop);
protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
private:
	UPROPERTY(Transient) TObjectPtr<UBorder> Plate;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> Line;
	FSlateFontInfo Latin;
	FString Shown;
};
