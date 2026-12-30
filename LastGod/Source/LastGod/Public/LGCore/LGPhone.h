// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// the phone build's rules, engine-free so Tests/run-tests.sh checks them without the engine (LGTouch,
// LGCharacter, LGCameraRig, LGComboComponent and LGTutorial call these; they hold no copy of their own):
//   TouchButtons      the five-button layout (and the optional JUMP and pause), its geometry at a size and scale
//   LookGesture       a camera-side finger: a drag, a flick up (jump), a sideways flick while locked (switch), a tap
//   NextLock          which foe a sideways flick moves the lock to
//   GroundLift        the ground guard: how far Arin is buried and whether to lift him
//   PhoneHit          hit-stop, shake and buzz for a blow on a phone
//   ShakeScale        Settings > Camera shake: the scale every shake and kick goes through, and its cap
//   AutoFrameTurn     the lens's turn toward the nearest foe in a fight
//   Lesson            the opening's practice: which lesson comes next
#pragma once

#include <string>
#include <vector>

namespace LGCore
{
	struct TouchButton { std::string Action, Label; float AnchorX, AnchorY, OffsetX, OffsetY, Diameter; bool bOptional; bool bHammer = false; };
	// (bOptional: JUMP, a player's choice in Settings, and HAMMER. bHammer, 1.0.50: HAMMER is drawn from the day the
	// Warden's hammer is Arin's) in UI units (the screen is 1080 tall), anchored to a screen corner
	const std::vector<TouchButton>& TouchButtons();
	// the centre of a button on a screen of W x H units at a size scale (0.8 .. 1.4; pause keeps its size)
	void TouchCentre(const TouchButton& B, float W, float H, float Scale, float& X, float& Y);
	float TouchDiameter(const TouchButton& B, float Scale);
	// the closest two rims of the buttons shown (pause and the optional ones left out), in UI units
	float TouchMinGap(float W, float H, float Scale);
	// the button a finger at (X, Y) presses: the nearest by its own size, up to a quarter past its rim; -1 none
	int TouchHit(float X, float Y, float W, float H, float Scale, bool bWithOptional);
	// HAMMER came to layouts players had already moved: its centre on this screen with its rim TouchClear or more from
	// every disc in Others (as they stand now) and from the screen's edges and bottom band. Its own place when that is clear,
	// else the nearest one that is (the nearest with the widest gap when none is); false = it is not at its own place
	struct TouchDisc { float X, Y, D; };
	constexpr float TouchClear = 40.f;
	bool TouchSpare(const TouchButton& B, float W, float H, float Scale, const std::vector<TouchDisc>& Others, float& X, float& Y);

	// the phone's safe edges (pixels: the iPhone's island, its home bar), kept true. The engine reads them when it starts,
	// before iOS has laid the window out in landscape, and next only after a turn: until the player turned the phone the
	// right-hand buttons stood without the island's margin. So the window is asked again (Ask: ten times a second for the first
	// fifteen seconds, then once a second) and Tell says when the engine has to read them anew
	struct SafeEdges { float L = 0.f, T = 0.f, R = 0.f, B = 0.f; };
	struct SafeKeeper
	{
		static constexpr double Early = 15.0, Soon = 0.1, Late = 1.0;
		static constexpr float SlackPx = 1.5f;
		static constexpr int MaxTold = 5; // for one answer: an engine that will not take it (its own console override) is let be
		bool Ask(double Now);
		// Phone: the window's edges now; Engine: those the screen is laid out by. An engine that has none takes them at once;
		// one that has some only when the phone says the same twice (in the middle of a turn it still says the old ones)
		bool Tell(const SafeEdges& Phone, const SafeEdges& Engine);
	private:
		double Born = -1.0, Next = 0.0;
		SafeEdges Last;
		bool bAny = false;
		int Told = 0;
	};

