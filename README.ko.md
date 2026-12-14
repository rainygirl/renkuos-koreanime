# RenkuOS 한국어 입력기

[English](README.md) | [한국어](README.ko.md)

RenkuOS용 한국어 입력기(두벌식, 세벌식 최종, 한자 변환)입니다. RenkuOS 응용 프로그램, 터미널,
R Chromium에서 한글을 입력할 수 있으며, R Chromium에서는 웹 페이지가 조합
이벤트(`KeyboardEvent.isComposing`)를 제대로 받습니다. 설치하면 시스템 언어도
한국어로 바뀝니다.

<img src="docs/terminal.png" alt="터미널에서 그 자리에 조합" width="560"> <img src="docs/deskbar.png" alt="Deskbar 표시기" width="136">

## pkgman으로 설치

| RenkuOS | 명령 |
| --- | --- |
| 32비트 x86 (x86_gcc2) | `pkgman add-repo https://pkgman.rainygirl.com/x86_gcc2`<br>`pkgman install koreanime` |
| x86_64 | `pkgman add-repo https://pkgman.rainygirl.com/x86_64`<br>`pkgman install koreanime` |
| arm64 | `pkgman add-repo https://pkgman.rainygirl.com/arm64`<br>`pkgman install koreanime` |

이것으로 끝입니다. 설치하면:

- 표시 언어와 형식 규칙이 한국어(ko, ko_KR)로 바뀝니다. 이미 한국어인
  시스템은 그대로 둡니다.
- 입력기가 바로, 그리고 부팅할 때마다 스스로 켜집니다(첫 선호 언어가
  한국어일 때). 영문을 입력할 때는
  Deskbar에 **A**, 한글을 입력할 때는 **가**가 보입니다. 이 아이콘은 화면
  배율에 맞춰 그려지므로 고해상도(HiDPI) 화면에서도 선명하며, 시스템의 작은
  입력기 아이콘을 대신합니다.

