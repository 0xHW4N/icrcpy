<div align="center">

<img src="docs/images/icon.png" width="112" alt="icrcpy 아이콘">

# icrcpy

**탈옥한 iPhone을 Windows PC에서 보고 조작하는 프로그램**

[다운로드](../../releases/latest) · [설치](#설치) · [사용법](#사용법) · [문제 해결](#문제-해결) · [English](README.md)

</div>

Android의 scrcpy처럼, iPhone 화면을 PC 창에 띄우고 마우스와 키보드로 조작합니다. USB로 연결합니다.

- **빠른 반응:** 화면 지연 약 21ms, 터치 반응 약 80ms <sub>(iPhone 8에서 잰 중앙값)</sub>
- **마우스와 키보드:** 터치, 스크롤, 한글 입력
- **클립보드 공유:** Ctrl+C / Ctrl+V로 PC와 iPhone 사이에 글자 복사
- **버튼:** 항상 위에 표시, 스크린샷, 홈, 잠그기·깨우기
- **설정:** 한국어와 영어, 라이트와 다크 테마

<div align="center">
<img src="docs/images/windows.png" width="800" alt="iPhone 홈 화면이 나온 icrcpy 창과 라이트, 다크 테마의 설정 화면">
</div>

## 필요한 것

| | |
|---|---|
| **iPhone** | rootless 탈옥, iOS 15 이상, 설치에 쓸 OpenSSH |
| **PC** | Windows 11 (64비트), Apple 기기 드라이버 (Microsoft Store의 "Apple 기기" 앱이나 iTunes에 들어 있음) |
| **연결** | USB 케이블 |

> [!IMPORTANT]
> **iPhone 8**(iOS 16.7.11)과 **iPhone XS**(iOS 18.6)에서 확인했습니다. 다른 기기나 iOS에서는 동작하지 않을 수 있습니다.

## 설치

[Releases](../../releases/latest)에서 `.deb`와 `icrcpy.exe`를 받습니다. 두 파일의 버전이 같아야 합니다.

### 1. iPhone

`.deb` 파일을 iPhone으로 옮긴 뒤, 파일이 있는 폴더에서 root로 설치합니다.

```bash
dpkg -i icrcpy_0.2.0_iphoneos-arm64.deb
```

설치하면 바로 실행됩니다. 재부팅이나 respring은 필요 없습니다.

### 2. PC

설치 없이 `icrcpy.exe`를 실행하면 USB로 연결된 iPhone에 자동으로 연결됩니다. iPhone에 "이 컴퓨터를 신뢰하겠습니까?"가 나오면 신뢰를 누릅니다.

서명하지 않은 프로그램이라 Windows가 처음 실행을 막을 수 있습니다. 직접 받은 파일이 맞다면 `추가 정보 → 실행`을 누릅니다.

## 사용법

### 버튼

| 버튼 | 하는 일 |
|---|---|
| 핀 | 창을 항상 위에 둡니다. |
| 카메라 | iPhone 화면을 PNG로 저장합니다. 기본 위치는 `사진\icrcpy`입니다. |
| 홈 | 홈으로 갑니다. 두 번 누르면 앱 전환입니다. |
| 자물쇠 | 화면을 끄고 잠급니다. 꺼져 있으면 켜고 잠금을 풉니다. |
| 톱니바퀴 | 설정을 열고 닫습니다. |

### 마우스와 키보드

| 입력 | 하는 일 |
|---|---|
| 왼쪽 버튼 | 터치, 끌기 |
| 휠 | 스크롤 |
| 오른쪽 버튼 | 홈 (설정에서 스크린샷으로 바꿀 수 있음) |
| <kbd>Ctrl</kbd>+<kbd>C</kbd> / <kbd>Ctrl</kbd>+<kbd>V</kbd> | 복사 / 붙여넣기 |
| <kbd>한/영</kbd> | iPhone의 입력 언어 전환 |
| 왼쪽 <kbd>Alt</kbd>+<kbd>H</kbd> | 홈 |
| 왼쪽 <kbd>Alt</kbd>+<kbd>P</kbd> | 화면 켜기와 끄기 |
| 왼쪽 <kbd>Alt</kbd>+<kbd>↑</kbd> / <kbd>↓</kbd> | 볼륨 |
| 왼쪽 <kbd>Alt</kbd>+<kbd>F</kbd> | 전체 화면 (버튼은 숨겨짐) |

<kbd>한/영</kbd> 키를 쓰려면 iPhone에 한국어와 영어 키보드가 있고, 하드웨어 키보드 설정의 "Caps Lock 키로 언어 전환"이 켜져 있어야 합니다.

### 클립보드

- **복사:** iPhone에서 글자를 선택하고 Ctrl+C를 누르면 PC 클립보드에 들어갑니다.
- **붙여넣기:** PC에서 복사한 글자가 Ctrl+V로 iPhone에 들어갑니다.
- 글자만 되고, 한 번에 1MB까지입니다.

앱이 붙여넣기를 허용할지 물으면 허용을 누르거나, iPhone의 `설정 → 앱 → 다른 앱에서 붙여넣기 → 허용`으로 바꿉니다.

## 문제 해결

| 화면에 나오는 말 | 해 볼 일 |
|---|---|
| Apple 기기 드라이버가 필요합니다 | "Apple 기기" 앱이나 iTunes를 설치합니다. |
| iPhone을 USB로 연결해 주세요 | 케이블을 다시 꽂고, 잠금을 풀고 신뢰를 누릅니다. |
| iPhone에서 icrcpy가 실행 중이 아닙니다 | 재부팅했다면 다시 탈옥합니다. 그래도 나오면 다시 설치합니다. |
| PC와 iPhone 프로그램의 버전이 다릅니다 | `icrcpy.exe`와 `.deb`를 같은 버전으로 맞춥니다. |
| 다른 PC 창이 이미 연결되어 있습니다 | 열려 있는 다른 icrcpy 창을 닫습니다. |

- **iPhone에 화면 키보드가 안 나옴:** 연결 중에는 iPhone이 외장 키보드가 있다고 봅니다. icrcpy를 닫으면 돌아옵니다.
- **느리거나 끊김:** USB 허브 없이 직접 꽂아 봅니다.
- **iPhone이 두 대 이상:** `icrcpy.exe --udid 기기번호`로 고릅니다.
- **로그:** iPhone의 `/var/mobile/Library/Logs/icrcpyd.log`

## 라이선스

icrcpy는 [Apache License 2.0](LICENSE)으로 배포합니다.

[FFmpeg 9.0.3](https://ffmpeg.org/releases/ffmpeg-9.0.3.tar.xz)(LGPL 2.1 이상, 수정 없음)과 [SDL](https://libsdl.org)(zlib)을 씁니다. 이들의 라이선스 전문은 [licenses](licenses) 폴더에 있습니다.

icrcpy는 Apple이나 scrcpy 프로젝트와 관계없습니다.
