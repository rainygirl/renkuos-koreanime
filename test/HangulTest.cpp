/*
 * Copyright 2026 rainygirl. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * Types key sequences into the composer the way the input method does and
 * checks the text that results, and looks up Hanja. Builds with any C++
 * compiler:
 *   c++ -Isrc -o hangul_test test/HangulTest.cpp src/Hangul.cpp src/Hanja.cpp
 *   ./hangul_test
 * Run from the repository root, the Hanja tests also use data/hanja.txt.
 */
#include "Hangul.h"
#include "Hanja.h"

#include <stdlib.h>

#include <stdio.h>
#include <string.h>

using namespace koreanime;


// QWERTY letters to RenkuOS key codes; '<' is Backspace.
static unsigned
KeyFor(char c, bool* shift)
{
	static const char* kRows[3] = { "qwertyuiop", "asdfghjkl", "zxcvbnm" };
	static const unsigned kStart[3] = { 0x27, 0x3c, 0x4c };
	*shift = c >= 'A' && c <= 'Z';
	if (*shift)
		c = c - 'A' + 'a';
	for (int row = 0; row < 3; row++) {
		const char* at = strchr(kRows[row], c);
		if (at != NULL)
			return kStart[row] + (unsigned)(at - kRows[row]);
	}
	return 0;
}


static void
Append(char* text, unsigned codePoint)
{
	if (codePoint == 0)
		return;
	char buffer[5];
	EncodeUTF8(codePoint, buffer);
	strcat(text, buffer);
}


// What the user sees: committed text followed by the preedit.
static void
Type(const char* keys, char* text)
{
	Composer composer;
	text[0] = '\0';
	for (const char* k = keys; *k != '\0'; k++) {
		if (*k == '<') {
			if (!composer.Backspace()) {
				// the method passes Backspace on: delete a committed char
				size_t length = strlen(text);
				while (length > 0 && (text[length - 1] & 0xC0) == 0x80)
					length--;
				if (length > 0)
					text[length - 1] = '\0';
			}
			continue;
		}
		if (*k == ' ') {
			Append(text, composer.Flush());
			strcat(text, " ");
			continue;
		}
		bool shift;
		unsigned key = KeyFor(*k, &shift);
		Append(text, composer.Input(JamoForKey(key, shift)));
	}
	Append(text, composer.Preedit());
}


static int sFailures = 0;


static void
Expect(const char* keys, const char* expected)
{
	char text[256];
	Type(keys, text);
	if (strcmp(text, expected) != 0) {
		printf("FAIL  %-16s -> %s (expected %s)\n", keys, text, expected);
		sFailures++;
	} else
		printf("ok    %-16s -> %s\n", keys, text);
}


// The US keyboard on RenkuOS key codes, for 3-beolsik, which uses every
// key: plain and shifted characters of each key in turn.
static unsigned
KeyForChar(char c, bool* shift)
{
	static const struct { unsigned start; const char* plain; const char* shifted; }
		kRows[4] = {
		{ 0x11, "`1234567890-=", "~!@#$%^&*()_+" },
		{ 0x27, "qwertyuiop[]\\", "QWERTYUIOP{}|" },
		{ 0x3c, "asdfghjkl;'", "ASDFGHJKL:\"" },
		{ 0x4c, "zxcvbnm,./", "ZXCVBNM<>?" }
	};
	for (int row = 0; row < 4; row++) {
		const char* at = strchr(kRows[row].plain, c);
		*shift = false;
		if (at == NULL) {
			at = strchr(kRows[row].shifted, c);
			*shift = true;
		}
		if (at != NULL) {
			const char* base = *shift ? kRows[row].shifted : kRows[row].plain;
			return kRows[row].start + (unsigned)(at - base);
		}
	}
	*shift = false;
	return 0;
}


// As Type(), with the 3-beolsik layout; a key that gives another character
// commits and types it, as the input method does.
static void
TypeSebeolsik(const char* keys, char* text)
{
	Composer composer;
	text[0] = '\0';
	for (const char* k = keys; *k != '\0'; k++) {
		if (*k == '<') {
			if (!composer.Backspace()) {
				size_t length = strlen(text);
				while (length > 0 && (text[length - 1] & 0xC0) == 0x80)
					length--;
				if (length > 0)
					text[length - 1] = '\0';
			}
			continue;
		}
		if (*k == ' ') {
			Append(text, composer.Flush());
			strcat(text, " ");
			continue;
		}
		bool shift;
		unsigned key = KeyForChar(*k, &shift);
		unsigned value = SebeolsikForKey(key, shift);
		if (value == 0)
			value = (unsigned char)*k;
		if (IsChoseong(value) || IsJungseong(value) || IsJongseong(value))
			Append(text, composer.InputJaso(value));
		else {
			Append(text, composer.Flush());
			Append(text, value);
		}
	}
	Append(text, composer.Preedit());
}


