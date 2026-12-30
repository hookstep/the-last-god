// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// the menus, a UMG widget assembled in code like the HUD (no widget assets). Pages:
//   Main      Continue (the last checkpoint) / New Game / Chapter Select / Settings / Quit
//   Chapters  1.0.31: Book One's three chapters and the Epilogue (LGCore/LGBook.h), then "Book Two · Coming soon" (locked)
//   ChapterParts  the parts of the chapter picked there that the player has reached ("IV · The Stormteeth")
//   Pause     Resume / Move List / Upgrades / Settings / Quit to Main Menu (and "Difficulty: Story", the mode in
//             use; a pick opens Settings on its Difficulty row)
//   MoveList  every move with its input and line, then the Tethers' and the powers' keys
//   Upgrades  what the burned stones have sold, the fragments and segments, the powers woken
//   Settings  graphics quality, subtitles, volume, Key Bindings, Licences
//   Licences  the third-party notices that ship with the game (Content/Data/THIRD_PARTY_NOTICES.txt), in pages
//   Keys      each action and its keyboard key; Enter on one, then the new key (Esc cancels)
//   Controls  1.0.31: Simple / Classic, Hand, Hold time, Guard Hold / Toggle, size, Opacity, Practice language, the
//             layout editor and its reset (Simple), with every button's use in the phone's words
//   NewControls  1.0.31: the one-time card for an existing player: "Use new controls" (preselected) / "Keep classic"
//   Difficulty   1.0.31: Story / Warrior (and Godslayer), asked once at the first New Game
//             (LGCore/LGDifficulty.h); Settings has its row, "Difficulty   < Story 1/3 >"
//   Download  GAP 7: the chapter-pack gate: the download's line, or why it cannot come (offline, no space, failed) with
//             Retry and Back; Back = the page it came from, the title menu, or (at a chapter's end) the title screen
//   Fallen    1.0.35: "YOU FELL" after the death moment: Retry from last checkpoint (default) / Choose checkpoint / Title;
//             Back does nothing here (a choice is needed)
//   FallenCheckpoints  1.0.35: the checkpoints of this chapter the player reached, then Back (to Fallen)
//   GraphicsSetup  1.0.35: Smooth / Balanced / HD / Ultra (LGCore/LGGraphicsPreset.h), on the first launch and once after an
//             update or a reinstall while no choice is saved: nothing preselected, a choice is required
//   HDPrompt  1.0.35: after HD or Ultra: the HD pack's download and size (or why this phone keeps the standard textures)
//   LagCard   1.0.35: sagging frames or a warm phone on a preset above Smooth: offers the next preset down (3 at most)
//   Shop      1.0.52: a cosmetic's row marked (a phone: tapped once) shows it on Arin, three stills down the right of
//             the page (or, in a build without them, its colour and its line); a second tap buys. After the products,
//             "Try <name> in one fight (free)" for the blade last marked (LGCore/LGShop.h, the preview and the try-on)
//   TryOffer  1.0.52: after that fight, at a calm moment or on the title page: "Keep <name>?", Keep it / Not now
//   HDNotice  GAP 7: once, on a capable phone: sharper HD textures are downloading, they apply at the next start
//             (OK / Turn HD off; Settings > HD textures turns them on or off)
// W/S or the arrows move, Enter / Space / E pick, Esc / Backspace go back. The world is paused while it is open, except
// on the title screen, where the village lives behind it (its own camera, the play HUD hidden under every page).
#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "LGCore/LGShop.h"
#include "LGCore/LGRules.h"
#include "LGCore/LGMenuLayout.h"
#include "LGCore/LGSkipHold.h"
#include "LGMenu.generated.h"

class UTextBlock;
class UBorder;
class UImage;
class UCanvasPanel;

UENUM()
enum class ELGMenuPage : uint8 { None, Main, Chapters, Pause, MoveList, Upgrades, Settings, Keys, Licences, Controls, ChapterParts, NewControls, Download, HDNotice, Difficulty, Graphics, BookTwo, Paywall, Shop, Fallen, FallenCheckpoints, GraphicsSetup, HDPrompt, LagCard, NextPart, TryOffer };

