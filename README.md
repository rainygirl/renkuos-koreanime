# Korean IME for RenkuOS

[English](README.md) | [한국어](README.ko.md)

A Korean input method (2-beolsik 두벌식 or 3-beolsik final 세벌식 최종, with
Hanja conversion) for RenkuOS. Type Hangul
in RenkuOS applications, in Terminal and in R Chromium, where web pages get
proper composition events (`KeyboardEvent.isComposing`). Installing it also
switches the system to Korean.

<img src="docs/terminal.png" alt="Composing in place in Terminal" width="560"> <img src="docs/deskbar.png" alt="The Deskbar indicator" width="136">

## Install with pkgman

| RenkuOS | Commands |
| --- | --- |
| 32-bit x86 (x86_gcc2) | `pkgman add-repo https://pkgman.rainygirl.com/x86_gcc2`<br>`pkgman install koreanime` |
| x86_64 | `pkgman add-repo https://pkgman.rainygirl.com/x86_64`<br>`pkgman install koreanime` |
| arm64 | `pkgman add-repo https://pkgman.rainygirl.com/arm64`<br>`pkgman install koreanime` |

That is all. Afterwards:

- the interface language and formatting switch to Korean (ko, ko_KR), unless
  the system already uses Korean;
- the input method turns itself on, now and after every boot, as long as
  Korean is the first preferred language. Deskbar shows
  **A** while you type English and **가** while you type Korean, sized for
  the screen (sharp on HiDPI too). It takes the place of the system's small
  input method icon.