static void
Expect3(const char* keys, const char* expected)
{
	char text[256];
	TypeSebeolsik(keys, text);
	if (strcmp(text, expected) != 0) {
		printf("FAIL  3 %-14s -> %s (expected %s)\n", keys, text, expected);
		sFailures++;
	} else
		printf("ok    3 %-14s -> %s\n", keys, text);
}


static void
Check(bool condition, const char* what)
{
	if (!condition) {
		printf("FAIL  %s\n", what);
		sFailures++;
	} else
		printf("ok    %s\n", what);
}


// Every candidate of `list`, as "hanja/length hanja/length ...".
static void
Describe(const HanjaList& list, char* text, size_t size)
{
	text[0] = '\0';
	for (int i = 0; i < list.Count(); i++) {
		char item[128];
		snprintf(item, sizeof(item), "%s%s/%d", i > 0 ? " " : "",
			list.ItemAt(i).hanja, list.ItemAt(i).length);
		if (strlen(text) + strlen(item) + 1 < size)
			strcat(text, item);
	}
}


static void
ExpectHanja(const HanjaDictionary& dictionary, const char* word,
	const char* expected, int expectedLongest)
{
	unsigned syllables[16];
	int count = 0;
	for (const char* at = word; *at != '\0' && count < 16; count++) {
		int length = DecodeUTF8(at, &syllables[count]);
		if (length == 0)
			break;
		at += length;
	}
	HanjaList list;
	int longest = FindHanja(dictionary, syllables, count, &list);
	char text[1024];
	Describe(list, text, sizeof(text));
	if (strcmp(text, expected) != 0 || longest != expectedLongest) {
		printf("FAIL  hanja %s -> %s, %d (expected %s, %d)\n", word, text,
			longest, expected, expectedLongest);
		sFailures++;
	} else
		printf("ok    hanja %s -> %s\n", word, text);
}


// The lookups of the small test dictionary, text or binary.
static void
TestDictionary(const char* path, bool binary)
{
	HanjaDictionary dictionary;
	Check(dictionary.Open(path) && dictionary.IsBinary() == binary,
		binary ? "hanja: open the binary test dictionary"
			: "hanja: open the test dictionary");

	HanjaList list;
	Check(dictionary.Lookup("가", 1, &list) == 2
		&& strcmp(list.ItemAt(0).hanja, "可") == 0
		&& strcmp(list.ItemAt(0).meaning, "옳을 가") == 0
		&& strcmp(list.ItemAt(1).hanja, "家") == 0,
		"hanja: lookup 가, in file order, with meanings");
	list.Clear();
	Check(dictionary.Lookup("가가", 2, &list) == 1
		&& list.ItemAt(0).meaning[0] == '\0', "hanja: lookup 가가, no meaning");
	list.Clear();
	Check(dictionary.Lookup("나", 1, &list) == 0, "hanja: no 나");
	Check(dictionary.Lookup("한국어", 3, &list) == 1, "hanja: lookup 한국어");
	list.Clear();
	Check(dictionary.Lookup("힣", 1, &list) == 1, "hanja: the last line");
	list.Clear();
	Check(dictionary.Lookup("ㄱ", 1, &list) == 0, "hanja: before the first");

	ExpectHanja(dictionary, "한국", "韓國/2 寒菊/2 國/1 局/1", 2);
	ExpectHanja(dictionary, "대한민국", "民國/2 國/1 局/1", 2);
	ExpectHanja(dictionary, "한국어", "韓國語/3", 3);
	ExpectHanja(dictionary, "어", "", 0);
	ExpectHanja(dictionary, "한", "韓/1 漢/1", 1);
	dictionary.Close();

}


// Looks up keys of the text file `path` in both dictionaries -- one in
// kCompareStride, from the first, and the last, so that it stays quick on a
// slow machine -- and checks that they give the same candidates, and that
// keys just beside them (one byte more or less) give the same too.
static const int kCompareStride = 101;

