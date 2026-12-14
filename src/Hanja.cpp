/*
 * Copyright 2026 rainygirl. All rights reserved.
 * Distributed under the terms of the MIT License.
 */
#include "Hanja.h"

#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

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


void
HanjaList::Move(int from, int to)
{
	if (from <= to || from >= fCount || to < 0)
		return;
	HanjaCandidate item = fItems[from];
	memmove(fItems + to + 1, fItems + to, (from - to) * sizeof(HanjaCandidate));
	fItems[to] = item;
}


// #pragma mark - HanjaDictionary


HanjaDictionary::HanjaDictionary()
	:
	fFile(NULL),
	fDataStart(0),
	fSize(0),
	fBinary(-1),
	fKeyCount(0),
	fTable(0),
	fPool(0),
	fPoolSize(0)
{
}


HanjaDictionary::~HanjaDictionary()
{
	Close();
}


static unsigned
read_u32(const unsigned char* bytes)
{
	return bytes[0] | (bytes[1] << 8) | (bytes[2] << 16)
		| ((unsigned)bytes[3] << 24);
}


static const char kBinaryMagic[4] = { 'K', 'o', 'H', 'j' };
static const int kBinaryHeaderSize = 24;


bool
HanjaDictionary::Open(const char* path)
{
	Close();

	int fd = open(path, O_RDONLY);
	if (fd < 0)
		return false;
	char magic[4];
	struct stat info;
	bool binary = read(fd, magic, 4) == 4
		&& memcmp(magic, kBinaryMagic, 4) == 0;
	if (binary) {
		if (fstat(fd, &info) == 0 && _OpenBinary(fd, info.st_size))
			return true;
		close(fd);
		return false;
	}
	close(fd);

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


// Keeps the binary form's file open; lookups read what they need of it.
bool
HanjaDictionary::_OpenBinary(int fd, long size)
{
	unsigned char header[kBinaryHeaderSize];
	if (size < kBinaryHeaderSize
		|| pread(fd, header, sizeof(header), 0) != (ssize_t)sizeof(header))
		return false;

	unsigned version = read_u32(header + 4);
	unsigned keys = read_u32(header + 8);
	unsigned table = read_u32(header + 12);
	unsigned pool = read_u32(header + 16);
	unsigned poolSize = read_u32(header + 20);
	if (version != kHanjaBinaryVersion
		|| table < (unsigned)kBinaryHeaderSize || table > (unsigned)size
		|| keys > ((unsigned)size - table) / 4
		|| pool > (unsigned)size || poolSize > (unsigned)size - pool)
		return false;

	fBinary = fd;
	fKeyCount = keys;
	fTable = table;
	fPool = pool;
	fPoolSize = poolSize;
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

	if (fBinary >= 0)
		close(fBinary);
	fBinary = -1;
	fKeyCount = 0;
	fTable = 0;
	fPool = 0;
	fPoolSize = 0;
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


// The pool offset of key `index`.
bool
HanjaDictionary::_ReadOffset(unsigned index, unsigned* offset) const
{
	unsigned char bytes[4];
	if (pread(fBinary, bytes, 4, fTable + (off_t)index * 4) != 4)
		return false;
	*offset = read_u32(bytes);
	return *offset < fPoolSize;
}


// The longest key the binary search reads; longer ones compare by this
// much (no key of the dictionary comes close).
static const int kKeySize = 128;


int
HanjaDictionary::_LookupBinary(const char* key, int length,
	HanjaList* list) const
{
	size_t keyLength = strlen(key);
	if (keyLength >= (size_t)kKeySize)
		return 0;

	// the first key not less than `key`
	unsigned low = 0;
	unsigned high = fKeyCount;
	char other[kKeySize + 1];
	while (low < high) {
		unsigned middle = low + (high - low) / 2;
		unsigned offset;
		ssize_t size;
		if (!_ReadOffset(middle, &offset)
			|| (size = pread(fBinary, other, kKeySize, fPool + offset)) <= 0)
			return 0;
		other[size] = '\0';
		if (strcmp(other, key) < 0)
			low = middle + 1;
		else
			high = middle;
	}
	if (low == fKeyCount)
		return 0;

	// the whole record: up to the next key's, or to the end of the pool
	unsigned offset;
	unsigned end = fPoolSize;
	if (!_ReadOffset(low, &offset)
		|| (low + 1 < fKeyCount && !_ReadOffset(low + 1, &end))
		|| end <= offset || end - offset > 1024 * 1024)
		return 0;
	unsigned size = end - offset;
	char* record = (char*)malloc(size + 1);
	if (record == NULL)
		return 0;
	if (pread(fBinary, record, size, fPool + offset) != (ssize_t)size) {
		free(record);
		return 0;
	}
	record[size] = '\0';

	int added = 0;
	unsigned at = (unsigned)strlen(record) + 1;
	if (strcmp(record, key) == 0 && at + 2 <= size) {
		const unsigned char* count = (const unsigned char*)record + at;
		int entries = count[0] | (count[1] << 8);
		at += 2;
		for (int i = 0; i < entries && at < size; i++) {
			const char* hanja = record + at;
			at += (unsigned)strlen(hanja) + 1;
			if (at >= size + 1)
				break;
			const char* meaning = record + at;
			at += (unsigned)strlen(meaning) + 1;
			if (!list->Add(hanja, (int)strlen(hanja), meaning,
					(int)strlen(meaning), length))
				break;
			added++;
		}
	}
	free(record);
	return added;
}


int
HanjaDictionary::Lookup(const char* key, int length, HanjaList* list) const
{
	if (key[0] == '\0')
		return 0;
	if (fBinary >= 0)
		return _LookupBinary(key, length, list);
	if (fFile == NULL)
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


// #pragma mark - CompileHanja


struct TextEntry {
	const char*	key;
	int			keyLength;
	const char*	hanja;
	int			hanjaLength;
	const char*	meaning;
	int			meaningLength;
	int			line;
};


static int
compare_entries(const void* first, const void* second)
{
	const TextEntry* a = (const TextEntry*)first;
	const TextEntry* b = (const TextEntry*)second;
	int length = a->keyLength < b->keyLength ? a->keyLength : b->keyLength;
	int result = memcmp(a->key, b->key, length);
	if (result == 0)
		result = a->keyLength - b->keyLength;
	if (result == 0)
		result = a->line - b->line;
	return result;
}


static bool
same_key(const TextEntry& a, const TextEntry& b)
{
	return a.keyLength == b.keyLength
		&& memcmp(a.key, b.key, a.keyLength) == 0;
}


static void
put_u32(unsigned char* bytes, unsigned value)
{
	bytes[0] = value & 0xff;
	bytes[1] = (value >> 8) & 0xff;
	bytes[2] = (value >> 16) & 0xff;
	bytes[3] = (value >> 24) & 0xff;
}


bool
CompileHanja(const char* textPath, const char* binaryPath)
{
	FILE* input = fopen(textPath, "rb");
	if (input == NULL)
		return false;
	fseek(input, 0, SEEK_END);
	long size = ftell(input);
	fseek(input, 0, SEEK_SET);
	char* text = size >= 0 ? (char*)malloc(size + 1) : NULL;
	if (text == NULL || (long)fread(text, 1, size, input) != size) {
		free(text);
		fclose(input);
		return false;
	}
	fclose(input);
	text[size] = '\0';

	// the entries, in the order of their keys, keeping the file's order
	// among those of a key (the most common first)
	int lines = 1;
	for (long i = 0; i < size; i++) {
		if (text[i] == '\n')
			lines++;
	}
	TextEntry* entries = (TextEntry*)malloc(lines * sizeof(TextEntry));
	if (entries == NULL) {
		free(text);
		return false;
	}
	int count = 0;
	char* line = text;
	for (int number = 0; line < text + size; number++) {
		char* end = strchr(line, '\n');
		if (end == NULL)
			end = text + size;
		*end = '\0';
		if (end > line && end[-1] == '\r')
			end[-1] = '\0';
		char* hanja = strchr(line, ':');
		if (line[0] != '#' && hanja != NULL && hanja != line) {
			char* meaning = strchr(hanja + 1, ':');
			TextEntry& entry = entries[count];
			entry.key = line;
			entry.keyLength = (int)(hanja - line);
			entry.hanja = hanja + 1;
			entry.hanjaLength = meaning != NULL
				? (int)(meaning - hanja - 1) : (int)strlen(hanja + 1);
			entry.meaning = meaning != NULL ? meaning + 1 : "";
			entry.meaningLength = (int)strlen(entry.meaning);
			entry.line = number;
			if (entry.hanjaLength > 0)
				count++;
		}
		line = end + 1;
	}
	qsort(entries, count, sizeof(TextEntry), compare_entries);

	// keys, and the pool: at most the text's size, and 2 bytes of count
	// for each key
	int keys = 0;
	for (int i = 0; i < count; i++) {
		if (i == 0 || !same_key(entries[i - 1], entries[i]))
			keys++;
	}
	unsigned char* table = (unsigned char*)malloc(keys * 4 + 1);
	unsigned char* pool = (unsigned char*)malloc(size + keys * 3 + 1);
	if (table == NULL || pool == NULL) {
		free(table);
		free(pool);
		free(entries);
		free(text);
		return false;
	}

	unsigned poolSize = 0;
	int key = 0;
	for (int i = 0; i < count;) {
		int last = i + 1;
		while (last < count && same_key(entries[i], entries[last]))
			last++;
		int records = last - i;
		if (records > 0xffff)
			records = 0xffff;

		put_u32(table + key * 4, poolSize);
		key++;
		memcpy(pool + poolSize, entries[i].key, entries[i].keyLength);
		poolSize += entries[i].keyLength;
		pool[poolSize++] = '\0';
		pool[poolSize++] = records & 0xff;
		pool[poolSize++] = (records >> 8) & 0xff;
		for (int j = i; j < i + records; j++) {
			memcpy(pool + poolSize, entries[j].hanja, entries[j].hanjaLength);
			poolSize += entries[j].hanjaLength;
			pool[poolSize++] = '\0';
			memcpy(pool + poolSize, entries[j].meaning,
				entries[j].meaningLength);
			poolSize += entries[j].meaningLength;
			pool[poolSize++] = '\0';
		}
		i = last;
	}

	unsigned char header[kBinaryHeaderSize];
	memcpy(header, kBinaryMagic, 4);
	put_u32(header + 4, kHanjaBinaryVersion);
	put_u32(header + 8, key);
	put_u32(header + 12, kBinaryHeaderSize);
	put_u32(header + 16, kBinaryHeaderSize + key * 4);
	put_u32(header + 20, poolSize);

	bool written = false;
	FILE* output = fopen(binaryPath, "wb");
	if (output != NULL) {
		written = fwrite(header, 1, sizeof(header), output) == sizeof(header)
			&& fwrite(table, 4, key, output) == (size_t)key
			&& fwrite(pool, 1, poolSize, output) == poolSize;
		if (fclose(output) != 0)
			written = false;
		if (!written)
			remove(binaryPath);
	}

	free(table);
	free(pool);
	free(entries);
	free(text);
	return written;
}


// #pragma mark -


// #pragma mark - HanjaChoices


HanjaChoices::HanjaChoices(int capacity)
	:
	fWords(NULL),
	fHanja(NULL),
	fCount(0),
	fCapacity(capacity > 0 ? capacity : 1)
{
}


HanjaChoices::~HanjaChoices()
{
	Clear();
	free(fWords);
	free(fHanja);
}


void
HanjaChoices::Clear()
{
	for (int i = 0; i < fCount; i++) {
		free(fWords[i]);
		free(fHanja[i]);
	}
	fCount = 0;
}


void
HanjaChoices::_Remove(int index)
{
	free(fWords[index]);
	free(fHanja[index]);
	memmove(fWords + index, fWords + index + 1,
		(fCount - index - 1) * sizeof(char*));
	memmove(fHanja + index, fHanja + index + 1,
		(fCount - index - 1) * sizeof(char*));
	fCount--;
}


// Neither may hold what separates the fields and lines of the file.
static bool
valid_choice(const char* text)
{
	return text != NULL && text[0] != '\0' && strlen(text) < 256
		&& strpbrk(text, "\t\r\n") == NULL;
}


void
HanjaChoices::Remember(const char* word, const char* hanja)
{
	if (!valid_choice(word) || !valid_choice(hanja))
		return;

	for (int i = fCount - 1; i >= 0; i--) {
		if (strcmp(fWords[i], word) == 0) {
			_Remove(i);
			break;
		}
	}
	if (fCount == fCapacity)
		_Remove(0);

	if (fWords == NULL) {
		fWords = (char**)malloc(fCapacity * sizeof(char*));
		fHanja = (char**)malloc(fCapacity * sizeof(char*));
		if (fWords == NULL || fHanja == NULL) {
			free(fWords);
			free(fHanja);
			fWords = fHanja = NULL;
			return;
		}
	}
	char* wordCopy = copy_string(word, (int)strlen(word));
	char* hanjaCopy = copy_string(hanja, (int)strlen(hanja));
	if (wordCopy == NULL || hanjaCopy == NULL) {
		free(wordCopy);
		free(hanjaCopy);
		return;
	}
	fWords[fCount] = wordCopy;
	fHanja[fCount] = hanjaCopy;
	fCount++;
}


const char*
HanjaChoices::Find(const char* word) const
{
	for (int i = fCount - 1; i >= 0; i--) {
		if (strcmp(fWords[i], word) == 0)
			return fHanja[i];
	}
	return NULL;
}


bool
HanjaChoices::Load(const char* path)
{
	FILE* file = fopen(path, "r");
	if (file == NULL)
		return false;
	Clear();
	char line[kLineSize];
	while (fgets(line, sizeof(line), file) != NULL) {
		size_t length = strlen(line);
		while (length > 0 && (line[length - 1] == '\n'
				|| line[length - 1] == '\r'))
			line[--length] = '\0';
		char* tab = strchr(line, '\t');
		if (line[0] == '#' || tab == NULL)
			continue;
		*tab = '\0';
		Remember(line, tab + 1);
	}
	fclose(file);
	return true;
}


char*
HanjaChoices::Flatten() const
{
	static const char kHeader[] = "# koreanime: the Hanja last picked for "
		"each word, the least recent first\n";
	size_t size = sizeof(kHeader);
	for (int i = 0; i < fCount; i++)
		size += strlen(fWords[i]) + strlen(fHanja[i]) + 2;
	char* text = (char*)malloc(size);
	if (text == NULL)
		return NULL;
	strcpy(text, kHeader);
	char* end = text + strlen(text);
	for (int i = 0; i < fCount; i++) {
		size_t length = strlen(fWords[i]);
		memcpy(end, fWords[i], length);
		end += length;
		*end++ = '\t';
		length = strlen(fHanja[i]);
		memcpy(end, fHanja[i], length);
		end += length;
		*end++ = '\n';
	}
	*end = '\0';
	return text;
}


bool
HanjaChoices::Write(const char* path, const char* text)
{
	size_t pathLength = strlen(path);
	char* temporary = (char*)malloc(pathLength + 5);
	if (temporary == NULL)
		return false;
	memcpy(temporary, path, pathLength);
	strcpy(temporary + pathLength, ".new");

	FILE* file = fopen(temporary, "w");
	bool written = false;
	if (file != NULL) {
		size_t length = strlen(text);
		written = fwrite(text, 1, length, file) == length;
		if (fclose(file) != 0)
			written = false;
		if (written)
			written = rename(temporary, path) == 0;
		if (!written)
			remove(temporary);
	}
	free(temporary);
	return written;
}


// #pragma mark -


int
FindHanja(const HanjaDictionary& dictionary, const unsigned* syllables,
	int count, HanjaList* list, const HanjaChoices* choices)
{
	int longest = 0;
	int first = count > kMaxHanjaWord ? count - kMaxHanjaWord : 0;
	for (int from = first; from < count; from++) {
		char key[kMaxHanjaWord * 4 + 1];
		int length = 0;
		for (int i = from; i < count; i++)
			length += EncodeUTF8(syllables[i], key + length);
		key[length] = '\0';
		int start = list->Count();
		int added = dictionary.Lookup(key, count - from, list);
		if (added > 0 && longest == 0)
			longest = count - from;

		// the one picked last time comes first
		const char* picked = choices != NULL && added > 1
			? choices->Find(key) : NULL;
		for (int i = start + 1; picked != NULL && i < start + added; i++) {
			if (strcmp(list->ItemAt(i).hanja, picked) == 0) {
				list->Move(i, start);
				break;
			}
		}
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
