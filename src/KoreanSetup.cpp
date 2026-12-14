/*
 * Copyright 2026 rainygirl. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * koreanime-setup -- makes Korean the system language, if it is not.
 *
 * The package runs it once after installation. It changes the preferred
 * language and the formatting conventions (ko, ko_KR) through
 * MutableLocaleRoster, as the Locale preferences do, so that running
 * applications switch to Korean at once. A system that already uses Korean
 * is left exactly as it is, and Korean formatting conventions already
 * chosen (ko, ko_KR, ...) are kept. The time zone is not touched.
 *
 * --english keeps the Korean settings it replaces -- the list of preferred
 * languages and the formatting conventions -- in
 * ~/config/settings/koreanime/previous_locale, and koreanime-setup without
 * options brings them back.
 *
 * --hold-add-ons suspends input_server's add-on monitor thread (the shell's
 * kill takes teams, not threads) and prints input_server's team, for the
 * post-install script: see package/post-install.sh.
 */

#include <Application.h>
#include <FindDirectory.h>
#include <FormattingConventions.h>
#include <Input.h>
#include <Locale.h>
#include <LocaleRoster.h>
#include <Message.h>
#include <MutableLocaleRoster.h>
#include <Path.h>
#include <String.h>

#include <OS.h>

#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

using BPrivate::MutableLocaleRoster;

static const char* kAppSignature = "application/x-vnd.rainygirl-koreanime-setup";
static const char* kPreviousName = "koreanime/previous_locale";


static bool
IsKorean(const char* id)
{
	return id != NULL && strncmp(id, "ko", 2) == 0
		&& (id[2] == '\0' || id[2] == '_' || id[2] == '-');
}


static BString
PreferredLanguage()
{
	BMessage languages;
	BString first;
	if (BLocaleRoster::Default()->GetPreferredLanguages(&languages) == B_OK)
		languages.FindString("language", 0, &first);
	return first;
}


// Every preferred language, first to last, as "language" strings.
static BMessage
PreferredLanguages()
{
	BMessage languages;
	BLocaleRoster::Default()->GetPreferredLanguages(&languages);
	return languages;
}


static BString
Conventions()
{
	BFormattingConventions conventions;
	if (BLocale::Default()->GetFormattingConventions(&conventions) == B_OK)
		return BString(conventions.ID());
	return BString();
}


static status_t
SetLanguages(const BMessage& languages, const char* conventionsID)
{
	status_t status = MutableLocaleRoster::Default()->SetPreferredLanguages(
		&languages);
	if (status != B_OK)
		return status;

	BFormattingConventions conventions(conventionsID);
	return MutableLocaleRoster::Default()->SetDefaultFormattingConventions(
		conventions);
}


static status_t
SetLanguage(const char* language, const char* conventionsID)
{
	BMessage languages;
	status_t status = languages.AddString("language", language);
	if (status != B_OK)
		return status;
	return SetLanguages(languages, conventionsID);
}


// #pragma mark - the settings --english replaced


static bool
PreviousPath(BPath* path)
{
	return find_directory(B_USER_SETTINGS_DIRECTORY, path) == B_OK
		&& path->Append(kPreviousName) == B_OK;
}


/*!	Keeps the current languages and formatting conventions, as lines
	"language <id>" (first to last) and "formatting <id>".
*/
static void
SavePrevious()
{
	BPath path;
	BPath parent;
	if (!PreviousPath(&path) || path.GetParent(&parent) != B_OK)
		return;
	mkdir(parent.Path(), 0755);
	FILE* file = fopen(path.Path(), "w");
	if (file == NULL)
		return;
	fprintf(file, "# koreanime-setup: the language settings before "
		"--english\n");
	BMessage languages = PreferredLanguages();
	BString language;
	for (int32 i = 0; languages.FindString("language", i, &language) == B_OK;
			i++)
		fprintf(file, "language %s\n", language.String());
	fprintf(file, "formatting %s\n", Conventions().String());
	fclose(file);
}


/*!	Reads what SavePrevious() kept. Returns false when there is nothing, or
	when its first language is not Korean.
*/
static bool
LoadPrevious(BMessage* languages, BString* conventions)
{
	BPath path;
	if (!PreviousPath(&path))
		return false;
	FILE* file = fopen(path.Path(), "r");
	if (file == NULL)
		return false;
	char line[256];
	while (fgets(line, sizeof(line), file) != NULL) {
		line[strcspn(line, "\r\n")] = '\0';
		if (strncmp(line, "language ", 9) == 0 && line[9] != '\0')
			languages->AddString("language", line + 9);
		else if (strncmp(line, "formatting ", 11) == 0)
			conventions->SetTo(line + 11);
	}
	fclose(file);
	BString first;
	return languages->FindString("language", 0, &first) == B_OK
		&& IsKorean(first.String());
}


