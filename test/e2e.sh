#!/bin/sh
# End-to-end tests of the installed input method: real key presses, through
# input_server, into a real application.
#
#   test/e2e.sh [-b <dir>] [-S]                        on the RenkuOS machine
#   test/e2e.sh <user@host> [-p <port>] [-i <key>] [-o <ssh option>]...
#               [-b <dir>] [-S]                         from another machine
#
# -b <dir>  KeyInject, keyinj and KeyTarget already built (tools/cross-*.sh
#           leave them in dist/<arch>/test); without it they are built on
#           the RenkuOS machine with its own compiler (test/keyinject).
# -S        also leave a screenshot of the Hanja list (e2e-hanja-list.png
#           in the current folder), to check where the list opens by eye.
#
# The koreanime package (or make install) must be installed and Korean the
# preferred language. Over ssh the tests are copied to a temporary folder
# there and run as with no host; nothing else is needed on this machine.
#
# What it does on the RenkuOS machine:
#  - installs the KeyInject device add-on in
#    ~/config/non-packaged/add-ons/input_server/devices and restarts
#    input_server (as the post-install script does: koreanime-setup
#    --hold-add-ons, then kill), with the input method's own settings and
#    Hanja choices moved aside, so that it types 2-beolsik and learns from
#    nothing;
#  - types into KeyTarget (test/keyinject/KeyTarget.cpp), which writes its
#    text to a file, and compares;
#  - and at the end, whatever happens, removes the device, puts the
#    settings back and restarts input_server again.
#
# Prints a PASS or FAIL line for each scenario; exits with 1 when one
# failed.

HOST=""
PORT=""
KEY=""
SSH_OPTIONS=""
BIN=""
SHOTS=0
LOCAL=0
while [ $# -gt 0 ]; do
	case "$1" in
		-p) PORT="$2"; shift 2 ;;
		-i) KEY="$2"; shift 2 ;;
		-o) SSH_OPTIONS="$SSH_OPTIONS -o $2"; shift 2 ;;
		-b) BIN="$2"; shift 2 ;;
		-S) SHOTS=1; shift ;;
		--local) LOCAL=1; shift ;;
		-h|--help) sed -n '2,33p' "$0"; exit 0 ;;
		-*) echo "e2e.sh: unknown option $1" >&2; exit 2 ;;
		*) HOST="$1"; shift ;;
	esac
done

HERE="$(cd "$(dirname "$0")" && pwd)"


# --- over ssh: copy the tests there and run them there --------------------

if [ -n "$HOST" ] && [ $LOCAL -eq 0 ]; then
	set -- -o BatchMode=yes -o ConnectTimeout=10
	[ -n "$PORT" ] && set -- "$@" -p "$PORT"
	[ -n "$KEY" ] && set -- "$@" -i "$KEY" -o IdentitiesOnly=yes
	# shellcheck disable=SC2086
	set -- "$@" $SSH_OPTIONS
	DIR=$(ssh "$@" "$HOST" 'mktemp -d /tmp/koreanime-e2e.XXXXXX') || exit 2
	STAGE=$(mktemp -d "${TMPDIR:-/tmp}/koreanime-e2e.XXXXXX") || exit 2
	trap 'rm -rf "$STAGE"; ssh "$@" "$HOST" "rm -rf $DIR"' EXIT
	trap 'exit 2' INT TERM HUP

	mkdir -p "$STAGE/keyinject"
	cp "$HERE/e2e.sh" "$STAGE/"
	cp "$HERE/keyinject/"*.cpp "$HERE/keyinject/Makefile" "$STAGE/keyinject/"
	REMOTE_ARGS="--local"
	if [ -n "$BIN" ]; then
		mkdir -p "$STAGE/bin"
		cp "$BIN/KeyInject" "$BIN/keyinj" "$BIN/KeyTarget" "$STAGE/bin/" \
			|| exit 2
		REMOTE_ARGS="$REMOTE_ARGS -b $DIR/bin"
	fi
	[ $SHOTS -eq 1 ] && REMOTE_ARGS="$REMOTE_ARGS -S"
	# macOS's tar would add its extended attributes and ._ files
	TAR_FLAGS=""
	if tar --version 2> /dev/null | grep -q bsdtar; then
		TAR_FLAGS="--no-xattrs --no-mac-metadata"
	fi
	# shellcheck disable=SC2086
	COPYFILE_DISABLE=1 tar cf - $TAR_FLAGS -C "$STAGE" . \
		| ssh "$@" "$HOST" "tar xmf - -C $DIR" || exit 2

	ssh "$@" "$HOST" "cd $DIR && sh ./e2e.sh $REMOTE_ARGS"
	STATUS=$?
	if [ $SHOTS -eq 1 ]; then
		ssh "$@" "$HOST" "cat $DIR/e2e-hanja-list.png" \
			> e2e-hanja-list.png 2> /dev/null \
			&& echo "screenshot: e2e-hanja-list.png" \
			|| rm -f e2e-hanja-list.png
	fi
	exit $STATUS