	// the phone's name for E in a line (lower case): "USE" when the line asks to use a thing in reach (knock, enter, light
	// the, put the, touch, speak, burned stone, open, read), else "PULL" (every hook, swing, drag, tear and boss window)
	std::string PhoneButtonForE(const std::string& LowerLine);
	// a keyboard line in the phone's words (LGTouch::Words; UTF-8): "(E)" names the E button (PhoneButtonForE, or
	// PullWord for a PULL when it is set: "HOOK"), "(F)" FIRE, "(Q)" hold DODGE, "· E" / "· F" / "hold E" at a line's
	// end the same. A button named twice is named once
	std::string PhoneWords(const std::string& Line, const std::string& PullWord = std::string());

	// a phone's line in the layout in use (LGTouch::Words, after PhoneWords). The game's lines were written for one of the
	// two: Simple has no HEAVY disc (its heavy is ATTACK held: the hammer's card and lesson, the war-beast's ride), Classic no
	// ATTACK, and its Ember Cyclone is LIGHT held, not FIRE (the tips). A line that names no such button comes back as it is
	std::string LayoutWords(const std::string& Line, bool bSimple);
	// a move's input ("L L H", "hold L", an upgrade's "Hold L") in the layout's button names: LGCore::Guides::SimpleInput or
	// PhoneInput, whichever way its first word is written ("Hold L" read "Hold ATTACK": that is the heavy, not the Cyclone)
	std::string LayoutInput(const std::string& Input, bool bSimple);

	// the button the war-beast's yard asks for: the held guard's hurl (HEAVY; ATTACK on Simple) and the timber's swing
	// (LIGHT on Classic; ATTACK on Simple and, as it always read, on a keyboard or a pad)
	const char* YardButton(bool bHurl, bool bPhone, bool bSimple);

	enum class ELookGesture { Drag, Jump, Switch };
	// a camera-side finger AgeSeconds after it went down, moved (Dx, Dy) from where it went down (y grows downward)
	ELookGesture LookGesture(double AgeSeconds, float Dx, float Dy, bool bLocked);
	// a finger lifted: a tap when short and still
	bool IsTap(double AgeSeconds, float Travel);
	// two taps make a double tap within 0.35 s and 140 units
	bool IsDoubleTap(double GapSeconds, float Distance);

	// the foe offsets (degrees off the view's middle, + right) and the locked one's: the index the lock moves to for a
	// flick that way (Dir < 0 left, > 0 right); the nearest turn that way, wrapping round; -1 when there is none
	int NextLock(const std::vector<float>& Offsets, float Current, float Dir);

	// the ground guard: an upward surface found between Arin's head and his feet; lift him when it lies more than 35 cm
	// over his feet for more than 0.12 s
	constexpr float BuriedMinCm = 35.f, BuriedSeconds = 0.12f;
	bool ShouldLift(float FeetZ, float SurfaceZ, float SunkSeconds);
	// a fall with no ground under him: back to his last ground after 2.5 s
	constexpr float LostSeconds = 2.5f;

	struct HitFeel { float HitStop; float Trauma; int BuzzMs; float BuzzStrength; };
	// a blow of Weight (0.3 light, 0.6 heavy, 1+ finisher) whose move asks for HitStop seconds, on a phone
	HitFeel PhoneHit(float HitStop, float Weight, bool bKill);

	// Settings > Camera shake (0 .. 1, default 0.35): every shake, kick and punch is multiplied by this; trauma never
	// passes 0.6
	constexpr float ShakeDefault = 0.35f, TraumaCap = 0.6f;
	float ShakeScale(float Setting);