static void
ForgetPrevious()
{
	BPath path;
	if (PreviousPath(&path))
		remove(path.Path());
}


static void
PrintStatus()
{
	printf("language       %s\n", PreferredLanguage().String());
	printf("formatting     %s\n", Conventions().String());

	BMessage languages;
	BString conventions;
	if (LoadPrevious(&languages, &conventions)) {
		BString list;
		BString language;
		for (int32 i = 0;
				languages.FindString("language", i, &language) == B_OK; i++) {
			if (i > 0)
				list << ", ";
			list << language;
		}
		printf("saved          %s / %s (koreanime-setup brings them back)\n",
			list.String(), conventions.String());
	}
}


static const char* const kInputServerPath = "/boot/system/servers/input_server";


/*!	Gets input_server ready to be killed: suspends its "AddOnMonitor"
	thread, which unloads an add-on whose file goes away, and prints its
	team. The pointing devices are stopped first, so input_server closes the
	mouse itself: a team killed while its mouse thread is blocked reading the
	PS/2 mouse can leave the mouse open in the kernel, and the next
	input_server then cannot open it -- the pointer is frozen until a reboot.
*/
static int
HoldAddOns()
{
	team_info team;
	int32 teamCookie = 0;
	while (get_next_team_info(&teamCookie, &team) == B_OK) {
		if (strncmp(team.args, kInputServerPath, strlen(kInputServerPath)) != 0)
			continue;
		thread_info thread;
		int32 threadCookie = 0;
		while (get_next_thread_info(team.team, &threadCookie, &thread) == B_OK) {
			if (strcmp(thread.name, "AddOnMonitor") != 0)
				continue;
			BInputDevice::Stop(B_POINTING_DEVICE);
			if (suspend_thread(thread.thread) != B_OK)
				return 1;
			printf("%" B_PRId32 "\n", team.team);
			return 0;
		}
	}
	return 1;
}


static void
Usage(const char* name)
{
	printf("usage: %s [--status | --english | --hold-add-ons]\n"
		"  (none)      switch the language to Korean unless it already is:\n"
		"              back to the Korean settings --english replaced, or\n"
		"              ko with ko_KR (Korean formatting already chosen is\n"
		"              kept)\n"
		"  --status    show the current settings\n"
		"  --english   switch back to English (en, en_US), keeping the\n"
		"              Korean settings for koreanime-setup to bring back\n"
		"  --hold-add-ons  suspend input_server's add-on monitor, print its\n"
		"              team (used while installing)\n", name);
}


int
main(int argc, char** argv)
{
	bool status = false;
	bool english = false;
	for (int i = 1; i < argc; i++) {
		if (strcmp(argv[i], "--status") == 0)
			status = true;
		else if (strcmp(argv[i], "--english") == 0)
			english = true;
		else if (strcmp(argv[i], "--hold-add-ons") == 0)
			return HoldAddOns();
		else {
			Usage(argv[0]);
			return strcmp(argv[i], "--help") == 0 ? 0 : 1;
		}
	}

	// the roster broadcasts the change from a running BApplication
	status_t result;
	BApplication app(kAppSignature, &result);
	if (result != B_OK) {
		fprintf(stderr, "koreanime-setup: no registrar yet (%s)\n",
			strerror(result));
		return 2;
	}

	if (status) {
		PrintStatus();
		return 0;
	}

	BString conventions = Conventions();
	if (english) {
		// keep Korean settings, not those of a system that was not Korean
		if (IsKorean(PreferredLanguage().String()))
			SavePrevious();
		result = SetLanguage("en", "en_US");
	} else {
		if (IsKorean(PreferredLanguage().String())
			&& IsKorean(conventions.String())) {
			PrintStatus();
			return 0;
		}
		BMessage previous;
		BString previousConventions;
		if (LoadPrevious(&previous, &previousConventions)) {
			if (previousConventions.IsEmpty())
				previousConventions = IsKorean(conventions.String())
					? conventions : BString("ko_KR");
			result = SetLanguages(previous, previousConventions.String());
			if (result == B_OK)
				ForgetPrevious();
		} else {
			result = SetLanguage("ko", IsKorean(conventions.String())
				? conventions.String() : "ko_KR");
		}
	}

	if (result != B_OK) {
		fprintf(stderr, "koreanime-setup: %s\n", strerror(result));
		return 1;
	}
	PrintStatus();
	return 0;
}
