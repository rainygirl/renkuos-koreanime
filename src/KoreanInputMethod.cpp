/*
 * Copyright 2026 rainygirl. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * A Korean input method for RenkuOS's input_server: 2-beolsik (두벌식) or
 * 3-beolsik final (세벌식 최종), and Hanja conversion.
 *
 * The method stays active and has two modes of its own, Korean and English;
 * in English mode keys go through untouched. 한/영, a tap of the right Alt
 * key and Shift+Space switch modes. A syllable being composed shows where
 * the text goes, in every application:
 *
 * - Views that take input method events (B_INPUT_METHOD_AWARE: BTextView,
 *   so StyledEdit and text fields, and R Chromium) get an inline
 *   composition -- in R Chromium one that sets KeyboardEvent.isComposing.
 * - Other views (Terminal, ...) would get input_server's composition window
 *   at the bottom of the screen. Instead every event of the composition is
 *   marked be:inline_only, which input_server drops for such views, and
 *   beside it goes a "direct" event whose be:translated key presses -- the
 *   syllable, or a Backspace and the new syllable when it changes -- are
 *   what input_server hands them in its place. Aware views ignore those
 *   events: they carry no be:string.
 *
 * Hanja: the 한자 key or F9 looks up the word typed since the caret last
 * moved (the syllables this method committed, and the one being composed)
 * in data/koreanime/hanja.dic (or hanja.txt). The longest end of it that the dictionary
 * knows is taken back (Backspace) and composed again, and a candidate list
 * opens under it (B_INPUT_METHOD_LOCATION_REQUEST tells where). The keys
 * pick, Enter commits, Esc leaves the word as it was. The Hanja picked for a
 * word comes first the next time: the choices are kept in
 * ~/config/settings/koreanime/hanja_choices, saved by the method's looper a
 * moment after a pick, never on input_server's thread.
 *
 * Plain C++98: on 32-bit x86 input_server is a gcc2 program, and this add-on
 * is built with gcc2 to be loaded by it.
 */

#include <Application.h>
#include <Autolock.h>
#include <Deskbar.h>
#include <Directory.h>
#include <Entry.h>
#include <File.h>
#include <FindDirectory.h>
#include <Path.h>
#include <Input.h>
#include <InputServerMethod.h>
#include <InterfaceDefs.h>
#include <LocaleRoster.h>
#include <Locker.h>
#include <Looper.h>
#include <Menu.h>
#include <MenuItem.h>
#include <Message.h>
#include <MessageFilter.h>
#include <MessageRunner.h>
#include <Messenger.h>
#include <OS.h>
#include <image.h>

#include <stdlib.h>
#include <string.h>

#include "Hangul.h"
#include "Hanja.h"
#include "HanjaWindow.h"
#include "Icons.h"
#include "Indicator.h"


using koreanime::Composer;
using koreanime::HanjaChoices;
using koreanime::HanjaChooser;
using koreanime::HanjaDictionary;
using koreanime::HanjaList;
using koreanime::kMsgKorean;
using koreanime::kMsgEnglish;
using koreanime::kLayout2Beolsik;
using koreanime::kLayout3Final;
using koreanime::kMaxHanjaWord;


// The message input_server's Deskbar menu sends to pick a method; its
// handler, InputServer::HandleSetMethod(), takes the method's cookie.
static const uint32 kSetMethod = 'MRsm';
// The keymap method is always cookie 1; add-on methods count on from 2.
static const int32 kFirstAddOnCookie = 2;
static const int32 kLastCookieToTry = 24;

// input_server's own Deskbar item, a 16x16 bitmap that is not scaled
static const char* const kMethodReplicantName = "MethodReplicant";

static const uint32 kSpaceKey = 0x5e;
static const uint32 kBackspaceKey = 0x1e;
static const uint32 kHangulKey = 0xf0;		// B_HANGUL_KEY on Korean keyboards
static const uint32 kHangulHanjaKey = 0xf1;	// B_HANGUL_HANJA_KEY
static const uint32 kF9Key = 0x0a;			// B_F9_KEY

// The candidate list shows at the bottom of the screen when the view does
// not say where its text is within this time (Terminal, ...).
static const uint32 kMsgHanjaFallback = 'KoHf';
// to the method's looper: the preferred language changed ("korean": bool)
static const uint32 kMsgLanguageChanged = 'KoLc';
// to the method's looper: read the Hanja choices / a choice was made / save
// them now
static const uint32 kMsgLoadChoices = 'KoLh';
static const uint32 kMsgChoiceMade = 'KoCh';
static const uint32 kMsgSaveChoices = 'KoSh';
// how long after a pick the choices are saved: a few picks in a row are
// written once
static const bigtime_t kSaveChoicesDelay = 2000000;

static bool PreferredLanguageIsKorean();
static const bigtime_t kHanjaFallbackDelay = 250000;

// What a window sends input_server when it is activated or its focus view
// changes while it is active (IS_FOCUS_IM_AWARE_VIEW and
// IS_UNFOCUS_IM_AWARE_VIEW of headers/private/input/InputServerTypes.h),
// with the new focus view in "view".
static const uint32 kFocusAwareView = 'Ifim';
static const uint32 kFocusUnawareView = 'Iuim';

static const char* const kSettingsName = "koreanime/settings";
static const char* const kChoicesName = "koreanime/hanja_choices";
// the binary form first, the text one when there is none
static const char* const kHanjaNames[2] = {
	"koreanime/hanja.dic", "koreanime/hanja.txt"
};


class KoreanInputMethod;


// Receives what views send back (B_INPUT_METHOD_STOPPED when they drop the
// composition), the Deskbar menu's choices and the Deskbar indicator.
class MethodLooper : public BLooper {
public:
								MethodLooper(KoreanInputMethod* method);
	virtual						~MethodLooper();

	virtual	void				MessageReceived(BMessage* message);

private:
			KoreanInputMethod*	fMethod;
			BMessageRunner*		fSaveRunner;
};


class KoreanInputMethod : public BInputServerMethod {
public:
								KoreanInputMethod();
	virtual						~KoreanInputMethod();

	virtual	status_t			InitCheck();
	virtual	filter_result		Filter(BMessage* message, BList* outList);
	virtual	status_t			MethodActivated(bool active);

			void				CompositionDropped();
			void				SetKoreanMode(bool korean);
			void				SetLayout(int32 layout);
			void				SetIndicator(const BMessenger& indicator);
			void				LocationReceived(BMessage* message);
			void				HanjaFallback(int32 serial);
			void				FocusChanged(const BMessenger& view);
			void				LanguageChanged(bool korean);
			void				LoadChoices();
			void				SaveChoices();

private:
			void				_DropState();
			void				_CheckFocus();
			void				_WatchFocus();
			void				_UnwatchFocus();
			filter_result		_Filter(BMessage* message, BList* outList);
			void				_ToggleMode(BList* outList);
			void				_UpdateLook();
			void				_Commit(BList* outList);
			void				_AddStarted(BList* outList);
			void				_AddChanged(BList* outList, unsigned syllable,
									bool confirmed);
			void				_AddChangedText(BList* outList,
									const char* text, bool confirmed);
			void				_AddStopped(BList* outList);
			void				_ShowPreedit(BList* outList);
			void				_ShowDirect(BList* outList, unsigned done,
									unsigned preedit);
			void				_AddDirectKey(BList* outList, unsigned syllable);
			void				_AddDirectBytes(BList* outList,
									const char* bytes);
			void				_AddDirectText(BList* outList,
									const char* text);
			void				_AddBackspace(BList* outList);
			BMessage*			_TranslatedKey(BMessage* message,
									unsigned character);
			bool				_IsRightAltTap(BMessage* message);