static void
CompareDictionaries(const HanjaDictionary& text, const HanjaDictionary& binary,
	const char* path)
{
	FILE* file = fopen(path, "r");
	if (file == NULL)
		return;
	char line[512];
	char previous[512] = "";
	char last[512] = "";
	int keys = 0;
	int compared = 0;
	int differences = 0;
	bool atEnd = false;
	while (!atEnd) {
		if (fgets(line, sizeof(line), file) == NULL) {
			// the last key, when the stride passed it
			atEnd = true;
			if (last[0] == '\0')
				break;
			strcpy(line, last);
		} else {
			char* colon = strchr(line, ':');
			if (line[0] == '#' || colon == NULL)
				continue;
			*colon = '\0';
			if (strcmp(line, previous) == 0)
				continue;
			strcpy(previous, line);
			if (keys++ % kCompareStride != 0) {
				strcpy(last, line);
				continue;
			}
			last[0] = '\0';
		}
		compared++;
		char probes[3][512];
		strcpy(probes[0], line);
		snprintf(probes[1], sizeof(probes[1]), "%s!", line);
		strcpy(probes[2], line);
		probes[2][strlen(line) - 1] = '\0';
		for (int p = 0; p < 3; p++) {
			HanjaList a;
			HanjaList b;
			int countA = text.Lookup(probes[p], 1, &a);
			int countB = binary.Lookup(probes[p], 1, &b);
			bool same = countA == countB;
			for (int i = 0; same && i < a.Count(); i++) {
				same = strcmp(a.ItemAt(i).hanja, b.ItemAt(i).hanja) == 0
					&& strcmp(a.ItemAt(i).meaning, b.ItemAt(i).meaning) == 0;
			}
			if (!same && differences++ < 5)
				printf("      differs: %s (%d, %d)\n", probes[p], countA,
					countB);
		}
	}
	fclose(file);
	char what[128];
	snprintf(what, sizeof(what), "hanja.dic: the same as hanja.txt for %d "
		"of its %d keys and beside them", compared, keys);
	Check(keys > 200000 && compared > keys / kCompareStride
		&& differences == 0, what);
}


static void
TestHanja()
{
	// a dictionary in the file's format, keys in byte order
	const char* directory = getenv("TMPDIR");
	char path[512];
	snprintf(path, sizeof(path), "%s/koreanime-hanja-test.txt",
		directory != NULL ? directory : "/tmp");
	FILE* file = fopen(path, "w");
	if (file == NULL) {
		printf("FAIL  cannot write %s\n", path);
		sFailures++;
		return;
	}
	fputs("# a license\n#\n\n"
		"가:可:옳을 가\n"
		"가:家:집 가\n"
		"가가:呵呵:\n"
		"국:國:나라 국\n"
		"국:局:판 국\n"
		"민:民:백성 민\n"
		"민국:民國:\n"
		"한:韓:나라 한\n"
		"한:漢:한수 한\n"
		"한국:韓國:대한민국\n"
		"한국:寒菊:\n"
		"한국어:韓國語:\n"
		"힣:X\n", file);
	fclose(file);

	// the same lookups in the text file and in its binary form
	char binaryPath[512];
	snprintf(binaryPath, sizeof(binaryPath), "%s/koreanime-hanja-test.dic",
		directory != NULL ? directory : "/tmp");
	Check(CompileHanja(path, binaryPath), "hanja: compile the test dictionary");
	TestDictionary(path, false);
	TestDictionary(binaryPath, true);
	remove(path);
	remove(binaryPath);

	// a broken binary file is not opened
	FILE* broken = fopen(binaryPath, "wb");
	if (broken != NULL) {
		// a header that claims more keys than the file has
		static const unsigned char kHeader[24] = { 'K', 'o', 'H', 'j',
			1, 0, 0, 0, 0xff, 0xff, 0xff, 0x7f, 24, 0, 0, 0, 24, 0, 0, 0,
			0, 0, 0, 0 };
		fwrite(kHeader, 1, sizeof(kHeader), broken);
		fclose(broken);
		HanjaDictionary dictionary;
		Check(!dictionary.Open(binaryPath),
			"hanja: a broken binary file is refused");
		remove(binaryPath);
	}

	HanjaChooser chooser;
	chooser.SetCount(20);
	Check(chooser.Selected() == 0 && chooser.PageStart() == 0
		&& chooser.PageCount() == 9, "chooser: first page");
	chooser.NextPage();
	chooser.NextPage();
	Check(chooser.Selected() == 18 && chooser.PageCount() == 2,
		"chooser: last page has 2");
	Check(!chooser.SelectOnPage(3) && chooser.SelectOnPage(2)
		&& chooser.Selected() == 19, "chooser: number keys on the page");
	chooser.Next();
	Check(chooser.Selected() == 0, "chooser: Down wraps to the first");
	chooser.Previous();
	Check(chooser.Selected() == 19, "chooser: Up wraps to the last");
	chooser.NextPage();
	Check(chooser.Selected() == 0, "chooser: next page wraps");
	chooser.PreviousPage();
	Check(chooser.Selected() == 18, "chooser: previous page wraps");

	// the real dictionary, when run from the repository root
	HanjaDictionary real;
	if (!real.Open("data/hanja.txt")) {
		printf("skip  data/hanja.txt not found\n");
		return;
	}
	HanjaList list;
	Check(real.Lookup("가", 1, &list) > 100
		&& strcmp(list.ItemAt(0).hanja, "可") == 0,
		"data/hanja.txt: 가 has 可 first, over 100 in all");
	list.Clear();
	bool found = false;
	real.Lookup("한국", 2, &list);
	for (int i = 0; i < list.Count(); i++) {
		if (strcmp(list.ItemAt(i).hanja, "韓國") == 0)
			found = true;
	}
	Check(found, "data/hanja.txt: 한국 has 韓國");

	// its binary form gives the same for every key
	const char* directory2 = getenv("TMPDIR");
	char binaryPath2[512];
	snprintf(binaryPath2, sizeof(binaryPath2), "%s/koreanime-hanja-real.dic",
		directory2 != NULL ? directory2 : "/tmp");
	HanjaDictionary binary;
	Check(CompileHanja("data/hanja.txt", binaryPath2)
		&& binary.Open(binaryPath2) && binary.IsBinary(),
		"data/hanja.txt: compiled and opened");
	CompareDictionaries(real, binary, "data/hanja.txt");
	unsigned word[4] = { 0xB300, 0xD55C, 0xBBFC, 0xAD6D };	// 대한민국
	list.Clear();
	Check(FindHanja(real, word, 4, &list) == 4
		&& strcmp(list.ItemAt(0).hanja, "大韓民國") == 0,
		"data/hanja.txt: 대한민국 is 大韓民國, whole");
	list.Clear();
	Check(FindHanja(binary, word, 4, &list) == 4
		&& strcmp(list.ItemAt(0).hanja, "大韓民國") == 0,
		"hanja.dic: 대한민국 is 大韓民國, whole");
	binary.Close();
	remove(binaryPath2);
}