또는 명령 한 줄로 설치할 수도 있습니다. 아키텍처에 맞는 저장소를 알아서 고릅니다([설명](https://github.com/rainygirl/renkuos-rappmarket/blob/main/README.ko.md)):

```sh
curl -fsSL https://raw.githubusercontent.com/rainygirl/renkuos-rappmarket/main/install.sh | sh -s -- koreanime
```

## 한글 입력하기

| | |
| --- | --- |
| 한글 / 영문 전환 | **한/영** 키, **오른쪽 Alt** 한 번 누르기, 또는 **Shift+Space** |
| 자판 | **두벌식**(표준 두벌식. Shift로 ㅃ ㅉ ㄸ ㄲ ㅆ ㅒ ㅖ) 또는 **세벌식 최종**(3-91). Deskbar 메뉴에서 고릅니다 |
| Backspace | 조합 중인 글자의 마지막 자모를 지웁니다 |
| 한자 | 낱말 뒤에서 **한자** 키 또는 **F9**. 아래 참고 |
| 모드 메뉴 | Deskbar 아이콘을 누릅니다 |

### 자판

Deskbar 아이콘을 눌러 **두벌식**이나 **세벌식 최종**을 고릅니다. 고른 자판은
`~/config/settings/koreanime/settings`에 저장되어 다시 부팅해도 유지됩니다.

세벌식 최종은 초성과 종성 키가 따로 있어서 종성이 다음 글자로 넘어가지
않습니다(각 + ㅏ는 각ㅏ). 된소리 초성(ㄲ ㄸ ㅃ ㅆ ㅉ)은 같은 키를 두 번
누르고, 겹받침은 전용 키를 쓰거나 받침 두 개로 칩니다(ㄹ + ㄱ = ㄺ). 숫자는
오른손 글쇠의 Shift에 있고(Shift+J K L ;이 1-4, Shift+Y U I O P가 5-9,
Shift+H가 0), 숫자 줄에서는 모음과 받침이 나옵니다.

### 한자 변환

낱말을 친 바로 뒤에 **한자** 키(한국어 키보드) 또는 **F9**를 누릅니다.
입력기가 낱말 -- 커서가 마지막으로 움직인 뒤 이 입력기로 친 글자(여덟
글자까지)와 조합 중인 글자 -- 을 사전에서 찾아, 사전에 있는 가장 긴 끝부분의
한자부터, 이어서 그보다 짧은 끝부분의 한자를 보여 줍니다. 목록은 낱말 아래에
뜨며, 커서 위치를 알려 주지 않는 프로그램(터미널)에서는 화면 아래쪽에
뜹니다.

| | |
| --- | --- |
| 위 / 아래, 한자, F9 | 이전 / 다음 후보 |
| 왼쪽 / 오른쪽, Page Up / Page Down | 이전 / 다음 쪽(아홉 개씩) |
| 1-9 | 그 쪽의 해당 후보로 바꾸기 |
| Enter, Space | 선택한 후보로 바꾸기 |
| Esc, Backspace | 목록을 닫고 한글 그대로 두기 |
| 그 밖의 키 | 한글 그대로 두고, 그 키를 평소처럼 입력 |

한 낱말에 고른 한자는 다음에 그 낱말을 바꿀 때 맨 앞에 나옵니다. 입력기는
마지막 2000개 낱말의 선택을 `~/config/settings/koreanime/hanja_choices`에
기억합니다(한 줄에 "낱말, 탭, 한자". 모두 잊게 하려면 이 파일을 지우십시오).

변환할 수 있는 것은 마지막으로 클릭하거나, 방향키·공백·문장 부호를 친 뒤에
이 입력기로 입력한 글자뿐입니다. 입력기는 문서에 이미 있는 글자를 읽을 수
없습니다.

**Alt+Space**는 입력기를 바꾸는 RenkuOS 자체 단축키입니다. 한글 입력이 되지
않으면 Alt+Space를 한 번 눌러 이 입력기로 돌아오십시오.

## 동작하는 곳

- **글자를 입력하는 모든 곳**: 별도의 입력 창 없이 커서 위치에서 글자가
  조합됩니다. RenkuOS 응용 프로그램(StyledEdit, Mail, Tracker 등
  BTextView를 쓰는 프로그램), 터미널, 입력기를 지원하지 않는 프로그램
  모두 같습니다.
- **R Chromium** 154.0.8036.0-18 이상(x86_64, arm64), rchromium_x86
  114.0.5735.199-18 이상(32비트 x86): 웹 페이지가 compositionstart /
  compositionupdate / compositionend와, `isComposing`이 켜지고 key가
  "Process"인 keydown을 다른 시스템의 Chrome과 똑같이 받습니다. 글자를
  조합하다 Enter를 누르면 마지막 글자가 두 번 들어가는 일 없이 전체가
  전송됩니다.

## 언어

```sh
koreanime-setup --status     # 지금 언어와 형식 규칙
koreanime-setup --english    # 영어로 되돌리기
koreanime-setup              # 다시 한국어로
```

`--english`는 바꾸기 전의 한국어 설정(선호 언어 목록과 형식 규칙)을
`~/config/settings/koreanime/previous_locale`에 남겨 두고, `koreanime-setup`은
그 설정을 그대로 되살립니다. 한국어가 아니던 시스템을 한국어로 바꿀 때 형식
규칙이 이미 한국어(ko, ko_KR 등)이면 그대로 두고, 아니면 ko_KR로 합니다.

입력기는 Locale 설정의 첫 선호 언어를 따릅니다. 한국어를 고르면 바로
선택되고, 다른 언어를 고르면 키보드가 기본 자판(keymap)으로 돌아갑니다.
다른 언어에서도 Deskbar의 입력기 메뉴에서 고를 수 있습니다.

여러 언어용 이미지에 이 패키지를 넣을 때는 빈 파일
`/boot/system/settings/koreanime/keep_locale`을 함께 넣으면, 설치해도
시스템 언어가 바뀌지 않습니다.

## 소스에서 설치

RenkuOS 기기에서(32비트 x86에서는 기본 gcc2 컴파일러로):

```sh
make install       # 입력기, 한자 사전, koreanime-setup을 이 사용자에게 설치
make uninstall
make test          # 조합기와 한자 찾기 테스트
```

`test/e2e.sh`는 설치된 입력기를 처음부터 끝까지 시험합니다. 잠시 input_server에
시험용 키보드 장치(test/keyinject)를 더하고, 작은 시험 프로그램에 글자를 쳐서
결과를 확인합니다 -- 한자 변환, 프로그램이 끝났을 때 열려 있던 목록, 기억한
선택. RenkuOS 기기에서 바로 돌리거나 다른 기기에서 ssh로 돌립니다
(`test/e2e.sh user@host [-p 포트] [-i 키] [-b dist/<arch>/test]`). 끝나면 장치를
지우고 input_server를 다시 시작합니다.

### 패키지

패키지는 Linux나 macOS 호스트에서 Docker로 크로스 빌드합니다. 아키텍처마다
RenkuOS 빌드 트리가 있는 컨테이너를 씁니다(각 스크립트 첫머리에 필요한 경로가
있습니다).

```sh
tools/cross-arm64.sh        # 또는 cross-x86_64.sh, cross-x86_gcc2.sh: dist/<arch>/
tools/make-hpkg.sh arm64    # dist/koreanime-<버전>-arm64.hpkg
```

`make-hpkg.sh <arch> [버전]`은 입력기, Deskbar 표시기, koreanime-setup, 한자
사전, 설치 후 스크립트(`package/post-install.sh`)와 이 문서로 패키지 트리를
만들고, `package/PackageInfo.in`을 채워 RenkuOS의 `package` 도구(`CONTAINER`
컨테이너 안의 Linux용 빌드, 경로는 `PACKAGE_TOOL`)로 묶습니다. 버전을 주지
않으면 `package/VERSION`을 씁니다.

## AI 사용 고지

이 입력기의 일부는 AI 코딩 도구(Anthropic Claude)의 도움을 받아
개발했습니다. 모든 코드는 작성자가 검토하고 테스트했습니다.

## 라이선스

MIT.

한자 사전 `data/hanja.txt`는 libhangul의 `data/hanja/hanja.txt`
(https://github.com/libhangul/libhangul, 커밋 717409c)를 고치지 않고 그대로
담은 것입니다. Copyright (c) 2005, 2006 Choe Hwanjin, 3조항 BSD 라이선스
(파일 첫머리와 [LICENSE](LICENSE)에 있음). libhangul 자체는 LGPL이지만 그
코드는 쓰지 않았습니다. 패키지와 `make install`은 그 옆에 `hanja.dic`도
둡니다. 같은 사전을 이진 형식으로 바꾼 것으로(`tools/compile-hanja.cpp`),
입력기는 필요한 몇 바이트만 읽어 구문 분석 없이 찾습니다. 이 파일이 없으면
`hanja.txt`를 씁니다.