			void				_Remember(unsigned syllable);
			void				_Forget();
			bool				_StartHanja(BList* outList);
			bool				_FilterHanja(BMessage* message, BList* outList,
									filter_result* result);
			void				_ShowCandidates();
			void				_FinishHanja(BList* outList, bool choose);
			bool				_OpenDictionary();

			void				_LoadSettings();
			void				_SaveSettings();
			void				_NotifyIndicator();

	static	int32				_ActivateThread(void* data);
	static	int32				_SelectThread(void* data);
			void				_SelectSelf();
	static	int32				_DeskbarThread(void* data);

			BLocker				fLock;
			Composer			fComposer;
			MethodLooper*		fLooper;
			BMenu*				fMenu;
			bool				fKorean;
			bool				fComposing;
			bool				fActive;
			bool				fRightAltDown;
			bool				fKeySinceRightAlt;
			bool				fKeyPending;
			// the syllable typed into a view that is not input method aware
			// as plain text, still to be replaced while it is composed
			unsigned			fShown;
			uint32				fLocks;
			int32				fLayout;
			// the syllables this method committed since the caret last
			// moved: the text just before the caret, for Hanja
			unsigned			fRecent[kMaxHanjaWord];
			int32				fRecentCount;
			// Hanja conversion: fWord is composed again while the list is up
			bool				fConverting;
			unsigned			fWord[kMaxHanjaWord];
			int32				fWordCount;
			int32				fHanjaSerial;
			bool				fListPlaced;
			HanjaDictionary		fDictionary;
			HanjaList			fCandidates;
			HanjaChooser		fChooser;
			// the Hanja picked for words; read and saved by fLooper
			HanjaChoices*		fChoices;
			bool				fChoicesChanged;
			HanjaWindow*		fHanjaWindow;
			BMessageRunner*		fFallbackRunner;
			BMessenger			fIndicator;
			// The focus view as input_server was last told (by a filter on
			// its application looper), and the one the method's state --
			// composition, fRecent, a conversion -- belongs to.
			BLocker				fFocusLock;
			BMessenger			fFocusView;
			bool				fFocusKnown;
			BMessenger			fStateView;
			bool				fStateViewValid;
			BMessageFilter*		fFocusFilters[3];
			bool				fWatchingFocus;
			thread_id			fActivateThread;
			thread_id			fSelectThread;
			thread_id			fDeskbarThread;
			volatile bool		fQuitting;
};


extern "C" _EXPORT BInputServerMethod* instantiate_input_method();


BInputServerMethod*
instantiate_input_method()
{
	return new KoreanInputMethod();
}


// #pragma mark - MethodLooper


MethodLooper::MethodLooper(KoreanInputMethod* method)
	:
	BLooper(koreanime::kMethodLooperName),
	fMethod(method),
	fSaveRunner(NULL)
{
}


MethodLooper::~MethodLooper()
{
	delete fSaveRunner;
}


void
MethodLooper::MessageReceived(BMessage* message)
{
	switch (message->what) {
		case B_INPUT_METHOD_EVENT:
		{
			int32 opcode;
			if (message->FindInt32("be:opcode", &opcode) != B_OK)
				break;
			if (opcode == B_INPUT_METHOD_STOPPED)
				fMethod->CompositionDropped();
			else if (opcode == B_INPUT_METHOD_LOCATION_REQUEST)
				fMethod->LocationReceived(message);
			break;
		}
		case kMsgKorean:
			fMethod->SetKoreanMode(true);
			break;
		case kMsgEnglish:
			fMethod->SetKoreanMode(false);
			break;
		case koreanime::kMsgLayout2:
			fMethod->SetLayout(kLayout2Beolsik);
			break;
		case koreanime::kMsgLayout3:
			fMethod->SetLayout(kLayout3Final);
			break;
		case kMsgLanguageChanged:
			fMethod->LanguageChanged(message->GetBool("korean", false));
			break;
		case kMsgLoadChoices:
			fMethod->LoadChoices();
			break;
		case kMsgChoiceMade:
			if (fSaveRunner == NULL) {
				BMessage save(kMsgSaveChoices);
				fSaveRunner = new BMessageRunner(BMessenger(this), &save,
					kSaveChoicesDelay, 1);
			}
			break;
		case kMsgSaveChoices:
			delete fSaveRunner;
			fSaveRunner = NULL;
			fMethod->SaveChoices();
			break;
		case kMsgHanjaFallback:
		{
			int32 serial;
			if (message->FindInt32("serial", &serial) == B_OK)
				fMethod->HanjaFallback(serial);
			break;
		}
		case koreanime::kMsgRegister:
		{
			BMessenger indicator;
			if (message->FindMessenger("indicator", &indicator) == B_OK)
				fMethod->SetIndicator(indicator);
			break;
		}
		default:
			BLooper::MessageReceived(message);
	}
}


// #pragma mark - KoreanInputMethod


KoreanInputMethod::KoreanInputMethod()
	:
	BInputServerMethod("한국어 두벌식", kRomanIcon),
	fLock("koreanime"),
	fLooper(NULL),
	fMenu(NULL),
	fKorean(false),
	fComposing(false),
	fActive(false),
	fRightAltDown(false),
	fKeySinceRightAlt(false),
	fKeyPending(false),
	fShown(0),
	fLocks(0),
	fLayout(kLayout2Beolsik),
	fRecentCount(0),
	fConverting(false),
	fWordCount(0),
	fHanjaSerial(0),
	fListPlaced(false),
	fChoices(new HanjaChoices()),
	fChoicesChanged(false),
	fHanjaWindow(NULL),
	fFallbackRunner(NULL),
	fFocusLock("koreanime focus"),
	fFocusKnown(false),
	fStateViewValid(false),
	fWatchingFocus(false),
	fActivateThread(-1),
	fSelectThread(-1),
	fDeskbarThread(-1),
	fQuitting(false)
{
	fFocusFilters[0] = NULL;
	fFocusFilters[1] = NULL;
	fFocusFilters[2] = NULL;

	_LoadSettings();

	fLooper = new MethodLooper(this);
	fLooper->Run();
	fLooper->PostMessage(kMsgLoadChoices);

	_UpdateLook();

	// Korean input should not need a trip to the Deskbar menu after every
	// boot: make this the active method once input_server has settled.
	fActivateThread = spawn_thread(_ActivateThread, "koreanime activate",
		B_LOW_PRIORITY, this);
	if (fActivateThread >= 0)
		resume_thread(fActivateThread);

	fDeskbarThread = spawn_thread(_DeskbarThread, "koreanime deskbar",
		B_LOW_PRIORITY, this);
	if (fDeskbarThread >= 0)
		resume_thread(fDeskbarThread);
}