	// the turn (degrees this frame) toward a foe Off degrees off the view's middle; none inside 35 degrees or within
	// 1.5 s of a turn by hand; eased with a 0.5 s half-life
	float AutoFrameTurn(float Off, double SinceManual, float Dt);
	// the play camera's pitch (degrees, negative looks down) kept between 25 down and 5 down (at 40 down a 20:9 phone's
	// narrow vertical view shows no horizon and reads as top-down) 1.0.38 (the camera turned left and right only): the
	// thumb's drag also looks up and down, between 35 down and 25 up (the clamp below); a view left outside the old
	// comfortable band [RestPitchMin, RestPitchMax] eases back into it PitchRecenterAfter seconds after the last drag
	// 1.0.49 up to 40 now. At 25 the lens on its arm stood at his heels and the camera guard pitched the view back
	// down; the look-up lens (LGFreeLook.h LookUp) comes down behind him instead, so the drag shows the sky. Looking up
	// never reads as top-down, a boss fight keeps its own band and the recenter still brings the view back to the rest
	// band 2.5 s after the drag
	constexpr float PitchMin = -35.f, PitchMax = 40.f;
	constexpr float RestPitchMin = -20.f, RestPitchMax = -5.f;
	constexpr double PitchRecenterAfter = 2.5, PitchRecenterHalfLife = 0.6;
	float ClampViewPitch(float Pitch);
	// degrees to add to the control pitch this frame: 0 inside the rest band or within PitchRecenterAfter s of a drag
	float PitchRecenter(float Pitch, double SinceManual, float Dt);
	// (the later bosses still read top-down at -25 with the lens pulled back on 20:9): in a
	// boss fight the view looks at most 15 degrees down and the lens stands at most 7 m from Arin
	constexpr float BossPitchMin = -15.f, BossPitchMax = -5.f, BossLensMax = 700.f;
	float ClampBossViewPitch(float Pitch);
	// (phone 168: Mardun's head above the frame with Arin within 4 m): a giant's own framing (the camera guard's)
	// looks up at him; its view is held to this band instead of the boss band's flat -15..-5
	constexpr float GiantPitchMin = -15.f, GiantPitchMax = 25.f;
	float ClampGiantViewPitch(float Pitch);
	// and a scene's camera never looks down more than 45 degrees (a man lying in the snow seen from straight above read
	// as a frame turned on its side) nor up more than 35
	constexpr float ScenePitchMin = -45.f, ScenePitchMax = 35.f;
	float ClampScenePitch(float Pitch);

	// a speaker's eyes a third of the way down a scene's
	// letterboxed frame. ScreenY is where the eyes project now (-1 bottom .. 1 top), TanHalfV the tangent of half the
	// vertical view; the result is how many degrees to tilt the view down (0 when the eyes are already high enough)
	constexpr float HeadroomEyes = 0.30f, HeadroomMaxTilt = 14.f;
	float HeadroomTilt(float ScreenY, float TanHalfV);