UCLASS()
class LASTGOD_API ULGMenuWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void Open(ELGMenuPage Page);
	void Close();
	bool IsOpen() const { return Page != ELGMenuPage::None; }
	// this page holds the game still (every page but the title's): what goes from under it leaves the pause alone
	bool HoldsPause() const { return IsOpen() && !IsBackdrop(); }
	// DONE in the layout editor brings back the Controls page it was opened from, with the pages under it
	void BackFromEditor();
	ELGMenuPage GetPage() const { return Page; }
	// the actions the Keys page can rebind, and their default keyboard keys
	static const TArray<TPair<FName, FString>>& Rebindable();
	// the phone: a tap at Offset from the screen's centre (a row picks it, either half of a setting turns it
	// down or up, anywhere off the list goes back); RowTapPoint is a row's middle, for the touch bot
	void TouchTap(const FVector2D& Offset);
	// (Along is how far across the row, 0..1: past the middle is a setting's right half)
	FVector2D RowTapPoint(int32 Row, float Along = 0.35f) const;
	// QA: what the page shows now (its title, its rows and its text), and the row a bot can tap by its first words
	FString PageText() const;
	// the screen's safe area in the units of a widget drawn at GeomScale (the island, a camera hole, the home bar)
	static LGCore::MenuLayout::FInsets ScreenSafe(const UObject* World, float GeomScale);
	int32 FindRow(const FString& StartsWith) const;
	// the chapter-pack gate (ULGSaveSubsystem::OpenChapter opens it and refreshes it once a second); Block is an
	// LGCore::Tier::EBlock (0 = still coming: Back only)
	void OpenGate(const FString& Map, const FString& Line, int32 Block);
	void UpdateGate(const FString& Line, int32 Block);
	bool IsGateFor(const FString& Map) const { return Page == ELGMenuPage::Download && GateMap == Map; }
	// the closing card in front of a part that is not here (Part, at Checkpoint)
	void OpenPaywallFor(int32 Part, const FString& Checkpoint, bool bChapterEnd);
	// the card at the end of a Book One part (LGCore::Flow, "Next part"): the next part's name, its hook line and a
	// still, Continue (opens NextPart at Checkpoint, already saved) or the title screen. ALGGameMode::OpenNextPartCard
	// decides when
	void OpenNextPart(int32 EndedPart, int32 NextPart, const FString& Checkpoint);
	// the try-on's card over play, "Keep <name>?" (LGShopRuntime opens it at a calm moment after the
	// tried blade's fight); false if a page is already open
	bool OpenTryOffer(const FString& Id);

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual FReply NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	float ShopRefresh = 0.f; // 1.0.34
	LGCore::Shop::EFlow LastFlow = LGCore::Shop::EFlow::Idle; // the warp on Book Two's purchase
	int32 AccountShown = -1; // what the page as drawn says about the account (LGCore::Account::PageKey), -1 on a page that says nothing about it
	virtual FReply NativeOnTouchStarted(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply NativeOnTouchEnded(const FGeometry& Geometry, const FPointerEvent& Event) override;

private:
	void Show();
	void ShowTouchLayout(const TArray<FString>& R);
	void ShowDeathLayout(const TArray<FString>& R, const LGCore::MenuLayout::FLayout& L);
	// the pages centred on a phone (YOU FELL, its chooser, the first-launch Graphics page), and the note under their rows
	bool CentredPage() const;
	FString CentredNote() const;
	void Pick();
	void Back();
	void Step(int32 Dir);
	void Adjust(int32 Dir);
	TArray<FString> Rows() const;
	// the touch layout (48 dp rows, 18 sp text, two columns for a long list; LGCore/LGMenuLayout.h)
	LGCore::MenuLayout::FLayout TouchLayout(int32 N) const;
	bool BodyUnder() const;
	// the menu's own size in Slate units and its Slate scale, from its last paint (before it the viewport's)
	FVector2D LayoutSize = FVector2D::ZeroVector;
	float LayoutScale = 0.f;
	LGCore::MenuLayout::FInsets LayoutSafe; // the island and the home bar the page was laid out for
	// the title screen (the main menu over Chapter I's village, ALGGameMode::IsMenuBackdrop)
	bool IsBackdrop() const;
	void SetPlayHud(bool bShown);
	FString Title() const;
	FString Body() const;
	// the Move List in pages, each move with its illustration (button glyphs with tap / hold marks, drawn in UMG
	// from LGCore::Guides::MoveDiagram); the last page is the context buttons' and the powers' lines
	void ShowMoves();
	int32 MovePageCount() const;
	FString MoveExtras() const;
	int32 MovePage = 0;
	FString GateMap, GateLine;
	int32 GateBlock = 0;
	// (LGCore/LGDifficulty.h): the title page's one-time "Too easy?" row is up for this visit; Settings opened on
	// its Difficulty row (the pause menu's "Difficulty: Story" and that line lead there)
	bool bHarderHintNow = false;
	// the title page's row that turns the subtitles to Hindi (LGCore::OffersHindi), and its foot line once it was picked
	bool ShowsHindiRow() const;
	bool bHindiJustOn = false;
	// the row has stood on the title page of this visit (Close: a game begins past it, so it counts as seen), and the seconds
	// since his tap took it away (LGCore::PicksAfterHindi)
	bool bHindiStood = false;
	float HindiGoneFor = 1000.f;
	void OpenDifficultySetting();
	// the setup page has no row marked until the player touches one (nothing preselected); the HD prompt's kind
	bool bSetupUnpicked = false;
	int32 HDKind = 0;
	// QA: the lag card on demand (-devLagCard), and a hook for the perf subsystem
public:
	// opens the lag card over play (ULGPerfSubsystem, at a calm moment); false if a page is already open
	bool OpenLagCard();
	// the first launch of an install (LGCore::Preset::QuickStart: no preset saved, no save, never asked how to
	// fight) takes the recommended preset and Warrior, answers the "new controls" card and writes the new game's save.
	// True when it did: ALGGameMode::StartPlay then plays the first map as the arrival, with no title backdrop before it
	static bool QuickStartFirstLaunch(UWorld* World);
private:
	UPROPERTY(Transient) TObjectPtr<UCanvasPanel> MovesPanel;

	ELGMenuPage Page = ELGMenuPage::None;
	TArray<ELGMenuPage> Stack;
	TArray<ELGMenuPage> EditorUnder; // the pages under Controls while the layout editor is open
	bool bUnderEditor = false;
	// the Book chapter whose parts ChapterParts lists (1..4)
	int32 BookChapter = 1;
	// the part the open paywall stands in front of (0: Book Two's first) and where it starts; opened at a chapter's end
	int32 PaywallPart = 0;
	FString PaywallCheckpoint;
	bool bPaywallChapterEnd = false;
	// the next-part card's parts and checkpoint, and its still (the texture's key, loaded once per key)
	int32 NextEnded = 0, NextTo = 0;
	FString NextCheckpoint, NextArtFor;
	void PlaceNextArt(float Margin, float Drop, float BodyLeft, float Gap, float MinWrap);
	// the Shop's preview (LGCore::Shop::PreviewOf). ShopPreviewId: the cosmetic the page previews now ("": none:
	// the marked row has none, or this is not the phone layout). ShopArtFor: the id whose stills were last looked for
	// (once per id), bShopArt: they are in this build. ShopTapped: the product row the last tap marked (a tap on it
	// buys). ShopTryFor: the blade the try row names (the last one marked that can be tried)
	FString ShopPreviewId() const;
	bool ShopCardInPreview() const;
	void ResolveShopArt();
	void PlaceShopPreview(const LGCore::MenuLayout::FLayout& L);
	LGCore::Shop::FStrip ShopStrip(const LGCore::MenuLayout::FLayout& L) const;
	FString ShopArtFor, ShopTapped, ShopTryFor;
	bool bShopArt = false;
	double ShopTapAge = 1.0e9; // (seconds of page shown since the last tap on the Shop, a long frame counts 0.1)
	// 1.0.52: the blade the "Keep <name>?" card is about, and that it was put on once bought from the card
	FString TryOfferId;
	bool bTryKept = false;
	int32 Index = 0;
	bool bWaitingKey = false;
	// New Game with a save present asks once more before it erases the save
	LGCore::NewGameGate NewGame;
	// the third-party notices, read once, and the page shown
	mutable TArray<FString> Notices;
	int32 NoticePage = 0;
	const TArray<FString>& NoticePages() const;
	// seconds since the menu last opened (a stale key from the launch picked an item 1.3 s in)
	float OpenAge = 0.f;
	// the fingers that went down on the menu (a tap counts only if it began here: the pause button's finger lifts here)
	TSet<int32> TouchesHere;
	// a page that comes by itself, over a thumb that may still be hammering ATTACK, takes no press in its first moment
	LGCore::SkipHold::FPage Calm;
	bool ComesByItself() const;
	float RowsShown = 1.f;
	void FadeRows();
	bool IsPartEndOffer() const;
	UPROPERTY(Transient) TObjectPtr<UBorder> Panel;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> TitleText;
	// a text per row, the chosen one marked by an ember bar and a warm band (v0.4's "▸" glyph is not in the font and
	// drew as a broken box), and on the title screen a dark band fading off to the right over the village
	UPROPERTY(Transient) TArray<TObjectPtr<UTextBlock>> RowTexts;
	UPROPERTY(Transient) TArray<TObjectPtr<UImage>> RowPlates; // the Graphics page's four buttons, under the mark
	UPROPERTY(Transient) TObjectPtr<UImage> SelBand;
	// the paywall's stills of Book Two and their line (LGCore::Shop::ShowsBookTwoPreview)
	UPROPERTY(Transient) TObjectPtr<UImage> PreviewArt;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> PreviewLine;
	bool bPreviewArt = false;
	UPROPERTY(Transient) TObjectPtr<UImage> NextArt;
	// the Shop's preview: the stills, or the swatch (a band of the product's colour over a darker box of it) with
	// the product's line in it; the product's name over either
	UPROPERTY(Transient) TObjectPtr<UImage> ShopArt;
	UPROPERTY(Transient) TObjectPtr<UImage> ShopSwatch;
	UPROPERTY(Transient) TObjectPtr<UImage> ShopSwatchBack;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> ShopName;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> ShopCardText;
	UPROPERTY(Transient) TObjectPtr<UImage> SelBar;
	UPROPERTY(Transient) TArray<TObjectPtr<UImage>> Fade;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> BodyText;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> HintText;
};
