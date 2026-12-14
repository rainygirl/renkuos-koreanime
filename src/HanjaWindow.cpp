/*
 * Copyright 2026 rainygirl. All rights reserved.
 * Distributed under the terms of the MIT License.
 */
#include "HanjaWindow.h"

#include <Font.h>
#include <InterfaceDefs.h>
#include <Screen.h>
#include <View.h>

#include <math.h>
#include <stdio.h>
#include <string.h>


using koreanime::HanjaChooser;
using koreanime::HanjaList;


// Longer than any entry of hanja.txt (54 and 133 bytes).
static const int kHanjaSize = 64;
static const int kMeaningSize = 160;


class HanjaView : public BView {
public:
								HanjaView();

			void				SetPage(const HanjaList& list,
									const HanjaChooser& chooser);
			BRect				PreferredBounds() const;

	virtual	void				Draw(BRect updateRect);

private:
			float				_RowHeight() const;

			BFont				fHanjaFont;
			BFont				fSmallFont;
			char				fHanja[HanjaChooser::kPageSize][kHanjaSize];
			char				fMeaning[HanjaChooser::kPageSize][kMeaningSize];
			int					fRows;
			int					fSelectedRow;
			char				fPosition[32];
};


static void
copy_text(char* to, const char* from, int size)
{
	strncpy(to, from, size - 1);
	to[size - 1] = '\0';
}


HanjaView::HanjaView()
	:
	BView(BRect(0, 0, 10, 10), "hanja", B_FOLLOW_ALL, B_WILL_DRAW),
	fHanjaFont(be_plain_font),
	fSmallFont(be_plain_font),
	fRows(0),
	fSelectedRow(0)
{
	fHanjaFont.SetSize(be_plain_font->Size() * 1.4f);
	fSmallFont.SetSize(be_plain_font->Size() * 0.9f);
	fPosition[0] = '\0';
	SetViewColor(B_TRANSPARENT_COLOR);
}


void
HanjaView::SetPage(const HanjaList& list, const HanjaChooser& chooser)
{
	int start = chooser.PageStart();
	fRows = chooser.PageCount();
	fSelectedRow = chooser.Selected() - start;
	for (int i = 0; i < fRows; i++) {
		copy_text(fHanja[i], list.ItemAt(start + i).hanja, kHanjaSize);
		copy_text(fMeaning[i], list.ItemAt(start + i).meaning, kMeaningSize);
	}
	sprintf(fPosition, "%d/%d", chooser.Selected() + 1, chooser.Count());
	Invalidate();
}


float
HanjaView::_RowHeight() const
{
	font_height height;
	fHanjaFont.GetHeight(&height);
	return ceilf(height.ascent + height.descent + height.leading) + 4;
}


BRect
HanjaView::PreferredBounds() const
{
	float numberWidth = fSmallFont.StringWidth("9 ");
	float width = fSmallFont.StringWidth(fPosition);
	for (int i = 0; i < fRows; i++) {
		float row = numberWidth + fHanjaFont.StringWidth(fHanja[i]);
		if (fMeaning[i][0] != '\0')
			row += 12 + fSmallFont.StringWidth(fMeaning[i]);
		if (row > width)
			width = row;
	}
	font_height small;
	fSmallFont.GetHeight(&small);
	float height = fRows * _RowHeight()
		+ ceilf(small.ascent + small.descent) + 6;
	return BRect(0, 0, ceilf(width) + 16, ceilf(height) + 4);
}