KoreanInputMethod::~KoreanInputMethod()
{
	fQuitting = true;
	status_t result;
	if (fActivateThread >= 0)
		wait_for_thread(fActivateThread, &result);
	if (fDeskbarThread >= 0)
		wait_for_thread(fDeskbarThread, &result);
	if (fSelectThread >= 0)
		wait_for_thread(fSelectThread, &result);

	_UnwatchFocus();

	SetMenu(NULL, BMessenger());
	delete fMenu;

	delete fFallbackRunner;
	if (fHanjaWindow != NULL && fHanjaWindow->Lock())
		fHanjaWindow->Quit();

	if (fLooper->Lock())
		fLooper->Quit();

	// a pick not saved yet
	SaveChoices();
	delete fChoices;
}


status_t
KoreanInputMethod::InitCheck()
{
	return fLooper != NULL ? B_OK : B_NO_MEMORY;
}


/*!	input_server has no call for "make me the active method", and the only
	handle on a method is the cookie it gets when it is loaded -- which this
	add-on is never told. Its Deskbar menu selects a method by sending
	'MRsm' with that cookie to input_server, so this does the same for each
	cookie add-on methods can have, until MethodActivated(true) says that it
	was ours.
*/
int32
KoreanInputMethod::_ActivateThread(void* data)
{
	KoreanInputMethod* self = (KoreanInputMethod*)data;

	self->_WatchFocus();

	// input_server loads add-ons before it is ready to switch methods
	for (int32 wait = 0; wait < 30 && !self->fQuitting; wait++)
		snooze(100000);

	// Only for Korean: on a system in another language the method stays in
	// the Deskbar menu and the keymap stays the active method. Choosing
	// Korean in the Locale preferences selects it then (LanguageChanged()).
	if (!self->fQuitting && PreferredLanguageIsKorean())
		self->_SelectSelf();
	return 0;
}


int32
KoreanInputMethod::_SelectThread(void* data)
{
	((KoreanInputMethod*)data)->_SelectSelf();
	return 0;
}


/*!	Makes this the active method the way input_server's Deskbar menu does:
	it takes a method's cookie, and this method's is not known, so the
	add-on cookies are tried in turn until MethodActivated(true) comes.
*/
void
KoreanInputMethod::_SelectSelf()
{
	BMessenger inputServer(be_app);
	for (int32 cookie = kFirstAddOnCookie;
			cookie <= kLastCookieToTry && !fQuitting; cookie++) {
		if (fActive)
			return;	// picked in the Deskbar already
		BMessage message(kSetMethod);
		message.AddInt32("cookie", cookie);
		if (inputServer.SendMessage(&message) != B_OK)
			return;
		for (int32 wait = 0; wait < 5 && !fActive; wait++)
			snooze(100000);
		if (fActive)
			return;
	}

	if (!fActive && !fQuitting) {
		// whatever got activated on the way, go back to the keymap
		BMessage message(kSetMethod);
		message.AddInt32("cookie", 1);
		inputServer.SendMessage(&message);
	}
}


/*!	On the method's looper, after the preferred language changed: Korean
	selects this method at once, another language gives the keyboard back to
	the keymap -- only if this method is the active one, a method the user
	picked is left alone.
*/
void
KoreanInputMethod::LanguageChanged(bool korean)
{
	if (fQuitting)
		return;
	if (korean) {
		if (fActive)
			return;
		if (fSelectThread >= 0) {
			thread_info info;
			if (get_thread_info(fSelectThread, &info) == B_OK)
				return;	// still trying
			status_t result;
			wait_for_thread(fSelectThread, &result);
		}
		fSelectThread = spawn_thread(_SelectThread, "koreanime select",
			B_LOW_PRIORITY, this);
		if (fSelectThread >= 0)
			resume_thread(fSelectThread);
	} else if (fActive) {
		BMessage message(kSetMethod);
		message.AddInt32("cookie", 1);
		BMessenger(be_app).SendMessage(&message);
	}
}


status_t
KoreanInputMethod::MethodActivated(bool active)
{
	BAutolock _(fLock);

	if (!active && fComposing) {
		// Commit what is there; Filter() is not called again until we are
		// active, so this goes through input_server's method queue.
		BList events;
		_Commit(&events);
		for (int32 i = 0; i < events.CountItems(); i++)
			EnqueueMessage((BMessage*)events.ItemAt(i));
	}

	fActive = active;
	fRightAltDown = false;

	if (active)
		_UpdateLook();
	else
		_NotifyIndicator();

	return BInputServerMethod::MethodActivated(active);
}


void
KoreanInputMethod::CompositionDropped()
{
	BAutolock _(fLock);
	_DropState();
}


/*!	Forgets the composition, the text remembered before the caret and a
	conversion, sending nothing: the view they belong to ended them itself
	(B_INPUT_METHOD_STOPPED), or it is not the focus any more. Whatever the
	view shows stays as it is.
*/
void
KoreanInputMethod::_DropState()
{
	fComposer.Reset();
	fComposing = false;
	fShown = 0;
	_Forget();
	if (fConverting) {
		fConverting = false;
		fWordCount = 0;
		if (fHanjaWindow != NULL)
			fHanjaWindow->HideList();
	}
}


static KoreanInputMethod* sFocusMethod = NULL;
static BMessenger sMethodLooper;


static bool
IsKoreanLanguage(const char* id)
{
	return id != NULL && strncmp(id, "ko", 2) == 0
		&& (id[2] == '\0' || id[2] == '_' || id[2] == '-');
}


// The first preferred language, from the settings file: input_server's own
// copy is only read once, at its start.
static bool
PreferredLanguageIsKorean()
{
	BLocaleRoster* roster = BLocaleRoster::Default();
	roster->Refresh();
	BMessage languages;
	const char* first = NULL;
	if (roster->GetPreferredLanguages(&languages) != B_OK
		|| languages.FindString("language", 0, &first) != B_OK)
		return false;
	return IsKoreanLanguage(first);
}


// On input_server's application looper: the roster broadcasts
// B_LOCALE_CHANGED with the new "language" list when the preferred
// languages change (formatting or time zone changes carry none). The
// method's looper does the rest.
static filter_result
locale_filter(BMessage* message, BHandler** /*target*/,
	BMessageFilter* /*filter*/)
{
	const char* first = NULL;
	if (message->FindString("language", 0, &first) == B_OK
		&& sMethodLooper.IsValid()) {
		BMessage changed(kMsgLanguageChanged);
		changed.AddBool("korean", IsKoreanLanguage(first));
		sMethodLooper.SendMessage(&changed);
	}
	return B_DISPATCH_MESSAGE;
}


// On input_server's application looper: a window says which view has the
// focus now. Plain hook, so that libbe can delete the filter by itself.
static filter_result
focus_filter(BMessage* message, BHandler** /*target*/,
	BMessageFilter* /*filter*/)
{
	BMessenger view;
	if (message->FindMessenger("view", &view) != B_OK)
		view = BMessenger();
	KoreanInputMethod* method = sFocusMethod;
	if (method != NULL)
		method->FocusChanged(view);
	return B_DISPATCH_MESSAGE;
}


