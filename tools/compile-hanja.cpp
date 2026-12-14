/*
 * Copyright 2026 rainygirl. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * compile-hanja hanja.txt hanja.dic -- writes the binary form of the Hanja
 * dictionary that the input method reads (see CompileHanja() in
 * src/Hanja.h). Runs on the build machine; the output is the same on every
 * architecture.
 *
 *   c++ -Isrc -o compile-hanja tools/compile-hanja.cpp src/Hanja.cpp \
 *       src/Hangul.cpp
 */
#include <stdio.h>

#include "Hanja.h"


int
main(int argc, char** argv)
{
	if (argc != 3) {
		fprintf(stderr, "usage: %s hanja.txt hanja.dic\n", argv[0]);
		return 1;
	}
	if (!koreanime::CompileHanja(argv[1], argv[2])) {
		fprintf(stderr, "%s: cannot compile %s into %s\n", argv[0], argv[1],
			argv[2]);
		return 1;
	}
	return 0;
}
