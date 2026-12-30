// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// The minimal HUD (the v0.9 style): thin health, stamina and Ash Fury bars bottom-left, the combo count, the objective
// and a prompt top-left, the locked or nearest foe's bar and name above centre, and the move list (Esc) built from the
// moveset DataTable. A UMG widget assembled in code, so it exists before any widget asset does.
// v0.3: health in warm amber and Ash Fury in ember red (both grow with their segments and flash when they change),
// frost-sap in pale blue with its count, the fragment pips (3 make a segment), toasts, and the burned stone's menu.
#pragma once

#include "CoreMinimal.h"
#include "LGCore/LGMandir.h"
#include "LGCore/LGStonePage.h"
#include "Blueprint/UserWidget.h"
#include "GameFramework/HUD.h"
#include "Fonts/SlateFontInfo.h"
#include "LGWaitStory.h"
#include "LGHUD.generated.h"

class UProgressBar;
class UTextBlock;
class UCanvasPanel;
class UBorder;
class UImage;
struct FCompositeFont;

UCLASS()
class LASTGOD_API ULGHudWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void ToggleMoveList();
	bool IsMoveListOpen() const { return bMoveList; }
	// the burned stone's menu
	void OpenMenu();
	void CloseMenu();
	void MenuStep(int32 Dir);
	bool MenuBuy();
	bool IsMenuOpen() const { return bMenu; }
	int32 GetMenuIndex() const { return MenuIndex; }
	// QA (the touch bot): every HUD element at once, with sample text, and the screen rects of what is drawn
	void SetLayoutProbe(bool bOn) { bLayoutProbe = bOn; }
	void CollectRects(TArray<TPair<FString, FSlateRect>>& Out) const;
	void SetMenuIndex(int32 I) { MenuIndex = I; }
	// the phone: which upgrade row a tap at Offset (from the screen's centre) is on (-1: none), whether it is on
	// the panel at all, and a row's middle (for the touch bot); all of them where PlaceMenu drew them
	int32 MenuRowAt(const FVector2D& Offset) const { return MenuAt.RowAt(static_cast<float>(Offset.X), static_cast<float>(Offset.Y)); }
	bool IsInMenuPanel(const FVector2D& Offset) const { return MenuAt.Inside(static_cast<float>(Offset.X), static_cast<float>(Offset.Y)); }
	FVector2D MenuRowTapPoint(int32 Row) const { return FVector2D(-380.f, MenuAt.RowMid(Row)); }
	// the Hindi words of a voiced line (Content/Data/Subtitles_hi.json) into Words and the face to write them in, when the
	// subtitles are in Hindi (lg.SubtitleLang, the device's language) and have this line; else null, and Words as they came
	static TSharedPtr<const FCompositeFont> HindiLine(const UObject* World, const FString& Voice, FString& Words);
	// the same for a text of the screen, by its English words as the game has them (before LGTouch::Words): a goal, a prompt, a
	// notice, a card, a lesson's order at the thumb (LGCore/LGScreenHindi.h; the block "screen" of the same file). Null: write the English
	static TSharedPtr<const FCompositeFont> HindiScreen(const UObject* World, const FString& English, FString& Words);
	// whether the subtitles are in Hindi now: lg.SubtitleLang, the player's choice in Settings, the phone's language
	// (LGCore::SubtitlesHindi). Everything that writes a line asks here
	static bool SubtitlesInHindi(const UObject* World);
	// whether Hindi is offered to this player now (LGCore::OffersHindi, lg.HindiOffer), and his yes: chosen, saved, on at once
	static bool OffersHindi(const UObject* World);
	static void ChooseHindi(const UObject* World);
	static TSharedPtr<const FCompositeFont> HindiFace();

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:
	UProgressBar* MakeBar(UCanvasPanel* Root, FName Name, const FLinearColor& Fill, const FVector2D& Anchor, const FVector2D& Pos, const FVector2D& Size);
	UTextBlock* MakeText(UCanvasPanel* Root, FName Name, int32 Size, const FVector2D& Anchor, const FVector2D& Pos, const FVector2D& Align);
	FString BuildMoveList() const;
	bool OnWaitStory() const; // (LGWaitStory.h): the first play's loading card is on the screen
	bool OnLoadingCard() const; // that one or any other
	UImage* MakeImage(UCanvasPanel* Root, FName Name, const FLinearColor& Color, const FVector2D& Anchor, const FVector2D& Pos, const FVector2D& Size);
	void TickMenu();
	void PlaceMenu();
	LGCore::StonePage::FLayout MenuAt; // where the burned stone's page stands: its drawing and its taps

	UPROPERTY(Transient) TObjectPtr<UProgressBar> HealthBar;
	UPROPERTY(Transient) TObjectPtr<UProgressBar> StaminaBar;
	UPROPERTY(Transient) TObjectPtr<UProgressBar> FuryBar;
	UPROPERTY(Transient) TObjectPtr<UProgressBar> FoeBar;
	// the locked / nearest foe's poise, a thin bar under its health (regular foes, lg.R36Combat)
	UPROPERTY(Transient) TObjectPtr<UProgressBar> PoiseBar;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> FoeName;
	// a boss's own bar, wide at the bottom of the screen, with its name and a frame
	UPROPERTY(Transient) TObjectPtr<UProgressBar> BossBar;
	UPROPERTY(Transient) TObjectPtr<UImage> BossFrame;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> BossName;
	float BossShown = 0.f, BossTrail = 1.f;
	UPROPERTY(Transient) TObjectPtr<UProgressBar> BossTrailBar;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> Objective;
	UPROPERTY(Transient) TObjectPtr<class UImage> ObjectivePlate;
	// where the objective's line stands while a murti is in the picture (never over one): its own place, over USE, or low
	LGCore::Mandir::FLinePlace LineAt;
	FString LineMeasured;
	void PlaceObjective(const FVector2D& Screen, const class ULGMandir* Md, bool bPromptUp, float Dt);
	// ("Backdraft Lash", the ready line and the boss name washed out on snow; toasts read as stacked):
	// a dark plate fitted under each text that sits on the scene, every frame
	UPROPERTY(Transient) TArray<TObjectPtr<class UImage>> BackPlates;
	UPROPERTY(Transient) TArray<TObjectPtr<class UTextBlock>> BackTexts;
	class UImage* BackPlate(class UCanvasPanel* Root, FName Name);
	void Back(class UImage* Plate, class UTextBlock* Text) { BackPlates.Add(Plate); BackTexts.Add(Text); }
	// the off-screen objective arrow (a chevron of two bars in its own panel, turned toward the goal)
	UPROPERTY(Transient) TObjectPtr<class UCanvasPanel> ArrowPanel;
	// ("no waypoint" on the way back to the father): on the screen, a diamond over the goal and how far
	UPROPERTY(Transient) TObjectPtr<class UImage> MarkerDot;
	UPROPERTY(Transient) TObjectPtr<class UTextBlock> MarkerText;
	void TickObjectiveArrow(const class ALGCharacter* Arin, const class ALGGameMode* Mode);
	UPROPERTY(Transient) TObjectPtr<class UImage> PromptPlate;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> Prompt;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> ComboText;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> MoveText;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> MoveList;
	// the cutscene skip key, in the lower letterbox bar
	UPROPERTY(Transient) TObjectPtr<UTextBlock> SkipHint;
	// and the bar its hold fills
	UPROPERTY(Transient) TObjectPtr<UImage> SkipTrack;
	UPROPERTY(Transient) TObjectPtr<UImage> SkipBar;
	void TickSkipHint(const class ALGCharacter* Hero, float Cine);
	// the ember powers' readiness (Q+L / Q+H / Q+F), after the awakening
	UPROPERTY(Transient) TObjectPtr<UTextBlock> PowerText;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> SapText;
	UPROPERTY(Transient) TObjectPtr<UImage> SapIcon;
	UPROPERTY(Transient) TArray<TObjectPtr<UImage>> Pips;
	UPROPERTY(Transient) TArray<TObjectPtr<UTextBlock>> ToastTexts;
	FSlateFontInfo ToastLatinFont; // (a message with a voice is in the Hindi face when the subtitles are)
	// 1.0.52: the screen's other words in Hindi: written into T in the Hindi face when they are there; false: T is in its own face again
	// (Latin keeps it) and the caller writes the English
	bool PutHindi(UTextBlock* T, const FString& English, FSlateFontInfo& Latin) const;
	bool bScreenHindi = false;
	int32 ScreenHindiAsk = 0;
	FSlateFontInfo ObjectiveLatinFont, PromptLatinFont, TitleLatinFont, TitleSubLatinFont;
	// a warm flash at the screen's edge (FIRE, the FURY roar): three stacked strips a side, no texture needed
	UPROPERTY(Transient) TArray<TObjectPtr<UImage>> EdgeStrips;
	void TickEdgeFlash(const class ULGProgressSubsystem* Prog);
