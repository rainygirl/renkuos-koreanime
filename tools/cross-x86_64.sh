#!/bin/sh
# Cross-builds the x86_64 add-on, indicator and setup tool with gcc 13 and a
# RenkuOS x86_64 sysroot (system headers, private headers and libraries), as
# found in the haiku-chromium container.
#
#   tools/cross-x86_64.sh [sysroot] [g++]
#
# Run from the repository root; writes dist/x86_64/. The input method is not
# linked against input_server (the sysroot has no servers): its
# BInputServerMethod symbols are left for input_server to provide when it
# loads the add-on.
set -e

Y="${1:-/root/sysroot-x64}"
CXX="${2:-/root/gen-x64/cross-tools-x86_64/bin/x86_64-unknown-haiku-g++}"
H="$Y/boot/system/develop/headers"
OUT=dist/x86_64

FLAGS="--sysroot=$Y -O2 -Wall -Wno-multichar -fPIC -Isrc
	-I$H/private/locale -I$H/private/shared"
LINK="--sysroot=$Y -Wl,--hash-style=both -L$Y/boot/system/develop/lib
	-L$Y/boot/system/lib"

mkdir -p "$OUT" build/x86_64
for f in Hangul Hanja HanjaWindow KoreanInputMethod KoreanSetup \
		KoreanIndicator; do
	$CXX -c src/$f.cpp $FLAGS -o build/x86_64/$f.o
done

$CXX -shared -o "$OUT/KoreanIME" -Wl,-soname,KoreanIME $LINK \
	build/x86_64/Hangul.o build/x86_64/Hanja.o build/x86_64/HanjaWindow.o \
	build/x86_64/KoreanInputMethod.o -lbe
$CXX -shared -o "$OUT/KoreanIndicator" -Wl,-soname,KoreanIndicator $LINK \
	-Wl,--no-undefined build/x86_64/KoreanIndicator.o -lbe -lroot
$CXX -o "$OUT/koreanime-setup" $LINK build/x86_64/KoreanSetup.o -lbe

# the Hanja dictionary: data/koreanime/hanja.txt in the package, and its
# binary form, hanja.dic, made with the build machine's own compiler
cp data/hanja.txt "$OUT/hanja.txt"
${HOST_CXX:-c++} -O2 -Wall -Isrc -o build/compile-hanja tools/compile-hanja.cpp \
	src/Hanja.cpp src/Hangul.cpp
build/compile-hanja data/hanja.txt "$OUT/hanja.dic"

# the end-to-end test tools (test/e2e.sh -b dist/x86_64/test), not
# packaged; KeyInject leaves BInputServerDevice to input_server, as above
mkdir -p "$OUT/test"
for f in KeyInject keyinj KeyTarget; do
	$CXX -c test/keyinject/$f.cpp $FLAGS -o build/x86_64/$f.o
done
$CXX -shared -o "$OUT/test/KeyInject" -Wl,-soname,KeyInject $LINK \
	build/x86_64/KeyInject.o -lbe
$CXX -o "$OUT/test/keyinj" $LINK build/x86_64/keyinj.o -lbe
$CXX -o "$OUT/test/KeyTarget" $LINK build/x86_64/KeyTarget.o -lbe

ls -l "$OUT"
