/*
 * Copyright 2026 rainygirl. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * What the Deskbar indicator and the input method say to each other.
 */
#ifndef KOREANIME_INDICATOR_H
#define KOREANIME_INDICATOR_H


#include <SupportDefs.h>


namespace koreanime {

// The Deskbar item's name, and the name of the input method's looper in
// input_server, which the indicator finds by scripting.
static const char* const kIndicatorName = "koreanime";
static const char* const kMethodLooperName = "koreanime";

// indicator -> method: "indicator" (BMessenger) wants the state from now on
static const uint32 kMsgRegister = 'KoRg';
// method -> indicator: "korean" (bool), "active" (bool), "layout" (int32)
static const uint32 kMsgState = 'KoSt';
// indicator -> method: switch modes
static const uint32 kMsgKorean = 'KoKo';
static const uint32 kMsgEnglish = 'KoEn';
// indicator -> method: switch keyboard layouts
static const uint32 kMsgLayout2 = 'KoL2';
static const uint32 kMsgLayout3 = 'KoL3';

// The keyboard layouts, as "layout" in kMsgState and in the settings file
// (~/config/settings/koreanime/settings, a flattened BMessage).
static const int32 kLayout2Beolsik = 2;		// 두벌식 (KS X 5002)
static const int32 kLayout3Final = 3;		// 세벌식 최종 (3-91)

static const char* const kLayout2Label = "두벌식";
static const char* const kLayout3Label = "세벌식 최종";

}	// namespace koreanime


#endif	// KOREANIME_INDICATOR_H