public:
	// QA: the strongest edge alpha drawn now (the touch bot and the on-device frames read it)
	float GetEdgeFlashAlpha() const { return EdgeAlphaNow; }
private:
	float EdgeAlphaNow = 0.f;
	UPROPERTY(Transient) TObjectPtr<UBorder> MenuPanel;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> MenuTitle;
	UPROPERTY(Transient) TArray<TObjectPtr<UTextBlock>> MenuRows;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> MenuLine;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> MenuMoves;
	// the burned stone's moves as rows of name + how-to pills (touch words, the pad's glyphs, or the keys), rebuilt only
	// when the picked upgrade, a lock or the controls in hand change
	UPROPERTY(Transient) TObjectPtr<class UCanvasPanel> MenuMovesPanel;
	UPROPERTY(Transient) TArray<TObjectPtr<UTextBlock>> MenuMoveNames;
	FString MenuMovesKey;
	void RebuildMenuMoves(const class ULGProgressSubsystem* P);
public:
	// QA / the gate: the rows the stone menu shows now, as "name | how" (the layout check reads these)
	TArray<FString> MenuMoveLines;
private:
	// the story on screen (ALGChapterDirector): letterbox bars, the line being spoken, the chapter card
	UPROPERTY(Transient) TObjectPtr<UImage> BarTop;
	UPROPERTY(Transient) TObjectPtr<UImage> BarBottom;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> Subtitle;
	// (the stretch): the line's face as made (Latin), and whether it shows a Hindi line now (the Mukta face)
	FSlateFontInfo SubtitleLatinFont;
	bool bSubtitleHindi = false;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> TitleText;
	// a dark band behind the chapter card (it sat low-contrast on bright snow)
	UPROPERTY(Transient) TObjectPtr<UImage> TitlePlate;
	// the card's own art, full screen behind it
	UPROPERTY(Transient) TObjectPtr<UImage> CardArt;
	FString CardArtFor;
	bool bSceneHud = false;
	int32 SceneFrames = 0; // frames of play still without a HUD after a scene
	// round 6: 1 - the camera fade (the defeat's black): the play HUD goes under it
	float HudFade = 1.f;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> TitleSub;
	bool bIntroWords = false; // (a line has been said under the boss's title that is up)
	// 1.0.42: the Warden's finisher: the prompt's word, its line and the window left (a bar that empties; HOLD fills it)
	UPROPERTY(Transient) TObjectPtr<UTextBlock> FinisherWord;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> FinisherLine;
	UPROPERTY(Transient) TObjectPtr<UImage> FinisherBarBack;
	UPROPERTY(Transient) TObjectPtr<UImage> FinisherBar;
	// v2 Drumback: the prompt's coloured pill behind its word, on its target in the world (DODGE green, PULL blue, GUARD amber,
	// HEAVY orange: LGCore::Drumback::ButtonFor)
	UPROPERTY(Transient) TObjectPtr<UImage> DrumbackPill;
	bool bMoveList = false, bMenu = false;
	int32 MenuIndex = 0;
	int32 LastCombo = 0;
	// where the combo readout stands (0 Classic, 1 Simple, 2 Simple left hand), applied when it changes
	float PromptPlace(bool bBossBar, const FVector2D& Canvas);
	void PlaceBoss(const FVector2D& Canvas, bool bPowers);
	float PowersWidest = 0.f;
	FString PromptWords;
	FVector2D PromptCanvas = FVector2D::ZeroVector;
	float PromptAt = -120.f;
	int32 PromptAsk = 0;
	bool bPromptBoss = false;
	int32 ReadoutMode = -1, ReadoutAsk = 0;
	float ReadoutEnds = 170.f, ReadoutAt = 170.f;
	float ComboPop = 0.f;
	bool bLayoutProbe = false;
};