fi


# --- on the RenkuOS machine ------------------------------------------------

INPUT_SERVER=/boot/system/servers/input_server
DEVICES="$HOME/config/non-packaged/add-ons/input_server/devices"
DEVICE="$DEVICES/KeyInject"
SETTINGS="$HOME/config/settings/koreanime"
SAVED_FILES="settings hanja_choices"

# the package's koreanime-setup, or the first one that knows --hold-add-ons
# (an old one from make install may come first in PATH)
SETUP=""
for setup in /boot/system/bin/koreanime-setup \
		"$(command -v koreanime-setup 2> /dev/null)"; do
	if [ -x "$setup" ] && "$setup" --help 2> /dev/null | grep -q hold-add-ons
	then
		SETUP="$setup"
		break
	fi
done
if [ -z "$SETUP" ]; then
	echo "e2e.sh: no koreanime-setup with --hold-add-ons: install koreanime" \
		"first" >&2
	exit 2
fi
case "$("$SETUP" --status 2> /dev/null | sed -n 's/^language *//p')" in
	ko|ko_*|ko-*) ;;
	*)
		echo "e2e.sh: Korean is not the preferred language" >&2
		exit 2
		;;
esac
if [ -e "$DEVICE" ]; then
	echo "e2e.sh: $DEVICE is there already; not touching it" >&2
	exit 2
fi

WORK=$(mktemp -d /tmp/koreanime-e2e-run.XXXXXX) || exit 2
OUT="$WORK/text"
TARGET=""
INSTALLED=0
FAILED=0

if [ -z "$BIN" ]; then
	echo "building the test tools"
	make -s -C "$HERE/keyinject" OUT="$WORK" > "$WORK/build.log" 2>&1 || {
		cat "$WORK/build.log" >&2
		rm -rf "$WORK"
		exit 2
	}
	BIN="$WORK"
fi
KEYINJ="$BIN/keyinj"


# (no awk: not every RenkuOS image has it)
input_server_team()
{
	ps | sed -n "s|^$INPUT_SERVER  *\([0-9][0-9]*\) .*|\1|p"
}


# Stops input_server's add-on monitor and kills it, as the post-install
# script does, runs "$@" in between, and waits for app_server's new one.
restart_input_server()
{
	old=$("$SETUP" --hold-add-ons 2> /dev/null)
	if [ -z "$old" ]; then
		echo "e2e.sh: cannot hold input_server's add-ons" >&2
		"$@"
		return 1
	fi
	"$@"
	kill -KILL "$old"
	tries=0
	while [ $tries -lt 100 ]; do
		new=$(input_server_team)
		[ -n "$new" ] && [ "$new" != "$old" ] && break
		sleep 0.1
		tries=$((tries + 1))
	done
	[ -n "$new" ] && [ "$new" != "$old" ]
}


install_device()
{
	mkdir -p "$DEVICES"
	cp "$BIN/KeyInject" "$DEVICE"
	for f in $SAVED_FILES; do
		[ -e "$SETTINGS/$f" ] && mv "$SETTINGS/$f" "$WORK/saved-$f"
	done
	INSTALLED=1
}


remove_device()
{
	rm -f "$DEVICE"
	for f in $SAVED_FILES; do
		rm -f "$SETTINGS/$f" "$SETTINGS/$f.new"
		[ -e "$WORK/saved-$f" ] && mv "$WORK/saved-$f" "$SETTINGS/$f"
	done
}


# Ends KeyTarget (with signal $1, TERM by default) and waits until it is
# gone.
stop_target()
{
	if [ -n "$TARGET" ]; then
		kill "-${1:-TERM}" "$TARGET" 2> /dev/null
		tries=0
		while kill -0 "$TARGET" 2> /dev/null && [ $tries -lt 50 ]; do
			sleep 0.1
			tries=$((tries + 1))
		done
	fi
	TARGET=""
}