Or with one command, which picks the repository for the architecture by itself ([how it works](https://github.com/rainygirl/renkuos-rappmarket#install-with-one-command)):

```sh
curl -fsSL https://raw.githubusercontent.com/rainygirl/renkuos-rappmarket/main/install.sh | sh -s -- koreanime
```

## Typing Korean

| | |
| --- | --- |
| Korean / English | the **한/영** key, a tap of the **right Alt** key, or **Shift+Space** |
| Layout | **두벌식** (standard 2-beolsik; Shift gives ㅃ ㅉ ㄸ ㄲ ㅆ ㅒ ㅖ) or **세벌식 최종** (3-beolsik final, 3-91), chosen in the Deskbar menu |
| Backspace | takes back the last jamo of the syllable being typed |
| Hanja | the **한자** key or **F9** after a word; see below |
| Mode menu | click the Deskbar icon |

### Layouts

Click the Deskbar icon and pick **두벌식** or **세벌식 최종**. The choice is
kept in `~/config/settings/koreanime/settings` and survives reboots.

세벌식 최종 has separate keys for initial and final consonants, so a final
never moves on to the next syllable (각 + ㅏ stays 각ㅏ). Type a doubled
initial (ㄲ ㄸ ㅃ ㅆ ㅉ) by pressing its key twice; compound finals have keys
of their own or are typed as two finals (ㄹ + ㄱ = ㄺ). Digits are on Shift
with the right-hand keys -- Shift+J K L ; give 1-4, Shift+Y U I O P 5-9 and
Shift+H 0 -- and the number row gives vowels and finals.

### Hanja (漢字)

Press **한자** (on Korean keyboards) or **F9** right after typing a word.
The input method looks up the word -- what it typed since the cursor last
moved, up to eight syllables, and the syllable being composed -- and lists
the Hanja for the longest end of it that the dictionary knows, then for each
shorter end. The list opens under the word, or at the bottom of the screen
in programs that do not say where the cursor is (Terminal).

| | |
| --- | --- |
| Up / Down, 한자, F9 | previous / next candidate |
| Left / Right, Page Up / Page Down | previous / next page of nine |
| 1-9 | take that candidate of the page |
| Enter, Space | take the highlighted candidate |
| Esc, Backspace | close the list, keep the Hangul |
| any other key | keep the Hangul, then type as usual |

The Hanja you pick for a word comes first the next time you convert that
word. The input method remembers the last 2000 words in
`~/config/settings/koreanime/hanja_choices` (a line "word, tab, Hanja" for
each; delete the file to forget them all).

Only text typed with this input method since the last click, cursor key,
space or punctuation can be converted: the input method cannot read text
that is already in the document.

**Alt+Space** is RenkuOS's own shortcut for switching input methods. If Korean
stops working, press Alt+Space once to bring this one back.

## Where it works

- **Everywhere you type**: the syllable is composed in place, at the
  cursor, with no separate window -- in RenkuOS applications (StyledEdit,
  Mail, the Tracker and everything built on BTextView), in Terminal and in
  applications that do not support input methods.
- **R Chromium** 154.0.8036.0-18 and later (x86_64, arm64), and
  rchromium_x86 114.0.5735.199-18 and later (32-bit x86): pages see
  compositionstart / compositionupdate / compositionend, and keydown with
  `isComposing` and key "Process", as in Chrome on other systems. Enter after
  a syllable sends the whole text, without the doubled last character some
  chat sites show elsewhere.

## Language

```sh
koreanime-setup --status     # current language and formatting
koreanime-setup --english    # back to English
koreanime-setup              # Korean again
```

`--english` keeps the Korean settings it replaces (the preferred languages
and the formatting, in `~/config/settings/koreanime/previous_locale`), and
`koreanime-setup` brings them back as they were. Switching a system that
did not use Korean keeps formatting that is already Korean (ko, ko_KR, ...)
and otherwise picks ko_KR.

The input method follows the first preferred language in the Locale
preferences: choosing Korean selects it at once, choosing another language
gives the keyboard back to the keymap. In another language it stays in the
Deskbar's input method menu.

An image for every language can ship the package with an empty file
`/boot/system/settings/koreanime/keep_locale`: then installing it leaves the
system language alone.

## Install from source

On the RenkuOS machine (on 32-bit x86 with the default gcc2 compiler):

```sh
make install       # the input method, the Hanja dictionary and koreanime-setup, for this user
make uninstall
make test          # the composer's and the Hanja lookup's tests
```

`test/e2e.sh` tests the installed input method end to end: it adds a test
keyboard device to input_server for a while (test/keyinject), types into a
small test application and checks the text -- a Hanja conversion, a list
left open in an application that quit, the remembered choice. Run it on the
RenkuOS machine, or from another one over ssh
(`test/e2e.sh user@host [-p port] [-i key] [-b dist/<arch>/test]`); it
removes the device and restarts input_server when it is done.

### Packages

The packages are cross-built on a Linux or macOS host with Docker, in
containers that hold a RenkuOS build tree for each architecture (see the
top of each script for the paths it expects):

```sh
tools/cross-arm64.sh        # or cross-x86_64.sh, cross-x86_gcc2.sh: dist/<arch>/
tools/make-hpkg.sh arm64    # dist/koreanime-<version>-arm64.hpkg
```

`make-hpkg.sh <arch> [version]` lays out the package -- the input method,
the Deskbar indicator, koreanime-setup, the Hanja dictionary, the
post-install script (`package/post-install.sh`) and this documentation --
fills in `package/PackageInfo.in` and runs RenkuOS's `package` tool (its
Linux build, in the container named by `CONTAINER`, at `PACKAGE_TOOL`). The
version comes from `package/VERSION` unless given.

## AI disclosure

Parts of this input method were developed with the assistance of AI coding
tools (Anthropic's Claude). All code has been reviewed and tested by the
author.

## License

MIT.

The Hanja dictionary, `data/hanja.txt`, is libhangul's `data/hanja/hanja.txt`
(https://github.com/libhangul/libhangul, commit 717409c), unchanged:
Copyright (c) 2005, 2006 Choe Hwanjin, under the 3-clause BSD license printed
at the top of the file and in [LICENSE](LICENSE). (libhangul itself is LGPL;
none of its code is used here.) The package and `make install` also put
`hanja.dic` beside it: the same dictionary in a binary form
(`tools/compile-hanja.cpp`) that the input method searches by reading only
the few bytes it needs, without parsing; it falls back on `hanja.txt` when
there is none.