// Remembered choices: first next time, bounded, saved and read back.
static void
TestChoices()
{
	HanjaChoices choices(3);
	Check(choices.Find("한국") == NULL, "choices: nothing at first");
	choices.Remember("한국", "寒菊");
	choices.Remember("가", "家");
	Check(choices.Find("한국") != NULL
		&& strcmp(choices.Find("한국"), "寒菊") == 0, "choices: remembered");
	choices.Remember("한국", "韓國");
	Check(choices.Count() == 2 && strcmp(choices.Find("한국"), "韓國") == 0,
		"choices: the last pick replaces the one before");
	choices.Remember("민국", "民國");
	choices.Remember("한", "漢");
	Check(choices.Count() == 3 && choices.Find("가") == NULL
		&& choices.Find("한국") != NULL,
		"choices: the least recently picked goes when full");
	choices.Remember("bad\tword", "X");
	choices.Remember("word", "");
	Check(choices.Count() == 3, "choices: tabs and empty ones are refused");

	const char* directory = getenv("TMPDIR");
	char path[512];
	snprintf(path, sizeof(path), "%s/koreanime-choices-test",
		directory != NULL ? directory : "/tmp");
	char* text = choices.Flatten();
	Check(text != NULL && HanjaChoices::Write(path, text),
		"choices: written");
	free(text);
	HanjaChoices loaded(2);
	Check(loaded.Load(path) && loaded.Count() == 2
		&& loaded.Find("민국") != NULL && loaded.Find("한") != NULL
		&& loaded.Find("한국") == NULL,
		"choices: read back, the most recent that fit");
	remove(path);
	HanjaChoices missing;
	Check(!missing.Load(path) && missing.Count() == 0,
		"choices: no file, no choices");

	// in the lookups: first among those of its word only
	snprintf(path, sizeof(path), "%s/koreanime-choices-dict.txt",
		directory != NULL ? directory : "/tmp");
	FILE* file = fopen(path, "w");
	if (file == NULL)
		return;
	fputs("국:國:\n국:局:\n한:韓:\n한:漢:\n"
		"한국:韓國:\n한국:寒菊:\n", file);
	fclose(file);
	HanjaDictionary dictionary;
	dictionary.Open(path);
	HanjaChoices picked;
	picked.Remember("한국", "寒菊");
	picked.Remember("국", "局");
	picked.Remember("한", "없음");
	unsigned word[2] = { 0xD55C, 0xAD6D };	// 한국
	HanjaList list;
	char described[256];
	FindHanja(dictionary, word, 2, &list, &picked);
	Describe(list, described, sizeof(described));
	Check(strcmp(described, "寒菊/2 韓國/2 局/1 國/1") == 0,
		"choices: picked ones first among their word's");
	list.Clear();
	FindHanja(dictionary, word + 1, 1, &list, &picked);
	FindHanja(dictionary, word, 1, &list, &picked);
	Describe(list, described, sizeof(described));
	Check(strcmp(described, "局/1 國/1 韓/1 漢/1") == 0,
		"choices: a choice not in the list changes nothing");
	dictionary.Close();
	remove(path);
}