cleanup()
{
	trap '' INT TERM HUP
	stop_target
	if [ $INSTALLED -eq 1 ]; then
		# the input method saves Hanja choices 2 s after a pick
		sleep 3
		if restart_input_server remove_device; then
			echo "removed KeyInject, input_server restarted"
		else
			echo "removed KeyInject"
		fi
		INSTALLED=0
	fi
	rm -rf "$WORK"
}
trap cleanup EXIT
trap 'exit 2' INT TERM HUP


start_target()
{
	stop_target
	rm -f "$OUT"
	# started from a subshell, so that it is not a job of this shell (which
	# would report its death)
	TARGET=$( ("$BIN/KeyTarget" "$OUT" > /dev/null 2>&1 & echo $!) )
	tries=0
	while [ ! -e "$OUT" ] && [ $tries -lt 50 ]; do
		sleep 0.1
		tries=$((tries + 1))
	done
	# the window is activated and its text view focused
	sleep 1
}


text()
{
	cat "$OUT" 2> /dev/null
}


type_keys()
{
	"$KEYINJ" "$@" || exit 2
	sleep 0.7
}


check()
{
	name="$1"
	expected="$2"
	got=$(text)
	if [ "$got" = "$expected" ]; then
		echo "PASS  $name: \"$got\""
	else
		echo "FAIL  $name: \"$got\", expected \"$expected\""
		FAILED=1
	fi
}


# Korean mode: Shift+Space when the method types English (it starts in
# English after input_server starts).
korean_mode()
{
	start_target
	type_keys r k
	if [ "$(text)" != "가" ]; then
		start_target
		type_keys S-spc r k
	fi
	if [ "$(text)" != "가" ]; then
		echo "FAIL  the input method does not type Korean: \"$(text)\""
		exit 1
	fi
}


echo "installing KeyInject, restarting input_server"
restart_input_server install_device || exit 2
"$KEYINJ" -w 20 || exit 2
# the input method selects itself a moment after input_server starts
sleep 4

korean_mode

# 1. The word chosen from the list replaces the word, once: 1.1.0 left
#    "언어언어" in BTextView.
start_target
type_keys d j s d j f9 1
check "1 언어, F9, 1" "言語"

# Esc keeps the Hangul.
start_target
type_keys d j s d j f9 esc
check "1b 언어, F9, Esc" "언어"

# 2. A list left open in an application that went away is dropped: what is
#    typed into the next one is just that.
start_target
type_keys d j s d j f9
stop_target KILL
start_target
type_keys r k s
check "2 list open, application killed, typed again" "간"

# 3. Learning: the Hanja picked comes first the next time.
start_target
type_keys d j s d j f9 2
check "3a 언어, F9, 2" "諺語"
start_target
type_keys d j s d j f9 1
check "3b 언어, F9, 1 after picking 諺語" "諺語"
sleep 3
if grep -q "^언어	諺語\$" "$SETTINGS/hanja_choices" 2> /dev/null; then
	echo "PASS  3c the choice saved in $SETTINGS/hanja_choices"
else
	echo "FAIL  3c no \"언어	諺語\" in $SETTINGS/hanja_choices"
	FAILED=1
fi

# ... and after input_server starts again, read back from that file.
stop_target
if restart_input_server true && "$KEYINJ" -w 20; then
	sleep 4
	korean_mode
	start_target
	type_keys d j s d j f9 1
	check "3d the same after input_server restarted" "諺語"
else
	echo "FAIL  3d input_server did not come back"
	FAILED=1
fi

# 4. Where the list opens: only a screenshot, to look at.
if [ $SHOTS -eq 1 ]; then
	start_target
	type_keys d j s d j f9
	sleep 1
	# (screenshot's exit status says nothing: look for the file)
	rm -f "$PWD/e2e-hanja-list.png"
	command -v screenshot > /dev/null 2>&1 \
		&& screenshot -s "$PWD/e2e-hanja-list.png" > /dev/null 2>&1
	if [ -s "$PWD/e2e-hanja-list.png" ]; then
		echo "SHOT  4 the Hanja list under 언어: $PWD/e2e-hanja-list.png"
	else
		echo "SHOT  4 no screenshot (is there a screenshot command?)"
	fi
	type_keys esc
fi

stop_target
exit $FAILED
