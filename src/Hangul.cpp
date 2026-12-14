/*
 * Copyright 2026 rainygirl. All rights reserved.
 * Distributed under the terms of the MIT License.
 */
#include "Hangul.h"


namespace koreanime {


static const unsigned kSyllableBase = 0xAC00;
static const unsigned kFirstVowel = 0x314F;	// ㅏ; ㅏ-ㅣ are in jungseong order

// Choseong in syllable order, as compatibility jamo.
static const unsigned kInitials[19] = {
	0x3131, 0x3132, 0x3134, 0x3137, 0x3138, 0x3139, 0x3141, 0x3142, 0x3143,
	0x3145, 0x3146, 0x3147, 0x3148, 0x3149, 0x314A, 0x314B, 0x314C, 0x314D,
	0x314E
};

// Jongseong 1-27 in syllable order (0 is "none").
static const unsigned kFinals[28] = {
	0,
	0x3131, 0x3132, 0x3133, 0x3134, 0x3135, 0x3136, 0x3137, 0x3139, 0x313A,
	0x313B, 0x313C, 0x313D, 0x313E, 0x313F, 0x3140, 0x3141, 0x3142, 0x3144,
	0x3145, 0x3146, 0x3147, 0x3148, 0x314A, 0x314B, 0x314C, 0x314D, 0x314E
};

// Two finals that make one, and how a vowel splits them again.
struct FinalPair {
	int		first;		// simple final
	unsigned second;	// consonant typed after it
	int		compound;
};

static const FinalPair kFinalPairs[] = {
	{ 1, 0x3145, 3 },	// ㄱㅅ ㄳ
	{ 4, 0x3148, 5 },	// ㄴㅈ ㄵ
	{ 4, 0x314E, 6 },	// ㄴㅎ ㄶ
	{ 8, 0x3131, 9 },	// ㄹㄱ ㄺ
	{ 8, 0x3141, 10 },	// ㄹㅁ ㄻ
	{ 8, 0x3142, 11 },	// ㄹㅂ ㄼ
	{ 8, 0x3145, 12 },	// ㄹㅅ ㄽ
	{ 8, 0x314C, 13 },	// ㄹㅌ ㄾ
	{ 8, 0x314D, 14 },	// ㄹㅍ ㄿ
	{ 8, 0x314E, 15 },	// ㄹㅎ ㅀ
	{ 17, 0x3145, 18 }	// ㅂㅅ ㅄ
};
static const int kFinalPairCount = sizeof(kFinalPairs) / sizeof(kFinalPairs[0]);

// Two vowels that make one (jungseong indices).
struct MedialPair {
	int		first;
	int		second;
	int		compound;
};

static const MedialPair kMedialPairs[] = {
	{ 8, 0, 9 },		// ㅗㅏ ㅘ
	{ 8, 1, 10 },		// ㅗㅐ ㅙ
	{ 8, 20, 11 },		// ㅗㅣ ㅚ
	{ 13, 4, 14 },		// ㅜㅓ ㅝ
	{ 13, 5, 15 },		// ㅜㅔ ㅞ
	{ 13, 20, 16 },		// ㅜㅣ ㅟ
	{ 18, 20, 19 }		// ㅡㅣ ㅢ
};
static const int kMedialPairCount
	= sizeof(kMedialPairs) / sizeof(kMedialPairs[0]);


// The 2-beolsik layout on RenkuOS key codes (the letter keys of a US
// keyboard, whatever keymap is active): plain and with Shift.
struct KeyJamo {
	unsigned	key;
	unsigned	plain;
	unsigned	shifted;
};

static const KeyJamo kLayout[] = {
	{ 0x27, 0x3142, 0x3143 },	// q ㅂ ㅃ
	{ 0x28, 0x3148, 0x3149 },	// w ㅈ ㅉ
	{ 0x29, 0x3137, 0x3138 },	// e ㄷ ㄸ
	{ 0x2a, 0x3131, 0x3132 },	// r ㄱ ㄲ
	{ 0x2b, 0x3145, 0x3146 },	// t ㅅ ㅆ
	{ 0x2c, 0x315B, 0x315B },	// y ㅛ
	{ 0x2d, 0x3155, 0x3155 },	// u ㅕ
	{ 0x2e, 0x3151, 0x3151 },	// i ㅑ
	{ 0x2f, 0x3150, 0x3152 },	// o ㅐ ㅒ
	{ 0x30, 0x3154, 0x3156 },	// p ㅔ ㅖ
	{ 0x3c, 0x3141, 0x3141 },	// a ㅁ
	{ 0x3d, 0x3134, 0x3134 },	// s ㄴ
	{ 0x3e, 0x3147, 0x3147 },	// d ㅇ
	{ 0x3f, 0x3139, 0x3139 },	// f ㄹ
	{ 0x40, 0x314E, 0x314E },	// g ㅎ
	{ 0x41, 0x3157, 0x3157 },	// h ㅗ
	{ 0x42, 0x3153, 0x3153 },	// j ㅓ
	{ 0x43, 0x314F, 0x314F },	// k ㅏ
	{ 0x44, 0x3163, 0x3163 },	// l ㅣ
	{ 0x4c, 0x314B, 0x314B },	// z ㅋ
	{ 0x4d, 0x314C, 0x314C },	// x ㅌ
	{ 0x4e, 0x314A, 0x314A },	// c ㅊ
	{ 0x4f, 0x314D, 0x314D },	// v ㅍ
	{ 0x50, 0x3160, 0x3160 },	// b ㅠ
	{ 0x51, 0x315C, 0x315C },	// n ㅜ
	{ 0x52, 0x3161, 0x3161 }	// m ㅡ
};
static const int kLayoutCount = sizeof(kLayout) / sizeof(kLayout[0]);


// The 3-beolsik final (세벌식 최종, 3-91) layout on RenkuOS key codes, plain
// and with Shift: conjoining jamo -- the choseong, jungseong and jongseong
// keys are apart -- or the character the key types instead of the US one.
// 0 is "as on a US keyboard". In the comments ㄱ- is an initial, -ㄱ a final.
static const KeyJamo kSebeolsikLayout[] = {
	{ 0x11, 0x002A, 0x203B },	// ` *  ~ ※
	{ 0x12, 0x11C2, 0x11A9 },	// 1 -ㅎ  ! -ㄲ
	{ 0x13, 0x11BB, 0x11B0 },	// 2 -ㅆ  @ -ㄺ
	{ 0x14, 0x11B8, 0x11BD },	// 3 -ㅂ  # -ㅈ
	{ 0x15, 0x116D, 0x11B5 },	// 4 ㅛ  $ -ㄿ
	{ 0x16, 0x1172, 0x11B4 },	// 5 ㅠ  % -ㄾ
	{ 0x17, 0x1163, 0x003D },	// 6 ㅑ  ^ =
	{ 0x18, 0x1168, 0x201C },	// 7 ㅖ  & “
	{ 0x19, 0x1174, 0x201D },	// 8 ㅢ  * ”
	{ 0x1a, 0x116E, 0x0027 },	// 9 ㅜ  ( '
	{ 0x1b, 0x110F, 0x007E },	// 0 ㅋ-  ) ~
	{ 0x1c, 0x0029, 0x003B },	// - )  _ ;
	{ 0x1d, 0x003E, 0x0000 },	// = >  +
	{ 0x27, 0x11BA, 0x11C1 },	// q -ㅅ  Q -ㅍ
	{ 0x28, 0x11AF, 0x11C0 },	// w -ㄹ  W -ㅌ
	{ 0x29, 0x1167, 0x11AC },	// e ㅕ  E -ㄵ
	{ 0x2a, 0x1162, 0x11B6 },	// r ㅐ  R -ㅀ
	{ 0x2b, 0x1165, 0x11B3 },	// t ㅓ  T -ㄽ
	{ 0x2c, 0x1105, 0x0035 },	// y ㄹ-  Y 5
	{ 0x2d, 0x1103, 0x0036 },	// u ㄷ-  U 6
	{ 0x2e, 0x1106, 0x0037 },	// i ㅁ-  I 7
	{ 0x2f, 0x110E, 0x0038 },	// o ㅊ-  O 8
	{ 0x30, 0x1111, 0x0039 },	// p ㅍ-  P 9
	{ 0x31, 0x0028, 0x0025 },	// [ (  { %
	{ 0x32, 0x003C, 0x002F },	// ] <  } /
	{ 0x33, 0x003A, 0x005C },	// backslash :  bar backslash
	{ 0x3c, 0x11BC, 0x11AE },	// a -ㅇ  A -ㄷ
	{ 0x3d, 0x11AB, 0x11AD },	// s -ㄴ  S -ㄶ
	{ 0x3e, 0x1175, 0x11B2 },	// d ㅣ  D -ㄼ
	{ 0x3f, 0x1161, 0x11B1 },	// f ㅏ  F -ㄻ
	{ 0x40, 0x1173, 0x1164 },	// g ㅡ  G ㅒ
	{ 0x41, 0x1102, 0x0030 },	// h ㄴ-  H 0
	{ 0x42, 0x110B, 0x0031 },	// j ㅇ-  J 1
	{ 0x43, 0x1100, 0x0032 },	// k ㄱ-  K 2
	{ 0x44, 0x110C, 0x0033 },	// l ㅈ-  L 3
	{ 0x45, 0x1107, 0x0034 },	// ; ㅂ-  : 4
	{ 0x46, 0x1110, 0x00B7 },	// ' ㅌ-  " ·
	{ 0x4c, 0x11B7, 0x11BE },	// z -ㅁ  Z -ㅊ
	{ 0x4d, 0x11A8, 0x11B9 },	// x -ㄱ  X -ㅄ
	{ 0x4e, 0x1166, 0x11BF },	// c ㅔ  C -ㅋ
	{ 0x4f, 0x1169, 0x11AA },	// v ㅗ  V -ㄳ
	{ 0x50, 0x116E, 0x003F },	// b ㅜ  B ?
	{ 0x51, 0x1109, 0x002D },	// n ㅅ-  N -
	{ 0x52, 0x1112, 0x0022 },	// m ㅎ-  M "
	{ 0x53, 0x0000, 0x002C },	// ,   < ,
	{ 0x54, 0x0000, 0x002E },	// .   > .
	{ 0x55, 0x1169, 0x0021 }	// / ㅗ  ? !
};
static const int kSebeolsikLayoutCount
	= sizeof(kSebeolsikLayout) / sizeof(kSebeolsikLayout[0]);

static const unsigned kFirstChoseong = 0x1100;
static const unsigned kFirstJungseong = 0x1161;
static const unsigned kFirstJongseong = 0x11A7;	// 0x11A8 is final 1

// Doubled initials typed as the same 3-beolsik key twice (choseong indices).
static const MedialPair kDoubleInitials[] = {
	{ 0, 0, 1 },		// ㄱㄱ ㄲ
	{ 3, 3, 4 },		// ㄷㄷ ㄸ
	{ 7, 7, 8 },		// ㅂㅂ ㅃ
	{ 9, 9, 10 },		// ㅅㅅ ㅆ
	{ 12, 12, 13 }		// ㅈㅈ ㅉ
};
static const int kDoubleInitialCount
	= sizeof(kDoubleInitials) / sizeof(kDoubleInitials[0]);

// Finals that 3-beolsik doubles as well (2-beolsik types them with Shift).
static const FinalPair kDoubleFinals[] = {
	{ 1, 0x3131, 2 },	// ㄱㄱ ㄲ
	{ 19, 0x3145, 20 }	// ㅅㅅ ㅆ
};
static const int kDoubleFinalCount
	= sizeof(kDoubleFinals) / sizeof(kDoubleFinals[0]);


unsigned
JamoForKey(unsigned key, bool shift)
{
	for (int i = 0; i < kLayoutCount; i++) {
		if (kLayout[i].key == key)
			return shift ? kLayout[i].shifted : kLayout[i].plain;
	}
	return 0;
}


unsigned
SebeolsikForKey(unsigned key, bool shift)
{
	for (int i = 0; i < kSebeolsikLayoutCount; i++) {
		if (kSebeolsikLayout[i].key == key) {
			return shift
				? kSebeolsikLayout[i].shifted : kSebeolsikLayout[i].plain;
		}
	}
	return 0;
}


bool
IsChoseong(unsigned jamo)
{
	return jamo >= kFirstChoseong && jamo <= 0x1112;
}


bool
IsJungseong(unsigned jamo)
{
	return jamo >= kFirstJungseong && jamo <= 0x1175;
}


bool
IsJongseong(unsigned jamo)
{
	return jamo > kFirstJongseong && jamo <= 0x11C2;
}


bool
IsConsonant(unsigned jamo)
{
	return jamo >= 0x3131 && jamo <= 0x314E;
}


bool
IsVowel(unsigned jamo)
{
	return jamo >= kFirstVowel && jamo <= 0x3163;
}


int
EncodeUTF8(unsigned codePoint, char* buffer)
{
	int length;
	if (codePoint < 0x80) {
		buffer[0] = (char)codePoint;
		length = 1;
	} else if (codePoint < 0x800) {
		buffer[0] = (char)(0xC0 | (codePoint >> 6));
		buffer[1] = (char)(0x80 | (codePoint & 0x3F));
		length = 2;
	} else if (codePoint < 0x10000) {
		buffer[0] = (char)(0xE0 | (codePoint >> 12));
		buffer[1] = (char)(0x80 | ((codePoint >> 6) & 0x3F));
		buffer[2] = (char)(0x80 | (codePoint & 0x3F));
		length = 3;
	} else {
		buffer[0] = (char)(0xF0 | (codePoint >> 18));
		buffer[1] = (char)(0x80 | ((codePoint >> 12) & 0x3F));
		buffer[2] = (char)(0x80 | ((codePoint >> 6) & 0x3F));
		buffer[3] = (char)(0x80 | (codePoint & 0x3F));
		length = 4;
	}
	buffer[length] = '\0';
	return length;
}


static int
InitialIndex(unsigned jamo)
{
	for (int i = 0; i < 19; i++) {
		if (kInitials[i] == jamo)
			return i;
	}
	return -1;
}


static int
FinalIndex(unsigned jamo)
{
	for (int i = 1; i < 28; i++) {
		if (kFinals[i] == jamo)
			return i;
	}
	return 0;
}


// #pragma mark - Composer


Composer::Composer()
{
	Reset();
}


void
Composer::Reset()
{
	fState.initial = -1;
	fState.medial = -1;
	fState.final = 0;
	fHistoryCount = 0;
}


bool
Composer::IsEmpty() const
{
	return fState.initial < 0 && fState.medial < 0 && fState.final == 0;
}


unsigned
Composer::Preedit() const
{
	if (fState.initial >= 0 && fState.medial >= 0) {
		return kSyllableBase
			+ (fState.initial * 21 + fState.medial) * 28 + fState.final;
	}
	if (fState.initial >= 0)
		return kInitials[fState.initial];
	if (fState.medial >= 0)
		return kFirstVowel + fState.medial;
	if (fState.final > 0)
		return kFinals[fState.final];
	return 0;
}


unsigned
Composer::Flush()
{
	unsigned syllable = Preedit();
	Reset();
	return syllable;
}


void
Composer::_Push()
{
	if (fHistoryCount == (int)(sizeof(fHistory) / sizeof(fHistory[0]))) {
		for (int i = 1; i < fHistoryCount; i++)
			fHistory[i - 1] = fHistory[i];
		fHistoryCount--;
	}
	fHistory[fHistoryCount++] = fState;
}


// Begins a new syllable: Backspace then walks back through `initial` alone
// to nothing.
void
Composer::_Start(int initial, int medial)
{
	Reset();
	_Push();
	if (initial >= 0 && medial >= 0) {
		fState.initial = initial;
		_Push();
		fState.medial = medial;
		return;
	}
	fState.initial = initial;
	fState.medial = medial;
}


unsigned
Composer::Input(unsigned jamo)
{
	if (IsConsonant(jamo)) {
		if (IsEmpty()) {
			_Push();
			fState.initial = InitialIndex(jamo);
			if (fState.initial < 0) {
				// ㄳ and the like cannot begin a syllable; stand alone
				fState.initial = -1;
				fHistoryCount = 0;
				return jamo;
			}
			return 0;
		}

		if (fState.initial < 0 || fState.medial < 0) {
			// a lone consonant or a lone vowel: it is done
			unsigned done = Flush();
			_Start(InitialIndex(jamo), -1);
			return done;
		}

		if (fState.final == 0) {
			int final = FinalIndex(jamo);
			if (final > 0) {
				_Push();
				fState.final = final;
				return 0;
			}
		} else {
			for (int i = 0; i < kFinalPairCount; i++) {
				if (kFinalPairs[i].first == fState.final
					&& kFinalPairs[i].second == jamo) {
					_Push();
					fState.final = kFinalPairs[i].compound;
					return 0;
				}
			}
		}

		unsigned done = Flush();
		_Start(InitialIndex(jamo), -1);
		return done;
	}

	if (!IsVowel(jamo))
		return 0;

	int medial = (int)(jamo - kFirstVowel);

	if (IsEmpty() || fState.medial < 0) {
		_Push();
		fState.medial = medial;
		return 0;
	}

	if (fState.final == 0) {
		for (int i = 0; i < kMedialPairCount; i++) {
			if (kMedialPairs[i].first == fState.medial
				&& kMedialPairs[i].second == medial) {
				_Push();
				fState.medial = kMedialPairs[i].compound;
				return 0;
			}
		}
		unsigned done = Flush();
		_Start(-1, medial);
		return done;
	}

	// A vowel after a final: the final (or the second half of a compound
	// one) becomes the next syllable's initial. 각 + ㅏ -> 가가, 갃 + ㅏ -> 각사.
	int keep = 0;
	unsigned moved = kFinals[fState.final];
	for (int i = 0; i < kFinalPairCount; i++) {
		if (kFinalPairs[i].compound == fState.final) {
			keep = kFinalPairs[i].first;
			moved = kFinalPairs[i].second;
			break;
		}
	}
	fState.final = keep;
	unsigned done = Flush();
	_Start(InitialIndex(moved), medial);
	return done;
}


unsigned
Composer::InputJaso(unsigned jamo)
{
	if (IsChoseong(jamo)) {
		int initial = (int)(jamo - kFirstChoseong);
		if (fState.initial >= 0 && fState.medial < 0 && fState.final == 0) {
			for (int i = 0; i < kDoubleInitialCount; i++) {
				if (kDoubleInitials[i].first == fState.initial
					&& kDoubleInitials[i].second == initial) {
					_Push();
					fState.initial = kDoubleInitials[i].compound;
					return 0;
				}
			}
		}
		if (IsEmpty()) {
			_Push();
			fState.initial = initial;
			return 0;
		}
		unsigned done = Flush();
		_Start(initial, -1);
		return done;
	}

	if (IsJungseong(jamo)) {
		int medial = (int)(jamo - kFirstJungseong);
		if (fState.final == 0) {
			if (fState.medial < 0) {
				_Push();
				fState.medial = medial;
				return 0;
			}
			for (int i = 0; i < kMedialPairCount; i++) {
				if (kMedialPairs[i].first == fState.medial
					&& kMedialPairs[i].second == medial) {
					_Push();
					fState.medial = kMedialPairs[i].compound;
					return 0;
				}
			}
		}
		// after a final, or a vowel that does not combine: a new syllable
		unsigned done = Flush();
		_Start(-1, medial);
		return done;
	}

	if (!IsJongseong(jamo))
		return 0;

	int final = (int)(jamo - kFirstJongseong);
	if (fState.final == 0) {
		if (fState.initial >= 0 && fState.medial >= 0) {
			_Push();
			fState.final = final;
			return 0;
		}
	} else {
		unsigned second = kFinals[final];
		for (int i = 0; i < kFinalPairCount; i++) {
			if (kFinalPairs[i].first == fState.final
				&& kFinalPairs[i].second == second) {
				_Push();
				fState.final = kFinalPairs[i].compound;
				return 0;
			}
		}
		for (int i = 0; i < kDoubleFinalCount; i++) {
			if (kDoubleFinals[i].first == fState.final
				&& kDoubleFinals[i].second == second) {
				_Push();
				fState.final = kDoubleFinals[i].compound;
				return 0;
			}
		}
	}

	// no syllable to end: the final stands alone, as a compatibility jamo
	unsigned done = Flush();
	_Push();
	fState.final = final;
	return done;
}


bool
Composer::Backspace()
{
	if (fHistoryCount > 0) {
		fState = fHistory[--fHistoryCount];
		return true;
	}
	if (!IsEmpty()) {
		Reset();
		return true;
	}
	return false;
}


}	// namespace koreanime