/*!	Only records the view, under a lock that is never held for longer:
	input_server's looper waits for nothing here. Filter() compares it with
	the view the state belongs to before it handles the next event.
*/
void
KoreanInputMethod::FocusChanged(const BMessenger& view)
{
	BAutolock _(fFocusLock);
	fFocusView = view;
	fFocusKnown = true;
}


/*!	The method's state belongs to the view that had the focus when it was
	made. Events go to the focus, so once that is another view -- another
	window was activated, the window was closed, its application quit or was
	killed -- the state must go: ending a composition or a conversion there
	would put a syllable or a whole word into the wrong text (R Chromium got
	the word of a conversion left open in a window that had been closed, in
	front of what was typed next), and Hanja would take back text that is not
	before the caret. BTextView says so itself on deactivation (STOPPED),
	R Chromium only when its page focus changes.
*/
void
KoreanInputMethod::_CheckFocus()
{
	BMessenger focus;
	bool known;
	{
		BAutolock _(fFocusLock);
		focus = fFocusView;
		known = fFocusKnown;
	}
	if (!known)
		return;

	if (focus != fStateView) {
		_DropState();
		fStateView = focus;
		fStateViewValid = focus.IsValid();
		return;
	}

	// gone without another window taking the focus
	if (fStateViewValid && (fComposing || fConverting || fRecentCount > 0
			|| !fComposer.IsEmpty()) && !fStateView.IsValid()) {
		_DropState();
		fStateViewValid = false;
	}
}


void
KoreanInputMethod::_WatchFocus()
{
	if (be_app == NULL)
		return;
	for (int32 attempt = 0; attempt < 50 && !fQuitting; attempt++) {
		if (be_app->LockWithTimeout(100000) != B_OK)
			continue;
		fFocusFilters[0] = new BMessageFilter(B_ANY_DELIVERY, B_ANY_SOURCE,
			kFocusAwareView, focus_filter);
		fFocusFilters[1] = new BMessageFilter(B_ANY_DELIVERY, B_ANY_SOURCE,
			kFocusUnawareView, focus_filter);
		fFocusFilters[2] = new BMessageFilter(B_ANY_DELIVERY, B_ANY_SOURCE,
			B_LOCALE_CHANGED, locale_filter);
		sFocusMethod = this;
		sMethodLooper = BMessenger(NULL, fLooper);
		for (int32 i = 0; i < 3; i++)
			be_app->AddCommonFilter(fFocusFilters[i]);
		fWatchingFocus = true;
		be_app->Unlock();
		return;
	}
}


void
KoreanInputMethod::_UnwatchFocus()
{
	if (!fWatchingFocus)
		return;
	sFocusMethod = NULL;
	sMethodLooper = BMessenger();
	if (be_app->LockWithTimeout(2000000) != B_OK)
		return;
	for (int32 i = 0; i < 3; i++) {
		be_app->RemoveCommonFilter(fFocusFilters[i]);
		delete fFocusFilters[i];
		fFocusFilters[i] = NULL;
	}
	fWatchingFocus = false;
	be_app->Unlock();
}


void
KoreanInputMethod::SetKoreanMode(bool korean)
{
	BAutolock _(fLock);
	if (fKorean == korean)
		return;

	if (fComposing) {
		BList events;
		_Commit(&events);
		for (int32 i = 0; i < events.CountItems(); i++)
			EnqueueMessage((BMessage*)events.ItemAt(i));
	}
	fKorean = korean;
	_UpdateLook();
}


void
KoreanInputMethod::SetLayout(int32 layout)
{
	BAutolock _(fLock);
	if (layout != kLayout2Beolsik && layout != kLayout3Final)
		return;
	if (fLayout == layout)
		return;

	BList events;
	_Commit(&events);
	for (int32 i = 0; i < events.CountItems(); i++)
		EnqueueMessage((BMessage*)events.ItemAt(i));
	_Forget();
	fLayout = layout;
	_SaveSettings();
	_UpdateLook();
}


static bool
choices_path(BPath* path)
{
	return find_directory(B_USER_SETTINGS_DIRECTORY, path) == B_OK
		&& path->Append(kChoicesName) == B_OK;
}


/*!	Reads the Hanja choices, on the looper: the file is read and parsed
	without the lock, which only guards the swap.
*/
void
KoreanInputMethod::LoadChoices()
{
	BPath path;
	if (!choices_path(&path))
		return;
	HanjaChoices* loaded = new HanjaChoices();
	if (!loaded->Load(path.Path())) {
		delete loaded;
		return;
	}
	BAutolock _(fLock);
	// a pick made before the file was read wins over it
	if (fChoices->Count() == 0) {
		delete fChoices;
		fChoices = loaded;
	} else
		delete loaded;
}


/*!	Writes the Hanja choices when they changed, on the looper (and once more
	when the method goes away): only the copy into text holds the lock.
*/
void
KoreanInputMethod::SaveChoices()
{
	char* text;
	{
		BAutolock _(fLock);
		if (!fChoicesChanged)
			return;
		fChoicesChanged = false;
		text = fChoices->Flatten();
	}
	BPath path;
	BPath parent;
	if (text != NULL && choices_path(&path) && path.GetParent(&parent) == B_OK
		&& create_directory(parent.Path(), 0755) == B_OK)
		HanjaChoices::Write(path.Path(), text);
	free(text);
}


// ~/config/settings/koreanime/settings: "layout" (int32)
void
KoreanInputMethod::_LoadSettings()
{
	BPath path;
	if (find_directory(B_USER_SETTINGS_DIRECTORY, &path) != B_OK
		|| path.Append(kSettingsName) != B_OK)
		return;
	BFile file(path.Path(), B_READ_ONLY);
	BMessage settings;
	if (file.InitCheck() != B_OK || settings.Unflatten(&file) != B_OK)
		return;
	int32 layout;
	if (settings.FindInt32("layout", &layout) == B_OK
		&& (layout == kLayout2Beolsik || layout == kLayout3Final))
		fLayout = layout;
}


void
KoreanInputMethod::_SaveSettings()
{
	BPath path;
	if (find_directory(B_USER_SETTINGS_DIRECTORY, &path) != B_OK
		|| path.Append(kSettingsName) != B_OK)
		return;
	BPath parent;
	if (path.GetParent(&parent) == B_OK)
		create_directory(parent.Path(), 0755);
	BFile file(path.Path(), B_WRITE_ONLY | B_CREATE_FILE | B_ERASE_FILE);
	BMessage settings;
	settings.AddInt32("layout", fLayout);
	if (file.InitCheck() == B_OK)
		settings.Flatten(&file);
}


void
KoreanInputMethod::SetIndicator(const BMessenger& indicator)
{
	BAutolock _(fLock);
	fIndicator = indicator;
	_NotifyIndicator();
}


// Tells the Deskbar indicator the mode; never waits for it.
void
KoreanInputMethod::_NotifyIndicator()
{
	if (!fIndicator.IsValid())
		return;
	BMessage message(koreanime::kMsgState);
	message.AddBool("korean", fKorean);
	message.AddBool("active", fActive);
	message.AddInt32("layout", fLayout);
	fIndicator.SendMessage(&message, (BHandler*)NULL, 0);
}


