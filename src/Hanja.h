/*
 * Copyright 2026 rainygirl. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * Hanja (漢字) lookup: the dictionary file, the candidates for the end of
 * what was typed, and the choice among them. Only the C library, so it is
 * tested anywhere; plain C++98, for gcc2 as Hangul.h.
 *
 * The dictionary is libhangul's hanja.txt (data/hanja.txt): lines of
 * "hangul:hanja:meaning", '#' comments at the top, sorted by the hangul key
 * in byte order. It is about 6 MB, so it is not read into memory: a lookup
 * is a binary search over the file.
 *
 * CompileHanja() turns it into a binary form (hanja.dic, made when the
 * package is built): a sorted table of offsets and a string pool, searched
 * by reading only the few bytes each step of the binary search needs, with
 * no parsing, and nothing kept in memory. HanjaDictionary opens either; the
 * text file is the fallback.
 */
#ifndef KOREANIME_HANJA_H
#define KOREANIME_HANJA_H


#include <stdio.h>


namespace koreanime {


// Reads one UTF-8 character from `text` into `codePoint`. Returns the bytes
// it took, or 0 at the end of the string or on a malformed sequence.
int DecodeUTF8(const char* text, unsigned* codePoint);

bool IsHangulSyllable(unsigned codePoint);


struct HanjaCandidate {
	char*		hanja;		// UTF-8
	char*		meaning;	// UTF-8, may be empty
	int			length;		// how many syllables at the end it replaces
};


class HanjaList {
public:
								HanjaList();
								~HanjaList();

			void				Clear();
			int					Count() const { return fCount; }
			const HanjaCandidate& ItemAt(int index) const
									{ return fItems[index]; }

			bool				Add(const char* hanja, int hanjaLength,
									const char* meaning, int meaningLength,
									int length);
	// Moves the candidate at `from` to `to` (not after it), shifting those
	// between down by one.
			void				Move(int from, int to);

private:
								HanjaList(const HanjaList&);
			HanjaList&			operator=(const HanjaList&);

			HanjaCandidate*		fItems;
			int					fCount;
			int					fCapacity;
};


class HanjaDictionary {
public:
								HanjaDictionary();
								~HanjaDictionary();

	// Opens a dictionary, binary (hanja.dic) or text (hanja.txt): the file
	// says which.
			bool				Open(const char* path);
			void				Close();
			bool				IsOpen() const
									{ return fFile != NULL || fBinary >= 0; }
			bool				IsBinary() const { return fBinary >= 0; }

	// Appends every entry for `key` (UTF-8 Hangul, as in the file) to
	// `list`, marked as replacing `length` syllables, in the file's order
	// (the most common first). Returns how many it added.
			int					Lookup(const char* key, int length,
									HanjaList* list) const;

private:
								HanjaDictionary(const HanjaDictionary&);
			HanjaDictionary&	operator=(const HanjaDictionary&);

			bool				_OpenBinary(int fd, long size);
			int					_LookupBinary(const char* key, int length,
									HanjaList* list) const;
			bool				_ReadOffset(unsigned index,
									unsigned* offset) const;
			long				_LineStart(long offset) const;
			bool				_ReadLine(long offset, char* line, int size,
									long* next) const;

			FILE*				fFile;
			long				fDataStart;
			long				fSize;

			// the binary form: the file, and where its parts are in it
			int					fBinary;
			unsigned			fKeyCount;
			unsigned			fTable;
			unsigned			fPool;
			unsigned			fPoolSize;
};


// The binary dictionary, all numbers little-endian:
//
//   0   "KoHj"        magic
//   4   u32 version   kHanjaBinaryVersion
//   8   u32 keys      how many keys
//   12  u32 table     where the table is: `keys` u32 offsets into the pool,
//                     one for each key, in the keys' byte order
//   16  u32 pool      where the pool is
//   20  u32 pool size
//
// At each offset the pool holds a key's record: the key, '\0', a u16 count,
// then `count` pairs of hanja '\0' meaning '\0', in the text file's order.
static const unsigned kHanjaBinaryVersion = 1;

// Writes the binary form of the text dictionary at `textPath` to
// `binaryPath`. Returns false when either cannot be read or written.
bool CompileHanja(const char* textPath, const char* binaryPath);


// The Hanja picked for words, remembered so that the same choice comes
// first the next time: at most `capacity` words, the least recently picked
// forgotten first. Saved as text, a line "word<TAB>hanja" for each, the
// least recent first.
class HanjaChoices {
public:
	static const int	kDefaultCapacity = 2000;

								HanjaChoices(int capacity = kDefaultCapacity);
								~HanjaChoices();

			void				Clear();
			int					Count() const { return fCount; }

	// Notes that `hanja` was picked for `word` (both UTF-8).
			void				Remember(const char* word, const char* hanja);
	// The Hanja last picked for `word`, or NULL.
			const char*			Find(const char* word) const;

	// Reads the choices saved in `path`, replacing those remembered.
			bool				Load(const char* path);
	// The text to save: a malloc()ed string the caller frees, or NULL.
			char*				Flatten() const;
	// Writes `text` to `path` through a temporary file, so that a crash
	// leaves the old one whole.
	static	bool				Write(const char* path, const char* text);

private:
								HanjaChoices(const HanjaChoices&);
			HanjaChoices&		operator=(const HanjaChoices&);

			void				_Remove(int index);

			char**				fWords;
			char**				fHanja;
			int					fCount;
			int					fCapacity;
};


// Longest word the lookups try, in syllables.
static const int kMaxHanjaWord = 8;

// Finds the candidates for the end of `syllables` (`count` code points,
// oldest first): those for the longest suffix that the dictionary knows
// first, then those for each shorter one, down to the last syllable alone.
// Among those of a suffix, the one last picked for it, from `choices`,
// comes first. Returns the length of the longest suffix found, or 0 when
// there is none.
int FindHanja(const HanjaDictionary& dictionary, const unsigned* syllables,
	int count, HanjaList* list, const HanjaChoices* choices = NULL);


// Which candidate is picked, a page of nine at a time.
class HanjaChooser {
public:
	static const int	kPageSize = 9;

								HanjaChooser();

			void				SetCount(int count);
			int					Count() const { return fCount; }
			int					Selected() const { return fSelected; }
			int					PageStart() const;
			int					PageCount() const;

			void				Next();
			void				Previous();
			void				NextPage();
			void				PreviousPage();
	// Picks the `number`th (1-9) candidate of the page shown. Returns false
	// when the page has no such candidate.
			bool				SelectOnPage(int number);

private:
			int					fCount;
			int					fSelected;
};


}	// namespace koreanime


#endif	// KOREANIME_HANJA_H