	// where the HUD's three toast lines stand (UI units from the top, top-centre). On a phone a line spoken in play
	// stands at the top centre too (SubtitleTopY, as tall as its wrapped text): a second or third line of it reached the
	// first toast's row (the lantern line's start: a progress toast drawn over Saska's words). The toasts then start under
	// the line's plate, never higher than their usual row. SubtitleHeight: 0 when no line is shown at the top
	constexpr float ToastYPhone = 176.f, ToastYDesktop = 150.f, ToastStepPhone = 56.f, ToastStepDesktop = 40.f;
	constexpr float SubtitleTopY = 84.f, PlateMarginY = 8.f, ToastGapUnderLine = 8.f;
	// ("the narration is hard to follow"; a 14-year-old reads it on a phone): the spoken line's size and
	// outline. 24 on a phone was 2.2% of a 1080-line screen, about 1.5 mm on a 6.5-inch phone; 30 is the size the phone
	// games we measure against print theirs at. The outline had been thinned to 1 for every line; 3 on a phone,
	// 2 on a monitor, and the words full white on a darker plate.
	constexpr int SubtitleSizePhone = 30, SubtitleSizeDesktop = 22, SubtitleOutlinePhone = 3, SubtitleOutlineDesktop = 2;
	constexpr float SubtitlePlateAlpha = 0.80f;
	// Chapter I's subtitles in Hindi (Content/Data/Subtitles_hi.json, in
	// the Mukta face the darshan line already ships). Setting is lg.SubtitleLang: "hi" on, "en" off, anything else
	// ("auto", the default) follows the device's language ("hi", "hi-IN", "hi_IN"; not "hil", not "en-IN")
	constexpr const char* SubtitlesHindiFile = "Data/Subtitles_hi.json";
	// the player's own choice stands before the device (ULGSettingsSave::SubtitleLanguage). Most phones in India are
	// set to English, so hardly anybody there ever saw the Hindi
	enum class ESubtitleChoice : int { NotYet = 0, English = 1, Hindi = 2 };
	bool SubtitlesHindi(const std::string& Setting, int Choice, const std::string& DeviceLanguage);
	// Settings' row, "Subtitles   < English >", "< Hindi >", "< Off >", and what a step of it leaves: English, Hindi, Off and
	// round again, the left half the other way. Turning them off keeps the choice of language (0: still none)
	struct FSubtitles { bool bOn = true; int Choice = 0; };
	std::string SubtitlesRow(bool bOn, bool bHindi);
	FSubtitles SubtitlesNext(bool bOn, bool bHindi, int Choice, int Dir);
	// the region a language tag or a locale names, in capitals: "en-IN", "pa_IN", "en-Latn-IN", "en_IN.UTF-8" -> "IN"; none -> ""
	std::string RegionOf(const std::string& Tag);
	// a phone in India: its language or its locale says so, or its clock stands 330 minutes before UTC (an English (US) phone
	// in Mumbai). Sri Lanka keeps the same hour: a phone that names it is not in India
	constexpr int IndiaClockMinutes = 330;
	bool InIndia(const std::string& Language, const std::string& Locale, int MinutesBeforeUtc);
	// Hindi offered, once and never in the way: nothing chosen yet, not passed by on the title page before (bSeen), subtitles on and not in Hindi already, on a phone in India.
	// Switch is lg.HindiOffer: 1 this rule, 2 whatever the device and wherever it is, 0 never
	bool OffersHindi(int Switch, bool bPhone, int Choice, bool bSeen, bool bSubtitles, bool bHindiNow, const std::string& Language, const std::string& Locale, int MinutesBeforeUtc);
	// its words, on the title page's row and on the plate of a first play (the same on two lines), in the Mukta face
	constexpr const char* HindiOfferRow = "\xE0\xA4\xB9\xE0\xA4\xBF\xE0\xA4\xA8\xE0\xA5\x8D\xE0\xA4\xA6\xE0\xA5\x80 \xE0\xA4\xB8\xE0\xA4\xAC\xE0\xA4\x9F\xE0\xA4\xBE\xE0\xA4\x87\xE0\xA4\x9F\xE0\xA4\xB2  \xC2\xB7  Hindi subtitles";
	constexpr const char* HindiPlateOffer = "\xE0\xA4\xB9\xE0\xA4\xBF\xE0\xA4\xA8\xE0\xA5\x8D\xE0\xA4\xA6\xE0\xA5\x80 \xE0\xA4\xB8\xE0\xA4\xAC\xE0\xA4\x9F\xE0\xA4\xBE\xE0\xA4\x87\xE0\xA4\x9F\xE0\xA4\xB2\nHindi subtitles";
	constexpr const char* HindiPlateOn = "\xE0\xA4\xB9\xE0\xA4\xBF\xE0\xA4\xA8\xE0\xA5\x8D\xE0\xA4\xA6\xE0\xA5\x80 \xE0\xA4\x9A\xE0\xA4\xBE\xE0\xA4\xB2\xE0\xA5\x82\nHindi subtitles on";
	constexpr const char* HindiOnNote = "Hindi subtitles are on  \xC2\xB7  Settings > Subtitles changes them";
	constexpr float HindiPlateOnSeconds = 2.f;
	// the title page's row goes with his tap and the next one moves up under the finger: no row is picked for this long after
	constexpr float HindiRowGoneCalm = 0.4f;
	inline bool PicksAfterHindi(float SinceGone) { return SinceGone >= HindiRowGoneCalm; }
	// the fingers on the plate: a yes is one that went down on it, never left it and is lifted there
	struct FPlateFingers
	{
		std::vector<int> On;
		void Down(int Id) { Left(Id); On.push_back(Id); }
		bool Left(int Id)
		{
			for (std::size_t I = 0; I < On.size(); ++I) if (On[I] == Id) { On.erase(On.begin() + static_cast<std::ptrdiff_t>(I)); return true; }
			return false;
		}
		bool Up(int Id) { return Left(Id); }
	};
	// the line as drawn: "<speaker>:  <words>", or the words alone for the narrator (no speaker)
	std::string SubtitleLine(const std::string& Speaker, const std::string& Words);
	// a spoken line on a message ("Ketta: \xE2\x80\x9CIs the door shut?\xE2\x80\x9D", the lanterns of part 2's dawn) in Hindi: its speaker, the
	// line put together again, and how far the rows under it move down (that face's line is taller than a message's row)
	inline std::string ToastSpeaker(const std::string& Text)
	{
		const std::size_t At = Text.find(": \xE2\x80\x9C");
		return At == std::string::npos ? std::string() : Text.substr(0, At);
	}
	inline std::string ToastSpoken(const std::string& Speaker, const std::string& Words)
	{
		return (Speaker.empty() ? std::string() : Speaker + ": ") + "\xE2\x80\x9C" + Words + "\xE2\x80\x9D";
	}
	inline float ToastTaller(bool bPhone, float TextHeight)
	{
		const float Over = TextHeight + 2.f * PlateMarginY - (bPhone ? ToastStepPhone : ToastStepDesktop);
		return Over > 0.f ? Over : 0.f;
	}
	// a notice said again while it stands: it stays as bright as it is and lasts as long as a new one, never shorter than it had
	inline void ToastRenewed(float& Left, float& Total, float Seconds)
	{
		const float More = Seconds > Left ? Seconds - Left : 0.f;
		Left += More;
		Total += More;
	}
	// what a spoken line may push away (part 12): FURY's rule, said at every FURY, and a shield seen to break anyway
	inline bool ToastYields(const std::string& Text) { return Text.compare(0, 5, "FURY:") == 0 || Text == "The shield splits"; }
	inline float ToastY(bool bPhone, int Row, float SubtitleHeight)
	{
		float Base = bPhone ? ToastYPhone : ToastYDesktop;
		if (bPhone && SubtitleHeight > 0.f)
		{
			// (the line's plate ends PlateMarginY under its text; the toast's plate starts PlateMarginY above its own)
			const float Under = SubtitleTopY + SubtitleHeight + PlateMarginY + ToastGapUnderLine + PlateMarginY;
			if (Under > Base) Base = Under;
		}
		return Base + static_cast<float>(Row) * (bPhone ? ToastStepPhone : ToastStepDesktop);
	}

	// scenery right in front of the
	// lens that the camera hides while it is that near: a post's footprint (under 1.6 m across) or a low thin rail; not a
	// floor (a surface facing up) and nothing over 4.5 m (a wall's logs, a cabin)
	bool IsNearLensOccluder(float ExtentX, float ExtentY, float ExtentZ, float SphereRadius, float HitNormalZ);

	enum class ELesson { None, Walk, Wait, Combo, Pull, Dodge, Done };
	struct LessonState { int ComboCount = 0; int PullsLanded = 0, PullsAt = 0; int Slips = 0, SlipsAt = 0; int Rolls = 0, RollsAt = 0; bool bSlowed = false; int FoesAlive = 1; float Time = 0.f; };
	// the lesson after this frame
	ELesson NextLesson(ELesson L, const LessonState& S);
	// (a practice must never hold a player): each moves on by itself after this many seconds
	float LessonTimeout(ELesson L);
}