// The folder `up` levels above the file this add-on was loaded from,
// add-ons/input_server/methods/KoreanIME -- in the system or in
// ~/config/non-packaged alike.
static status_t
add_on_folder(int32 up, BPath* path)
{
	image_info info;
	int32 cookie = 0;
	addr_t self = (addr_t)&add_on_folder;
	while (get_next_image_info(B_CURRENT_TEAM, &cookie, &info) == B_OK) {
		addr_t text = (addr_t)info.text;
		if (self < text || self >= text + info.text_size)
			continue;
		path->SetTo(info.name);
		for (int32 i = 0; i < up; i++) {
			if (path->GetParent(path) != B_OK)
				return B_ERROR;
		}
		return B_OK;
	}
	return B_ERROR;
}


// The indicator add-on: add-ons/koreanime/KoreanIndicator, beside the
// add-ons/input_server/methods folder this add-on was loaded from.
static status_t
indicator_ref(entry_ref* ref)
{
	BPath path;
	if (add_on_folder(3, &path) != B_OK)
		return B_ERROR;
	path.Append("koreanime/KoreanIndicator");
	return get_ref_for_path(path.Path(), ref);
}


/*!	Keeps the Deskbar showing this method's indicator instead of
	input_server's item. input_server puts its item back whenever its list of
	methods changes, and Deskbar may start after input_server or be
	restarted, so this looks again every few seconds.
*/
int32
KoreanInputMethod::_DeskbarThread(void* data)
{
	KoreanInputMethod* self = (KoreanInputMethod*)data;

	entry_ref ref;
	bool haveIndicator = indicator_ref(&ref) == B_OK
		&& BEntry(&ref).Exists();

	int32 wait = 20;
	while (!self->fQuitting) {
		for (int32 i = 0; i < wait && !self->fQuitting; i++)
			snooze(100000);
		wait = 30;
		if (self->fQuitting || !haveIndicator)
			break;

		BDeskbar deskbar;
		if (!deskbar.IsRunning())
			continue;
		if (!deskbar.HasItem(koreanime::kIndicatorName)
			&& deskbar.AddItem(&ref) != B_OK)
			continue;
		if (deskbar.HasItem(kMethodReplicantName))
			deskbar.RemoveItem(kMethodReplicantName);
	}
	return 0;
}


void
KoreanInputMethod::_ToggleMode(BList* outList)
{
	_Commit(outList);
	_Forget();
	fKorean = !fKorean;
	_UpdateLook();
}


void
KoreanInputMethod::_UpdateLook()
{
	SetIcon(fKorean ? kHangulIcon : kRomanIcon);
	_NotifyIndicator();

	BMenu* menu = new BMenu("한국어");
	BMenuItem* korean = new BMenuItem("한글  (한/영, 오른쪽 Alt, Shift+Space)",
		new BMessage(kMsgKorean));
	BMenuItem* english = new BMenuItem("English", new BMessage(kMsgEnglish));
	korean->SetMarked(fKorean);
	english->SetMarked(!fKorean);
	menu->AddItem(korean);
	menu->AddItem(english);
	menu->AddSeparatorItem();
	BMenuItem* layout2 = new BMenuItem(koreanime::kLayout2Label,
		new BMessage(koreanime::kMsgLayout2));
	BMenuItem* layout3 = new BMenuItem(koreanime::kLayout3Label,
		new BMessage(koreanime::kMsgLayout3));
	layout2->SetMarked(fLayout == kLayout2Beolsik);
	layout3->SetMarked(fLayout == kLayout3Final);
	menu->AddItem(layout2);
	menu->AddItem(layout3);

	SetMenu(menu, BMessenger(NULL, fLooper));
	delete fMenu;
	fMenu = menu;
}


void
KoreanInputMethod::_AddStarted(BList* outList)
{
	BMessage* message = new BMessage(B_INPUT_METHOD_EVENT);
	message->AddInt32("be:opcode", B_INPUT_METHOD_STARTED);
	message->AddBool("be:inline_only", true);
	message->AddMessenger("be:reply_to", BMessenger(NULL, fLooper));
	outList->AddItem(message);
	fComposing = true;
}


void
KoreanInputMethod::_AddChanged(BList* outList, unsigned syllable,
	bool confirmed)
{
	char text[5];
	text[0] = '\0';
	if (syllable != 0)
		koreanime::EncodeUTF8(syllable, text);
	_AddChangedText(outList, text, confirmed);
}


void
KoreanInputMethod::_AddChangedText(BList* outList, const char* text,
	bool confirmed)
{
	int32 length = (int32)strlen(text);

	BMessage* message = new BMessage(B_INPUT_METHOD_EVENT);
	message->AddInt32("be:opcode", B_INPUT_METHOD_CHANGED);
	message->AddBool("be:inline_only", true);
	message->AddString("be:string", text);
	message->AddInt32("be:clause_start", 0);
	message->AddInt32("be:clause_end", length);
	message->AddInt32("be:selection", length);
	message->AddInt32("be:selection", length);
	message->AddBool("be:confirmed", confirmed);
	// The first change a key causes says so. R Chromium sends the page a
	// keydown with key "Process" for each of these, and no more: one key can
	// commit a syllable and start the next, and that is still one keydown.
	message->AddBool("koreanime:key", fKeyPending);
	fKeyPending = false;
	outList->AddItem(message);
}


void
KoreanInputMethod::_AddStopped(BList* outList)
{
	BMessage* message = new BMessage(B_INPUT_METHOD_EVENT);
	message->AddInt32("be:opcode", B_INPUT_METHOD_STOPPED);
	message->AddBool("be:inline_only", true);
	outList->AddItem(message);
	fComposing = false;
}


/*!	One key press for a view that is not input method aware: the syllable,
	or Backspace when \a syllable is 0. input_server delivers be:translated
	to such views and drops the rest of the event; aware views get the event
	itself and pass over it, as it has no be:string.
*/
void
KoreanInputMethod::_AddDirectKey(BList* outList, unsigned syllable)
{
	char text[5];
	if (syllable == 0) {
		_AddDirectBytes(outList, NULL);
		return;
	}
	koreanime::EncodeUTF8(syllable, text);
	_AddDirectBytes(outList, text);
}


// As _AddDirectKey(): `bytes` is one character, or NULL for Backspace.
void
KoreanInputMethod::_AddDirectBytes(BList* outList, const char* bytes)
{
	char text[8];
	int32 key = 0;
	int32 rawChar = 0xa;
	if (bytes != NULL) {
		strncpy(text, bytes, sizeof(text) - 1);
		text[sizeof(text) - 1] = '\0';
	} else {
		text[0] = B_BACKSPACE;
		text[1] = '\0';
		key = kBackspaceKey;
		rawChar = B_BACKSPACE;
	}

	BMessage keyDown(B_KEY_DOWN);
	keyDown.AddInt64("when", system_time());
	keyDown.AddInt32("key", key);
	keyDown.AddInt32("modifiers", fLocks);
	for (int32 i = 0; text[i] != '\0'; i++)
		keyDown.AddInt8("byte", (int8)text[i]);
	keyDown.AddString("bytes", text);
	keyDown.AddInt32("raw_char", rawChar);

	BMessage* message = new BMessage(B_INPUT_METHOD_EVENT);
	message->AddInt32("be:opcode", B_INPUT_METHOD_CHANGED);
	message->AddBool("be:inline_only", true);
	message->AddBool("be:confirmed", true);
	message->AddBool("koreanime:direct", true);
	message->AddMessage("be:translated", &keyDown);
	outList->AddItem(message);
}


