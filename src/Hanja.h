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

			bool				Open(const char* path);
			void				Close();
			bool				IsOpen() const { return fFile != NULL; }

	// Appends every entry for `key` (UTF-8 Hangul, as in the file) to
	// `list`, marked as replacing `length` syllables, in the file's order
	// (the most common first). Returns how many it added.
			int					Lookup(const char* key, int length,
									HanjaList* list) const;

private:
								HanjaDictionary(const HanjaDictionary&);
			HanjaDictionary&	operator=(const HanjaDictionary&);

			long				_LineStart(long offset) const;
			bool				_ReadLine(long offset, char* line, int size,
									long* next) const;

			FILE*				fFile;
			long				fDataStart;
			long				fSize;
};


// Longest word the lookups try, in syllables.
static const int kMaxHanjaWord = 8;

// Finds the candidates for the end of `syllables` (`count` code points,
// oldest first): those for the longest suffix that the dictionary knows
// first, then those for each shorter one, down to the last syllable alone.
// Returns the length of the longest suffix found, or 0 when there is none.
int FindHanja(const HanjaDictionary& dictionary, const unsigned* syllables,
	int count, HanjaList* list);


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
