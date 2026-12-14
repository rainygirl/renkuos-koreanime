/*
 * Copyright 2026 rainygirl. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * KeyTarget -- the application the end-to-end tests type into: a window
 * with a BTextView (input method aware, as in StyledEdit) that writes its
 * whole text to a file each time the text changes, so that a script can
 * read what was typed without a screenshot.
 *
 *   KeyTarget <file>
 *
 * The file is written empty when the window opens. Plain C++98, for gcc2.
 */

#include <Application.h>
#include <Font.h>
#include <Rect.h>
#include <ScrollView.h>
#include <TextView.h>
#include <Window.h>

#include <stdio.h>
#include <string.h>


static const char* const kSignature = "application/x-vnd.koreanime-keytarget";


class MirrorView : public BTextView {
public:
	MirrorView(BRect frame, const char* path)
		:
		BTextView(frame, "text", frame.OffsetToCopy(B_ORIGIN).InsetByCopy(4, 4),
			B_FOLLOW_ALL, B_WILL_DRAW | B_NAVIGABLE),
		fPath(path)
	{
	}

	void Save()
	{
		// through a temporary file: a reader never sees half of it
		char temporary[1024];
		snprintf(temporary, sizeof(temporary), "%s.new", fPath);
		FILE* file = fopen(temporary, "w");
		if (file == NULL)
			return;
		fwrite(Text(), 1, TextLength(), file);
		fclose(file);
		rename(temporary, fPath);
	}

protected:
	virtual void InsertText(const char* text, int32 length, int32 offset,
		const text_run_array* runs)
	{
		BTextView::InsertText(text, length, offset, runs);
		Save();
	}

	virtual void DeleteText(int32 from, int32 to)
	{
		BTextView::DeleteText(from, to);
		Save();
	}

private:
	const char*	fPath;
};


class TargetWindow : public BWindow {
public:
	TargetWindow(const char* path)
		:
		BWindow(BRect(120, 120, 620, 320), "KeyTarget", B_TITLED_WINDOW,
			B_QUIT_ON_WINDOW_CLOSE)
	{
		BRect frame = Bounds();
		frame.right -= B_V_SCROLL_BAR_WIDTH;
		MirrorView* view = new MirrorView(frame, path);
		BFont font(be_plain_font);
		font.SetSize(20);
		view->SetFontAndColor(&font);
		AddChild(new BScrollView("scroll", view, B_FOLLOW_ALL, 0, false,
			true, B_NO_BORDER));
		view->Save();
		view->MakeFocus(true);
	}
};


class TargetApp : public BApplication {
public:
	TargetApp(const char* path)
		:
		BApplication(kSignature),
		fPath(path)
	{
	}

	virtual void ReadyToRun()
	{
		TargetWindow* window = new TargetWindow(fPath);
		window->Show();
		window->Activate(true);
	}

private:
	const char*	fPath;
};


int
main(int argc, char** argv)
{
	if (argc != 2) {
		fprintf(stderr, "usage: %s <file>\n", argv[0]);
		return 1;
	}
	TargetApp app(argv[1]);
	app.Run();
	return 0;
}