// `text` for a view that is not input method aware: a key press each
// character.
void
KoreanInputMethod::_AddDirectText(BList* outList, const char* text)
{
	while (*text != '\0') {
		unsigned codePoint;
		int length = koreanime::DecodeUTF8(text, &codePoint);
		if (length == 0)
			break;
		char character[5];
		memcpy(character, text, length);
		character[length] = '\0';
		_AddDirectBytes(outList, character);
		text += length;
	}
}


/*!	A Backspace key press that every view gets, aware or not: Hanja takes
	back committed text with it.
*/
void
KoreanInputMethod::_AddBackspace(BList* outList)
{
	const uint32 kKeyMessages[2] = { B_KEY_DOWN, B_KEY_UP };
	for (int32 i = 0; i < 2; i++) {
		BMessage* message = new BMessage(kKeyMessages[i]);
		message->AddInt64("when", system_time());
		message->AddInt32("key", kBackspaceKey);
		message->AddInt32("modifiers", fLocks);
		message->AddInt8("byte", (int8)B_BACKSPACE);
		message->AddString("bytes", "\b");
		message->AddInt32("raw_char", B_BACKSPACE);
		outList->AddItem(message);
	}
}


// A copy of the key `message` that types `character` instead: 3-beolsik
// moves digits and punctuation.
BMessage*
KoreanInputMethod::_TranslatedKey(BMessage* message, unsigned character)
{
	char text[5];
	koreanime::EncodeUTF8(character, text);

	BMessage* key = new BMessage(*message);
	key->RemoveName("byte");
	key->RemoveName("bytes");
	for (int32 i = 0; text[i] != '\0'; i++)
		key->AddInt8("byte", (int8)text[i]);
	key->AddString("bytes", text);
	return key;
}


/*!	Brings a view that is not input method aware up to date after a key:
	\a done is the syllable the key finished, if any, \a preedit the one now
	being composed. What fShown says is on screen is replaced only if it
	changed.
*/
void
KoreanInputMethod::_ShowDirect(BList* outList, unsigned done, unsigned preedit)
{
	unsigned first = done != 0 ? done : preedit;
	if (fShown != 0 && first == fShown) {
		if (done != 0 && preedit != 0)
			_AddDirectKey(outList, preedit);
	} else {
		if (fShown != 0)
			_AddDirectKey(outList, 0);
		if (done != 0)
			_AddDirectKey(outList, done);
		if (preedit != 0)
			_AddDirectKey(outList, preedit);
	}
	fShown = preedit;
}


// Commits the syllable being composed, if any, and ends the composition.
void
KoreanInputMethod::_Commit(BList* outList)
{
	if (fConverting) {
		// the word being converted stays as it was
		_FinishHanja(outList, false);
		return;
	}
	unsigned syllable = fComposer.Flush();
	// in a view that is not aware, the syllable is already there as text
	fShown = 0;
	if (!fComposing && syllable == 0)
		return;
	if (!fComposing)
		_AddStarted(outList);
	_AddChanged(outList, syllable, true);
	_AddStopped(outList);
}


void
KoreanInputMethod::_ShowPreedit(BList* outList)
{
	unsigned preedit = fComposer.Preedit();
	if (preedit == 0) {
		if (fComposing) {
			// everything was taken back: leave nothing behind
			_AddChanged(outList, 0, true);
			_AddStopped(outList);
		}
		return;
	}
	if (!fComposing)
		_AddStarted(outList);
	_AddChanged(outList, preedit, false);
}


/*!	A press and release of the right Alt key with nothing typed in between
	-- what the 한/영 key is on most Korean laptops. With RenkuOS's default
	PC layout right Alt is the right Command key.
*/
bool
KoreanInputMethod::_IsRightAltTap(BMessage* message)
{
	uint32 modifiers = 0;
	uint32 oldModifiers = 0;
	message->FindInt32("modifiers", (int32*)&modifiers);
	message->FindInt32("be:old_modifiers", (int32*)&oldModifiers);

	const uint32 kRightAlt = B_RIGHT_COMMAND_KEY;
	const uint32 kOthers = B_SHIFT_KEY | B_CONTROL_KEY | B_OPTION_KEY
		| B_LEFT_COMMAND_KEY;

	bool wasDown = (oldModifiers & kRightAlt) != 0;
	bool isDown = (modifiers & kRightAlt) != 0;

	if (!wasDown && isDown) {
		fRightAltDown = (modifiers & kOthers) == 0;
		fKeySinceRightAlt = false;
		return false;
	}
	if (wasDown && !isDown) {
		bool tap = fRightAltDown && !fKeySinceRightAlt
			&& (modifiers & kOthers) == 0;
		fRightAltDown = false;
		return tap;
	}
	if ((modifiers & kOthers) != 0)
		fRightAltDown = false;
	return false;
}


// #pragma mark - Hanja


// Notes a syllable this method committed: it is in the text before the
// caret now. A lone jamo breaks the word.
void
KoreanInputMethod::_Remember(unsigned syllable)
{
	if (syllable == 0)
		return;
	if (!koreanime::IsHangulSyllable(syllable)) {
		_Forget();
		return;
	}
	if (fRecentCount == kMaxHanjaWord) {
		for (int32 i = 1; i < fRecentCount; i++)
			fRecent[i - 1] = fRecent[i];
		fRecentCount--;
	}
	fRecent[fRecentCount++] = syllable;
}


// The caret may have moved, or other text was typed: what is before it is
// not known any more.
void
KoreanInputMethod::_Forget()
{
	fRecentCount = 0;
}


bool
KoreanInputMethod::_OpenDictionary()
{
	if (fDictionary.IsOpen())
		return true;

	// data/koreanime/ beside the add-ons folder this add-on is in, then the
	// system's and the user's data folders
	const directory_which kFolders[2] = {
		B_SYSTEM_DATA_DIRECTORY, B_USER_NONPACKAGED_DATA_DIRECTORY
	};
	for (int32 name = 0; name < 2; name++) {
		BPath path;
		if (add_on_folder(4, &path) == B_OK && path.Append("data") == B_OK
			&& path.Append(kHanjaNames[name]) == B_OK
			&& fDictionary.Open(path.Path()))
			return true;
		for (int32 i = 0; i < 2; i++) {
			if (find_directory(kFolders[i], &path) == B_OK
				&& path.Append(kHanjaNames[name]) == B_OK
				&& fDictionary.Open(path.Path()))
				return true;
		}
	}
	return false;
}