UCLASS()
class LASTGOD_API ALGHUD : public AHUD
{
	GENERATED_BODY()

public:
	void ToggleMoveList();
	ULGHudWidget* GetWidget() const { return Widget; }
	void OpenMenu() { if (Widget) Widget->OpenMenu(); }
	void CloseMenu() { if (Widget) Widget->CloseMenu(); }
	void MenuStep(int32 Dir) { if (Widget) Widget->MenuStep(Dir); }
	bool MenuBuy() { return Widget && Widget->MenuBuy(); }
	// the main / pause / settings menus (LGMenu.h)
	class ULGMenuWidget* GetMenus() const { return Menus; }
	// the phone controls (none off touch)
	class ULGTouchWidget* GetTouch() const { return Touch; }

	// smoothness: true while the loading screen holds the world until the shaders' pipeline states are compiled
	bool IsLoadingGateUp() const { return bGateUp; }
	// how long the loading screen has stood, from the map's first frame (the benchmark's gate_s)
	float GetGateSeconds() const { return GateTime; }
	// (LGWaitStory.h): the first play's loading card, the village and its bell: its picture is on the screen; the
	// narrator has said the raid scene's first line on it
	bool ShowsWaitStory() const { return Story.IsOn(); }
	bool ToldOnCard() const { return Story.Told(); }

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void DrawHUD() override;
	// the bracket on what PULL will take (COMBAT-DEPTH-REPORT 4.6)
	void DrawPullMarker();
	// a drawing Wickeye's lens drawn over everything (Arin's body hid its aim line from the shoulder camera), and
	// an edge arrow toward it when it is off the screen
	void DrawLensCue(const class APlayerController* PC, const class ALGCharacter* Arin);
	// a red chevron at the screen's edge toward a foe winding up off screen (behind or beside the lens)
	void DrawThreatEdges(const APlayerController* PC, const ALGCharacter* Arin);
	// Simple controls: hollow corners on the auto-target's foe, solid on a foe the player tapped (Arin's lock)
	void DrawTargetCorners(const class APlayerController* PC, const class ALGCharacter* Arin);
	// guides: the defeat's tip over the fade to black, the loading screen's tip under its bar (LGCore/LGGuides.h)
	void DrawDeathTip();
	FString LoadingTip;

private:
	// the PSOs this map's components and effects need are compiled in the background after the load (precaching,
	// plus the bundled cache's precompile); drawing before they are done hitches or pops in, so a loading screen stays up
	// over a paused world until both queues are empty for half a second, or GateCap seconds at most
	void TickLoadingGate(float RealDt);
	FLGWaitStory Story;
	bool bGateUp = false, bGatePaused = false;
	float GateTime = 0.f, GateClear = 0.f, GateCap = 25.f, BodiesSoftCap = 6.5f, BodiesAt = 0.f;
	float GateStill = 0.f; // how long nothing has been built and nothing loaded either (LGCore::Flow::CardStill)
	bool bBodiesDressed = false;
	uint32 GatePeak = 1;
	// (LGCore::Flow::CardWaitsFor): the programs this card still waits for, and the most of the recorded list it has seen unbuilt
	uint32 GateLeft();
	uint32 GateListMost = 0;
	// (lg.WarmFury, lg.GateDrawSeconds; LGCore::FXCap::GateDrawDone): on the weakest phones FURY's effects run once
	// behind the card, while the gate waits anyway. Frames of it so far (0: not begun) and its seconds
	int32 GateDrawFrames = 0;
	float GateDrawTime = 0.f;
	void LiftGate(uint32 Pending);
	UPROPERTY(Transient) TObjectPtr<ULGHudWidget> Widget;
	UPROPERTY(Transient) TObjectPtr<class ULGMenuWidget> Menus;
	// the phone controls (LGTouch.h), on a touch device only
	UPROPERTY(Transient) TObjectPtr<class ULGTouchWidget> Touch;
	// the offer of Hindi subtitles in a first play, over the controls and under the menus, until his tap or the first
	// scene's end
	void TickHindiPlate();
	UPROPERTY(Transient) TObjectPtr<class ULGHindiPlate> HindiPlate;
	bool bHindiPlateOver = false, bFirstSceneSeen = false;
};
