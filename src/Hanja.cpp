/*
 * Copyright 2026 rainygirl. All rights reserved.
 * Distributed under the terms of the MIT License.
 */
#include "Hanja.h"

#include <stdlib.h>
#include <string.h>

#include "Hangul.h"


namespace koreanime {


// More than any key has (가 has 125); the window pages through them.
static const int kMaxCandidates = 1000;
// Longer than any line of hanja.txt (under 200 bytes).
static const int kLineSize = 512;


int
DecodeUTF8(const char* text, unsigned* codePoint)
{
	const unsigned char* bytes = (const unsigned char*)text;
	unsigned c = bytes[0];
	int length;
	if (c == 0)
		return 0;
	if (c < 0x80) {
		*codePoint = c;
		return 1;
	}
	if ((c & 0xE0) == 0xC0) {
		length = 2;
		c &= 0x1F;
	} else if ((c & 0xF0) == 0xE0) {
		length = 3;
		c &= 0x0F;
	} else if ((c & 0xF8) == 0xF0) {
		length = 4;
		c &= 0x07;
	} else
		return 0;
	for (int i = 1; i < length; i++) {
		if ((bytes[i] & 0xC0) != 0x80)
			return 0;
		c = (c << 6) | (bytes[i] & 0x3F);
	}
	*codePoint = c;
	return length;
}


bool
IsHangulSyllable(unsigned codePoint)
{
	return codePoint >= 0xAC00 && codePoint <= 0xD7A3;
}


static char*
copy_string(const char* text, int length)
{
	char* copy = (char*)malloc(length + 1);
	if (copy == NULL)
		return NULL;
	memcpy(copy, text, length);
	copy[length] = '\0';
	return copy;
}


// #pragma mark - HanjaList


HanjaList::HanjaList()
	:
	fItems(NULL),
	fCount(0),
	fCapacity(0)
{
}


HanjaList::~HanjaList()
{
	Clear();
	free(fItems);
}


void
HanjaList::Clear()
{
	for (int i = 0; i < fCount; i++) {
		free(fItems[i].hanja);
		free(fItems[i].meaning);
	}
	fCount = 0;
}


bool
HanjaList::Add(const char* hanja, int hanjaLength, const char* meaning,
	int meaningLength, int length)
{
	if (fCount >= kMaxCandidates)
		return false;
	if (fCount == fCapacity) {
		int capacity = fCapacity == 0 ? 32 : fCapacity * 2;
		HanjaCandidate* items = (HanjaCandidate*)realloc(fItems,
			capacity * sizeof(HanjaCandidate));
		if (items == NULL)
			return false;
		fItems = items;
		fCapacity = capacity;
	}

	HanjaCandidate& item = fItems[fCount];
	item.hanja = copy_string(hanja, hanjaLength);
	item.meaning = copy_string(meaning, meaningLength);
	item.length = length;
	if (item.hanja == NULL || item.meaning == NULL) {
		free(item.hanja);
		free(item.meaning);
		return false;
	}
	fCount++;
	return true;
}


// #pragma mark - HanjaDictionary


HanjaDictionary::HanjaDictionary()
	:
	fFile(NULL),
	fDataStart(0),
	fSize(0)
{
}


HanjaDictionary::~HanjaDictionary()
{
	Close();
}


bool
HanjaDictionary::Open(const char* path)
{
	Close();
	fFile = fopen(path, "r");
	if (fFile == NULL)
		return false;

	if (fseek(fFile, 0, SEEK_END) != 0) {
		Close();
		return false;
	}
	fSize = ftell(fFile);

	// the license comes first: '#' lines and a blank one
	char line[kLineSize];
	long offset = 0;
	long next;
	while (offset < fSize && _ReadLine(offset, line, sizeof(line), &next)
		&& (line[0] == '#' || line[0] == '\0'))
		offset = next;
	fDataStart = offset;
	return true;
}


void
HanjaDictionary::Close()
{
	if (fFile != NULL)
		fclose(fFile);
	fFile = NULL;
	fDataStart = 0;
	fSize = 0;
}


// The first line that starts at `offset` or after it.
long
HanjaDictionary::_LineStart(long offset) const
{
	if (offset <= fDataStart)
		return fDataStart;
	if (fseek(fFile, offset - 1, SEEK_SET) != 0)
		return fSize;
	int c;
	while ((c = fgetc(fFile)) != EOF) {
		if (c == '\n')
			return ftell(fFile);
	}
	return fSize;
}


// Reads the line at `offset` without its newline; `next` is where the next
// one starts. A line too long for `line` is cut short.
bool
HanjaDictionary::_ReadLine(long offset, char* line, int size, long* next) const
{
	if (fseek(fFile, offset, SEEK_SET) != 0
		|| fgets(line, size, fFile) == NULL)
		return false;
	size_t length = strlen(line);
	if (length > 0 && line[length - 1] == '\n')
		line[--length] = '\0';
	else {
		int c;
		while ((c = fgetc(fFile)) != EOF && c != '\n')
			;
	}
	if (length > 0 && line[length - 1] == '\r')
		line[--length] = '\0';
	*next = ftell(fFile);
	return true;
}


// Compares the key of `line` (up to the first ':') with `key`, byte by
// byte, as the file is sorted: a key sorts before the longer ones it begins.
static int
compare_key(const char* line, const char* key)
{
	const unsigned char* a = (const unsigned char*)line;
	const unsigned char* b = (const unsigned char*)key;
	while (true) {
		unsigned ca = *a == ':' ? 0 : *a;
		unsigned cb = *b;
		if (ca != cb)
			return ca < cb ? -1 : 1;
		if (ca == 0)
			return 0;
		a++;
		b++;
	}
}


int
HanjaDictionary::Lookup(const char* key, int length, HanjaList* list) const
{
	if (fFile == NULL || key[0] == '\0')
		return 0;

	char line[kLineSize];
	long next;

	// the first line whose key is not less than `key`
	long low = fDataStart;
	long high = fSize;
	while (low < high) {
		long middle = low + (high - low) / 2;
		long start = _LineStart(middle);
		if (start >= high || !_ReadLine(start, line, sizeof(line), &next)) {
			high = middle;
			continue;
		}
		if (compare_key(line, key) < 0)
			low = next;
		else
			high = middle;
	}

	int added = 0;
	long offset = low;
	while (offset < fSize && _ReadLine(offset, line, sizeof(line), &next)
		&& compare_key(line, key) == 0) {
		offset = next;
		const char* hanja = strchr(line, ':') + 1;
		const char* end = strchr(hanja, ':');
		const char* meaning = end != NULL ? end + 1 : hanja + strlen(hanja);
		if (end == NULL)
			end = meaning;
		if (end == hanja)
			continue;
		if (!list->Add(hanja, (int)(end - hanja), meaning,
				(int)strlen(meaning), length))
			break;
		added++;
	}
	return added;
}


// #pragma mark -


int
FindHanja(const HanjaDictionary& dictionary, const unsigned* syllables,
	int count, HanjaList* list)
{
	int longest = 0;
	int first = count > kMaxHanjaWord ? count - kMaxHanjaWord : 0;
	for (int from = first; from < count; from++) {
		char key[kMaxHanjaWord * 4 + 1];
		int length = 0;
		for (int i = from; i < count; i++)
			length += EncodeUTF8(syllables[i], key + length);
		key[length] = '\0';
		if (dictionary.Lookup(key, count - from, list) > 0 && longest == 0)
			longest = count - from;
	}
	return longest;
}


// #pragma mark - HanjaChooser


HanjaChooser::HanjaChooser()
	:
	fCount(0),
	fSelected(0)
{
}


void
HanjaChooser::SetCount(int count)
{
	fCount = count;
	fSelected = 0;
}


int
HanjaChooser::PageStart() const
{
	return fSelected / kPageSize * kPageSize;
}


int
HanjaChooser::PageCount() const
{
	int left = fCount - PageStart();
	return left < kPageSize ? left : kPageSize;
}


void
HanjaChooser::Next()
{
	if (fCount > 0)
		fSelected = (fSelected + 1) % fCount;
}


void
HanjaChooser::Previous()
{
	if (fCount > 0)
		fSelected = (fSelected + fCount - 1) % fCount;
}


void
HanjaChooser::NextPage()
{
	if (fCount == 0)
		return;
	int start = PageStart() + kPageSize;
	fSelected = start < fCount ? start : 0;
}


void
HanjaChooser::PreviousPage()
{
	if (fCount == 0)
		return;
	int start = PageStart() - kPageSize;
	fSelected = start >= 0 ? start : (fCount - 1) / kPageSize * kPageSize;
}


bool
HanjaChooser::SelectOnPage(int number)
{
	if (number < 1 || number > PageCount())
		return false;
	fSelected = PageStart() + number - 1;
	return true;
}


}	// namespace koreanime