/*!	The 한자 key or F9: looks up the word before the caret -- the syllables
	committed since the caret last moved and the one being composed. When
	the dictionary has something for its end, that end is taken back and
	composed again, and the candidate list opens under it.
*/
bool
KoreanInputMethod::_StartHanja(BList* outList)
{
	if (!fKorean)
		return false;

	unsigned word[kMaxHanjaWord + 1];
	int32 count = 0;
	for (int32 i = 0; i < fRecentCount; i++)
		word[count++] = fRecent[i];
	unsigned preedit = fComposer.Preedit();
	if (preedit != 0) {
		if (!koreanime::IsHangulSyllable(preedit))
			return false;
		word[count++] = preedit;
	}
	if (count == 0 || !_OpenDictionary())
		return false;

	fCandidates.Clear();
	int32 length = koreanime::FindHanja(fDictionary, word, count,
		&fCandidates, fChoices);
	if (length == 0)
		return false;

	int32 committed = length - (preedit != 0 ? 1 : 0);
	// When the word is the syllable being composed, it stays where it is:
	// in the composition of an aware view, typed in another one. Nothing is
	// taken back.
	bool keep = committed == 0 && preedit != 0 && fComposing
		&& fShown == preedit;

	// take the word back: the syllable being composed ...
	if (preedit != 0) {
		fComposer.Reset();
		if (!keep) {
			if (fComposing) {
				_AddChanged(outList, 0, true);
				_AddStopped(outList);
			}
			if (fShown != 0)
				_AddDirectKey(outList, 0);
		}
		fShown = 0;
	}
	// ... and what was committed of it
	for (int32 i = 0; i < committed; i++)
		_AddBackspace(outList);
	fRecentCount -= committed;

	fWordCount = length;
	char text[kMaxHanjaWord * 4 + 1];
	int32 textLength = 0;
	for (int32 i = 0; i < length; i++) {
		fWord[i] = word[count - length + i];
		textLength += koreanime::EncodeUTF8(fWord[i], text + textLength);
	}
	text[textLength] = '\0';

	// aware views compose it again and say where it is ...
	if (!keep)
		_AddStarted(outList);
	_AddChangedText(outList, text, false);
	BMessage* request = new BMessage(B_INPUT_METHOD_EVENT);
	request->AddInt32("be:opcode", B_INPUT_METHOD_LOCATION_REQUEST);
	request->AddBool("be:inline_only", true);
	outList->AddItem(request);
	// ... other views get it typed again
	if (!keep)
		_AddDirectText(outList, text);

	fConverting = true;
	fChooser.SetCount(fCandidates.Count());
	fListPlaced = false;
	fHanjaSerial++;
	_ShowCandidates();

	// Terminal and the like never answer the location request
	delete fFallbackRunner;
	BMessage fallback(kMsgHanjaFallback);
	fallback.AddInt32("serial", fHanjaSerial);
	fFallbackRunner = new BMessageRunner(BMessenger(NULL, fLooper), &fallback,
		kHanjaFallbackDelay, 1);
	return true;
}


void
KoreanInputMethod::_ShowCandidates()
{
	if (fHanjaWindow == NULL)
		fHanjaWindow = new HanjaWindow();
	fHanjaWindow->SetCandidates(fCandidates, fChooser);
}


void
KoreanInputMethod::LocationReceived(BMessage* message)
{
	BAutolock _(fLock);
	BPoint where;
	float height;
	if (!fConverting || fHanjaWindow == NULL
		|| message->FindPoint("be:location_reply", 0, &where) != B_OK
		|| message->FindFloat("be:height_reply", 0, &height) != B_OK)
		return;
	fHanjaWindow->ShowAt(where, height);
	fListPlaced = true;
}


void
KoreanInputMethod::HanjaFallback(int32 serial)
{
	BAutolock _(fLock);
	if (!fConverting || fListPlaced || serial != fHanjaSerial
		|| fHanjaWindow == NULL)
		return;
	fHanjaWindow->ShowAtBottom();
	fListPlaced = true;
}


/*!	Ends the conversion: with the candidate picked when \a choose, else
	with the word as it was.
*/
void
KoreanInputMethod::_FinishHanja(BList* outList, bool choose)
{
	fConverting = false;
	if (fHanjaWindow != NULL)
		fHanjaWindow->HideList();
	delete fFallbackRunner;
	fFallbackRunner = NULL;

	const koreanime::HanjaCandidate* candidate = NULL;
	if (choose && fChooser.Selected() < fCandidates.Count())
		candidate = &fCandidates.ItemAt(fChooser.Selected());

	int32 keep = fWordCount;
	if (candidate != NULL && candidate->length <= fWordCount)
		keep = fWordCount - candidate->length;
	else
		candidate = NULL;

	int32 size = kMaxHanjaWord * 4 + 1;
	if (candidate != NULL)
		size += (int32)strlen(candidate->hanja);
	char* text = (char*)malloc(size);
	if (text == NULL)
		return;
	int32 length = 0;
	for (int32 i = 0; i < keep; i++)
		length += koreanime::EncodeUTF8(fWord[i], text + length);
	text[length] = '\0';
	if (candidate != NULL)
		strcat(text, candidate->hanja);

	// aware views: the composition ends with it
	_AddChangedText(outList, text, true);
	_AddStopped(outList);
	free(text);

	// remember the pick for the word it replaced, and have the looper save
	// it a little later
	if (candidate != NULL) {
		char word[kMaxHanjaWord * 4 + 1];
		int32 wordLength = 0;
		for (int32 i = keep; i < fWordCount; i++)
			wordLength += koreanime::EncodeUTF8(fWord[i], word + wordLength);
		word[wordLength] = '\0';
		fChoices->Remember(word, candidate->hanja);
		fChoicesChanged = true;
		fLooper->PostMessage(kMsgChoiceMade);
	}

	// other views have the word as text: replace its end
	if (candidate != NULL) {
		for (int32 i = 0; i < candidate->length; i++)
			_AddDirectBytes(outList, NULL);
		_AddDirectText(outList, candidate->hanja);
		_Forget();
	} else {
		for (int32 i = 0; i < fWordCount; i++)
			_Remember(fWord[i]);
	}
	fWordCount = 0;
	fCandidates.Clear();
}


/*!	The keys while the candidate list is up. Returns false for those that
	are not the list's: they end the conversion, keeping the word, and are
	then handled as usual.
*/
bool
KoreanInputMethod::_FilterHanja(BMessage* message, BList* outList,
	filter_result* result)
{
	if (message->what != B_KEY_DOWN && message->what != B_UNMAPPED_KEY_DOWN)
		return false;

	int32 key = 0;
	uint32 modifiers = 0;
	const char* bytes = NULL;
	message->FindInt32("key", &key);
	message->FindInt32("modifiers", (int32*)&modifiers);
	if (message->FindString("bytes", &bytes) != B_OK || bytes == NULL)
		bytes = "";

	// shortcuts and Shift+Space (the mode switch) end the conversion
	const uint32 kShortcut = B_COMMAND_KEY | B_CONTROL_KEY | B_OPTION_KEY;
	if ((modifiers & kShortcut) != 0
		|| (key == (int32)kSpaceKey && (modifiers & B_SHIFT_KEY) != 0))
		return false;

	*result = B_SKIP_MESSAGE;
	if (key == (int32)kHangulHanjaKey || key == (int32)kF9Key) {
		fChooser.Next();
		_ShowCandidates();
		return true;
	}

	char c = bytes[1] == '\0' ? bytes[0] : 0;
	switch (c) {
		case B_UP_ARROW:
			fChooser.Previous();
			break;
		case B_DOWN_ARROW:
			fChooser.Next();
			break;
		case B_LEFT_ARROW:
		case B_PAGE_UP:
			fChooser.PreviousPage();
			break;
		case B_RIGHT_ARROW:
		case B_PAGE_DOWN:
			fChooser.NextPage();
			break;
		case B_ENTER:
		case B_SPACE:
			fKeyPending = true;
			_FinishHanja(outList, true);
			*result = B_DISPATCH_MESSAGE;
			return true;
		case B_ESCAPE:
		case B_BACKSPACE:
			fKeyPending = true;
			_FinishHanja(outList, false);
			*result = B_DISPATCH_MESSAGE;
			return true;
		default:
			if (c >= '1' && c <= '9') {
				if (fChooser.SelectOnPage(c - '0')) {
					fKeyPending = true;
					_FinishHanja(outList, true);
					*result = B_DISPATCH_MESSAGE;
				}
				return true;
			}
			// any other key: the word stays, the key goes on
			_FinishHanja(outList, false);
			return false;
	}
	_ShowCandidates();
	return true;
}


