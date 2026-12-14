/*
 * Copyright 2026 rainygirl. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * The Hanja candidate list: a small window under the word being converted.
 * It never takes the focus -- the input method picks with the keys it
 * filters -- and draws one page of the candidates.
 */
#ifndef KOREANIME_HANJA_WINDOW_H
#define KOREANIME_HANJA_WINDOW_H


#include <Window.h>

#include "Hanja.h"


class HanjaView;


class HanjaWindow : public BWindow {
public:
								HanjaWindow();

	// Shows the page of `chooser` from `list`. Locks the window itself.
			void				SetCandidates(const koreanime::HanjaList& list,
									const koreanime::HanjaChooser& chooser);

	// Places the window under the text at `where` (screen coordinates, the
	// top left of the line, `height` high), or above it when there is no
	// room below, and shows it.
			void				ShowAt(BPoint where, float height);
	// Shows it at the bottom of the screen: where the caret is is unknown.
			void				ShowAtBottom();
			void				HideList();

private:
			void				_Place(BPoint topLeft);

			HanjaView*			fView;
};


#endif	// KOREANIME_HANJA_WINDOW_H
