#!/bin/sh
# Makes the package, koreanime-<version>-<arch>.hpkg, from what
# tools/cross-<arch>.sh left in dist/<arch>/.
#
#   tools/make-hpkg.sh <arch> [version]
#
# <arch> is arm64, x86_64 or x86_gcc2; the version defaults to the one in
# package/VERSION. Run on the build host from the repository root: the
# package is put together here and handed to the Linux build of RenkuOS's
# `package` tool in a container (any of them makes packages for every
# architecture). Writes dist/koreanime-<version>-<arch>.hpkg.
#
#   CONTAINER      the container  (default haiku-builder)
#   PACKAGE_TOOL   `package` in it (default: that of the arm64 build tree)
set -e

ARCH="$1"
VERSION="${2:-$(cat package/VERSION)}"
CONTAINER="${CONTAINER:-haiku-builder}"
PACKAGE_TOOL="${PACKAGE_TOOL:-/root/rmos/generated.arm64/objects/linux/arm64/release/tools/package/package}"

case "$ARCH" in
	arm64|x86_64|x86_gcc2) ;;
	*)
		echo "usage: $0 arm64|x86_64|x86_gcc2 [version]" >&2
		exit 1
		;;
esac
case "$VERSION" in
	*-*) ;;
	*)
		echo "$0: the version needs a revision, as in 1.2.0-1" >&2
		exit 1
		;;
esac

DIST="dist/$ARCH"
for f in KoreanIME KoreanIndicator koreanime-setup hanja.txt hanja.dic; do
	if [ ! -f "$DIST/$f" ]; then
		echo "$0: no $DIST/$f -- run tools/cross-$ARCH.sh first" >&2
		exit 1
	fi
done

NAME="koreanime-$VERSION-$ARCH.hpkg"
STAGE="$(mktemp -d "${TMPDIR:-/tmp}/koreanime-hpkg.XXXXXX")"
REMOTE="/tmp/koreanime-hpkg.$$"
trap 'rm -rf "$STAGE"; docker exec "$CONTAINER" rm -rf "$REMOTE" 2> /dev/null' EXIT

# the package's tree
D="$STAGE/root"
mkdir -p "$D/add-ons/input_server/methods" "$D/add-ons/koreanime" "$D/bin" \
	"$D/data/koreanime" "$D/boot/post-install" \
	"$D/documentation/packages/koreanime"
cp "$DIST/KoreanIME" "$D/add-ons/input_server/methods/KoreanIME"
cp "$DIST/KoreanIndicator" "$D/add-ons/koreanime/KoreanIndicator"
cp "$DIST/koreanime-setup" "$D/bin/koreanime-setup"
cp "$DIST/hanja.txt" "$DIST/hanja.dic" "$D/data/koreanime/"
cp package/post-install.sh "$D/boot/post-install/koreanime.sh"
cp LICENSE README.md README.ko.md "$D/documentation/packages/koreanime/"
find "$D" -type d -exec chmod 755 {} +
find "$D" -type f -exec chmod 644 {} +
chmod 755 "$D/add-ons/input_server/methods/KoreanIME" \
	"$D/add-ons/koreanime/KoreanIndicator" "$D/bin/koreanime-setup" \
	"$D/boot/post-install/koreanime.sh"

sed -e "s/@VERSION@/$VERSION/" -e "s/@PROVIDES_VERSION@/${VERSION%-*}/" \
	-e "s/@ARCH@/$ARCH/" package/PackageInfo.in > "$D/.PackageInfo"

# macOS's tar would add its extended attributes and ._ files
TAR_FLAGS=""
if tar --version 2> /dev/null | grep -q bsdtar; then
	TAR_FLAGS="--no-xattrs --no-mac-metadata"
fi
docker exec "$CONTAINER" mkdir -p "$REMOTE/root"
COPYFILE_DISABLE=1 tar cf - $TAR_FLAGS -C "$D" . \
	| docker exec -i "$CONTAINER" tar xf - --no-same-owner -C "$REMOTE/root"
# The Linux build of `package` reads file attributes from its build tree's
# attribute emulation, <generated>/attributes/<inode>/, which keeps the
# attributes of deleted files: a staged file that gets a reused inode would
# carry another file's type, signature or icon into the package. So the
# tool runs with a private copy of its libraries whose emulation uses an
# empty directory of this run: the package carries no file attributes, and
# the shared database is neither read nor changed. The path in the library
# is replaced by one of the same length.
LIBDIR="$(dirname "$PACKAGE_TOOL")/../../../../lib"
docker exec -i "$CONTAINER" sh -s "$LIBDIR" "$REMOTE" <<'EOS'
set -e
mkdir -p "$2/lib" && cp "$1"/*.so "$2/lib/"
old=$(grep -ao '/[[:alnum:]/._-]*/attributes' "$2/lib/libroot_build.so" | head -1)
new="$2/a"; while [ ${#new} -lt ${#old} ]; do new="${new}a"; done
[ -n "$old" ] && [ ${#new} -eq ${#old} ] || { echo "cannot redirect $old" >&2; exit 1; }
OLD=$old NEW=$new perl -0777 -pi -e 's/\Q$ENV{OLD}\E\0/$ENV{NEW}\0/' "$2/lib/libroot_build.so"
grep -q "$new" "$2/lib/libroot_build.so" && mkdir "$new"
EOS
docker exec "$CONTAINER" sh -c "
	set -e
	export LD_LIBRARY_PATH='$REMOTE/lib'
	cd '$REMOTE/root' && '$PACKAGE_TOOL' create -q '../$NAME'
	if '$PACKAGE_TOOL' list -a '../$NAME' | grep -q '^ *<'; then
		echo 'the package has file attributes:' >&2
		'$PACKAGE_TOOL' list -a '../$NAME' | grep -B1 '^ *<' >&2; exit 1
	fi"
docker cp "$CONTAINER:$REMOTE/$NAME" "dist/$NAME"

echo "dist/$NAME"