filter_result
KoreanInputMethod::Filter(BMessage* message, BList* outList)
{
	BAutolock _(fLock);
	fKeyPending = false;

	_CheckFocus();

	if (fConverting) {
		filter_result result;
		if (_FilterHanja(message, outList, &result))
			return result;
	}

	// What ending a Hanja conversion put in outList must go out, and the
	// message after it if _Filter() lets it go on: outList takes its place.
	int32 before = outList->CountItems();
	filter_result result = _Filter(message, outList);
	if (before > 0) {
		if (result == B_DISPATCH_MESSAGE && outList->CountItems() == before)
			outList->AddItem(new BMessage(*message));
		result = B_DISPATCH_MESSAGE;
	}
	return result;
}


filter_result
KoreanInputMethod::_Filter(BMessage* message, BList* outList)
{
	if (message->what == B_MOUSE_DOWN) {
		// a click may move the caret: what is composed is done
		_Commit(outList);
		_Forget();
		if (outList->CountItems() == 0)
			return B_DISPATCH_MESSAGE;
		outList->AddItem(new BMessage(*message));
		return B_DISPATCH_MESSAGE;
	}

	if (message->what == B_MODIFIERS_CHANGED) {
		if (_IsRightAltTap(message)) {
			// the modifiers change itself still goes on
			_ToggleMode(outList);
			outList->AddItem(new BMessage(*message));
			return B_DISPATCH_MESSAGE;
		}
		return B_DISPATCH_MESSAGE;
	}

	if (message->what != B_KEY_DOWN && message->what != B_UNMAPPED_KEY_DOWN)
		return B_DISPATCH_MESSAGE;

	fKeySinceRightAlt = true;

	int32 key = 0;
	uint32 modifiers = 0;
	message->FindInt32("key", &key);
	message->FindInt32("modifiers", (int32*)&modifiers);
	fLocks = modifiers & (B_CAPS_LOCK | B_NUM_LOCK | B_SCROLL_LOCK);

	// The toggle keys themselves go nowhere, but what _ToggleMode() commits
	// must: input_server drops outList with B_SKIP_MESSAGE, and an aware view
	// (R Chromium, BTextView) would be left composing.
	if (key == (int32)kHangulKey) {
		_ToggleMode(outList);
		return outList->CountItems() > 0 ? B_DISPATCH_MESSAGE : B_SKIP_MESSAGE;
	}
	if (key == (int32)kHangulHanjaKey) {
		fKeyPending = true;
		if (_StartHanja(outList))
			return B_DISPATCH_MESSAGE;
		fKeyPending = false;
		return B_SKIP_MESSAGE;
	}

	const uint32 kShortcut = B_COMMAND_KEY | B_CONTROL_KEY | B_OPTION_KEY;

	if (key == (int32)kSpaceKey && (modifiers & B_SHIFT_KEY) != 0
		&& (modifiers & kShortcut) == 0) {
		_ToggleMode(outList);
		return outList->CountItems() > 0 ? B_DISPATCH_MESSAGE : B_SKIP_MESSAGE;
	}

	if (message->what != B_KEY_DOWN)
		return B_DISPATCH_MESSAGE;

	if (key == (int32)kF9Key && fKorean && (modifiers & kShortcut) == 0) {
		fKeyPending = true;
		if (_StartHanja(outList))
			return B_DISPATCH_MESSAGE;
		// nothing to convert: F9 goes on
		fKeyPending = false;
	}

	if (!fKorean || (modifiers & kShortcut) != 0) {
		// typing in English, or a shortcut: what is composed is done
		_Commit(outList);
		_Forget();
		if (outList->CountItems() == 0)
			return B_DISPATCH_MESSAGE;
		outList->AddItem(new BMessage(*message));
		return B_DISPATCH_MESSAGE;
	}

	bool shift = (modifiers & B_SHIFT_KEY) != 0;
	unsigned jamo = 0;
	unsigned character = 0;
	if (fLayout == kLayout3Final) {
		unsigned value = koreanime::SebeolsikForKey((unsigned)key, shift);
		if (koreanime::IsChoseong(value) || koreanime::IsJungseong(value)
			|| koreanime::IsJongseong(value))
			jamo = value;
		else
			character = value;
	} else
		jamo = koreanime::JamoForKey((unsigned)key, shift);

	if (jamo != 0) {
		fKeyPending = true;
		unsigned done = fLayout == kLayout3Final
			? fComposer.InputJaso(jamo) : fComposer.Input(jamo);
		_Remember(done);
		if (done != 0) {
			if (!fComposing)
				_AddStarted(outList);
			_AddChanged(outList, done, true);
			_AddStopped(outList);
		}
		_ShowPreedit(outList);
		_ShowDirect(outList, done, fComposer.Preedit());
		return outList->CountItems() > 0 ? B_DISPATCH_MESSAGE : B_SKIP_MESSAGE;
	}

	if (character != 0) {
		// 3-beolsik digits and punctuation: end the syllable, type it
		_Commit(outList);
		_Forget();
		outList->AddItem(_TranslatedKey(message, character));
		return B_DISPATCH_MESSAGE;
	}

	const char* bytes = NULL;
	if (message->FindString("bytes", &bytes) == B_OK && bytes != NULL
		&& bytes[0] == B_BACKSPACE && bytes[1] == '\0'
		&& !fComposer.IsEmpty()) {
		fKeyPending = true;
		fComposer.Backspace();
		_ShowPreedit(outList);
		_ShowDirect(outList, 0, fComposer.Preedit());
		return outList->CountItems() > 0 ? B_DISPATCH_MESSAGE : B_SKIP_MESSAGE;
	}

	// anything else -- space, digits, punctuation, Enter, the arrows --
	// ends the syllable and then does what it does
	if (!fComposing && fComposer.IsEmpty()) {
		if (bytes != NULL && bytes[0] == B_BACKSPACE && bytes[1] == '\0') {
			// it takes back the last character committed
			if (fRecentCount > 0)
				fRecentCount--;
		} else
			_Forget();
		return B_DISPATCH_MESSAGE;
	}
	_Commit(outList);
	_Forget();
	outList->AddItem(new BMessage(*message));
	return B_DISPATCH_MESSAGE;
}