int
main()
{
	Expect("gksrmf", "한글");
	Expect("dkssudgktpdy", "안녕하세요");
	Expect("rkrk", "가가");				// a final moves on before a vowel
	Expect("rkqt", "값");				// compound final
	Expect("rkqtl", "갑시");			// and splits before a vowel
	Expect("rkqtdl", "값이");
	Expect("ekfr", "닭");
	Expect("ekfrl", "달기");
	Expect("ekfrdl", "닭이");
	Expect("dhk", "와");				// compound vowel
	Expect("dhkd", "왕");
	Expect("dml", "의");
	Expect("Rk", "까");				// Shift for doubled consonants
	Expect("Qhfk", "뽀라");
	Expect("dO", "얘");
	Expect("rr", "ㄱㄱ");				// two initials do not merge
	Expect("k", "ㅏ");
	Expect("kk", "ㅏㅏ");
	Expect("rkTek", "갔다");
	Expect("rkEk", "가따");			// ㄸ cannot be a final
	Expect("gks<", "하");				// Backspace takes one jamo back
	Expect("gks<<", "ㅎ");
	Expect("gks<<<", "");
	Expect("dhk<", "오");
	Expect("rkqt<", "갑");
	Expect("gksrmf<<<", "한");
	Expect("gksrmf<<<<", "");			// a committed syllable goes whole
	Expect("rkrk<<", "가");
	Expect("gks rmf", "한 글");
	Expect("Tm", "쓰");
	Expect("whdgkqtl", "종합시");
	Expect("dlqfur", "입력");
	Expect("dkswjsgks", "안전한");
	Expect("rnjs", "권");
	Expect("dnpq", "웹");
	Expect("rmfwk", "글자");

	// 3-beolsik final (세벌식 최종)
	Expect3("mfskgw", "한글");
	Expect3("jfsheamfncj4", "안녕하세요");
	Expect3("kfxf", "각ㅏ");			// a final never moves on
	Expect3("kfxjf", "각아");
	Expect3("kkf", "까");				// doubled initial: the key twice
	Expect3("kkk", "ㄲㄱ");
	Expect3("kf3q", "값");			// compound final from two keys
	Expect3("kfX", "값");				// or one
	Expect3("kfqq", "갔");			// ㅅㅅ ㅆ
	Expect3("kf2", "갔");
	Expect3("uf@", "닭");
	Expect3("ufwx", "닭");
	Expect3("j/f", "와");				// compound vowel
	Expect3("jvf", "와");
	Expect3("j8", "의");
	Expect3("jgd", "의");
	Expect3("x", "ㄱ");				// a final alone
	Expect3("xq", "ㄳ");
	Expect3("fk", "ㅏㄱ");
	Expect3("kfJ", "가1");			// Shift gives digits
	Expect3("kf'f", "가타");
	Expect3("kf3q<", "갑");			// Backspace takes one jamo back
	Expect3("mfs<<", "ㅎ");
	Expect3("mfs<<<", "");
	Expect3("mfskgw<<<", "한");
	Expect3("mfskgw<<<<", "");			// a committed syllable goes whole
	Expect3("mfs kgw", "한 글");
	Expect3("kfB", "가?");

	TestHanja();
	TestChoices();

	if (sFailures > 0) {
		printf("%d failed\n", sFailures);
		return 1;
	}
	printf("all passed\n");
	return 0;
}