void
HanjaView::Draw(BRect updateRect)
{
	BRect bounds = Bounds();
	rgb_color background = ui_color(B_MENU_BACKGROUND_COLOR);
	rgb_color text = ui_color(B_MENU_ITEM_TEXT_COLOR);
	rgb_color selectedBackground = ui_color(B_MENU_SELECTED_BACKGROUND_COLOR);
	rgb_color selectedText = ui_color(B_MENU_SELECTED_ITEM_TEXT_COLOR);
	rgb_color dim = tint_color(background, B_DARKEN_3_TINT);

	SetHighColor(background);
	FillRect(bounds);
	SetHighColor(tint_color(background, B_DARKEN_2_TINT));
	StrokeRect(bounds);

	font_height hanjaHeight;
	fHanjaFont.GetHeight(&hanjaHeight);
	float rowHeight = _RowHeight();
	float numberWidth = fSmallFont.StringWidth("9 ");

	for (int i = 0; i < fRows; i++) {
		BRect row(bounds.left + 2, 2 + i * rowHeight, bounds.right - 2,
			2 + (i + 1) * rowHeight - 1);
		bool selected = i == fSelectedRow;
		if (selected) {
			SetHighColor(selectedBackground);
			FillRect(row);
		}
		SetLowColor(selected ? selectedBackground : background);
		float baseline = row.top + 2 + ceilf(hanjaHeight.ascent);

		char number[4];
		sprintf(number, "%d", i + 1);
		SetFont(&fSmallFont);
		SetHighColor(selected ? selectedText : dim);
		DrawString(number, BPoint(row.left + 6, baseline));

		SetFont(&fHanjaFont);
		SetHighColor(selected ? selectedText : text);
		float x = row.left + 6 + numberWidth;
		DrawString(fHanja[i], BPoint(x, baseline));

		if (fMeaning[i][0] != '\0') {
			x += fHanjaFont.StringWidth(fHanja[i]) + 12;
			SetFont(&fSmallFont);
			SetHighColor(selected ? selectedText : dim);
			DrawString(fMeaning[i], BPoint(x, baseline));
		}
	}

	font_height small;
	fSmallFont.GetHeight(&small);
	SetFont(&fSmallFont);
	SetLowColor(background);
	SetHighColor(dim);
	float width = fSmallFont.StringWidth(fPosition);
	DrawString(fPosition, BPoint(bounds.right - 8 - width,
		bounds.bottom - 4 - ceilf(small.descent)));
}


// #pragma mark - HanjaWindow


HanjaWindow::HanjaWindow()
	:
	BWindow(BRect(0, 0, 10, 10), "koreanime hanja", B_BORDERED_WINDOW_LOOK,
		B_FLOATING_ALL_WINDOW_FEEL,
		B_NOT_MOVABLE | B_NOT_CLOSABLE | B_NOT_ZOOMABLE | B_NOT_MINIMIZABLE
			| B_NOT_RESIZABLE | B_AVOID_FOCUS | B_NO_WORKSPACE_ACTIVATION
			| B_NOT_ANCHORED_ON_ACTIVATE,
		B_ALL_WORKSPACES)
{
	fView = new HanjaView();
	AddChild(fView);
	// run the looper, hidden
	Hide();
	Show();
}


void
HanjaWindow::SetCandidates(const HanjaList& list, const HanjaChooser& chooser)
{
	if (!Lock())
		return;
	fView->SetPage(list, chooser);
	BRect bounds = fView->PreferredBounds();
	ResizeTo(bounds.Width(), bounds.Height());
	Unlock();
}


void
HanjaWindow::ShowAt(BPoint where, float height)
{
	if (!Lock())
		return;
	BRect screen = BScreen(this).Frame();
	BPoint topLeft(where.x, where.y + height + 2);
	if (topLeft.y + Bounds().Height() > screen.bottom)
		topLeft.y = where.y - Bounds().Height() - 3;
	_Place(topLeft);
	Unlock();
}


void
HanjaWindow::ShowAtBottom()
{
	if (!Lock())
		return;
	BRect screen = BScreen(this).Frame();
	_Place(BPoint((screen.Width() - Bounds().Width()) / 2,
		screen.bottom - Bounds().Height() - screen.Height() / 6));
	Unlock();
}


void
HanjaWindow::HideList()
{
	if (!Lock())
		return;
	if (!IsHidden())
		Hide();
	Unlock();
}


// with the window locked
void
HanjaWindow::_Place(BPoint topLeft)
{
	BRect screen = BScreen(this).Frame();
	if (topLeft.x + Bounds().Width() > screen.right)
		topLeft.x = screen.right - Bounds().Width();
	if (topLeft.x < screen.left)
		topLeft.x = screen.left;
	if (topLeft.y < screen.top)
		topLeft.y = screen.top;
	MoveTo(topLeft);
	if (IsHidden())
		Show();
}
