<div align="center">

<img src="docs/images/icon.png" width="112" alt="icrcpy icon">

# icrcpy

**See and control a jailbroken iPhone from a Windows PC**

[Download](../../releases/latest) · [Install](#install) · [Usage](#usage) · [Troubleshooting](#troubleshooting) · [한국어](README.ko.md)

</div>

Like scrcpy for Android: the iPhone's screen in a window on your PC, controlled with mouse and keyboard. It connects over USB.

- **Quick:** about 21 ms from capture to display, about 80 ms from touch to reaction <sub>(medians on an iPhone 8)</sub>
- **Mouse and keyboard:** touch, scrolling, typing including Hangul
- **Shared clipboard:** copy text between PC and iPhone with Ctrl+C / Ctrl+V
- **Buttons:** always on top, screenshot, Home, lock and wake
- **Settings:** Korean and English, light and dark theme

<div align="center">
<img src="docs/images/windows.png" width="800" alt="The icrcpy window with an iPhone's Home Screen, and its settings in the light and dark themes">
</div>

## Requirements

| | |
|---|---|
| **iPhone** | Rootless jailbreak, iOS 15 or later, OpenSSH for the installation |
| **PC** | Windows 11 (64-bit) and the Apple device driver, which comes with the "Apple Devices" app from the Microsoft Store or with iTunes |
| **Connection** | USB cable |

> [!IMPORTANT]
> Tested on an **iPhone 8 (iOS 16.7.11)** and an **iPhone XS (iOS 18.6)**. It may not work on other devices or iOS versions.

## Install

Download the `.deb` and `icrcpy.exe` from [Releases](../../releases/latest). Both must have the same version.

### 1. iPhone

Copy the `.deb` to the iPhone and install it as root from the folder it is in.

```bash
dpkg -i icrcpy_0.2.0_iphoneos-arm64.deb
```

It starts right away. No reboot or respring is needed.

### 2. PC

There is nothing to install. Run `icrcpy.exe` and it connects to the iPhone on USB by itself. If the iPhone asks "Trust This Computer?", tap Trust.

The program is not signed, so Windows may stop it the first time. If it is the file you downloaded yourself, choose `More info → Run anyway`.

## Usage

### Buttons

| Button | What it does |
|---|---|
| Pin | Keeps the window on top. |
| Camera | Saves the iPhone's screen as a PNG, in `Pictures\icrcpy` unless you change it. |
| Home | Goes to the Home Screen. Press twice for the app switcher. |
| Padlock | Turns the screen off and locks. If it is off, turns it on and unlocks. |
| Gear | Opens and closes the settings. |

### Mouse and keyboard

| Input | What it does |
|---|---|
| Left button | Touch and drag |
| Wheel | Scroll |
| Right button | Home (can be changed to screenshot in the settings) |
| <kbd>Ctrl</kbd>+<kbd>C</kbd> / <kbd>Ctrl</kbd>+<kbd>V</kbd> | Copy / paste |
| <kbd>한/영</kbd> (Hangul key) | Switches the iPhone's input language |
| Left <kbd>Alt</kbd>+<kbd>H</kbd> | Home |
| Left <kbd>Alt</kbd>+<kbd>P</kbd> | Screen on and off |
| Left <kbd>Alt</kbd>+<kbd>↑</kbd> / <kbd>↓</kbd> | Volume |
| Left <kbd>Alt</kbd>+<kbd>F</kbd> | Full screen (hides the buttons) |

The Hangul key needs a Korean and an English keyboard on the iPhone, and the hardware keyboard setting that lets Caps Lock switch the language.

### Clipboard

- **Copy:** select text on the iPhone and press Ctrl+C to put it on the PC's clipboard.
- **Paste:** text copied on the PC goes to the iPhone with Ctrl+V.
- Text only, up to 1 MB at a time.

If an app asks whether it may paste, allow it, or set `Settings → the app → Paste from Other Apps → Allow` on the iPhone.

## Troubleshooting

| Message | What to try |
|---|---|
| The Apple device driver is required | Install the "Apple Devices" app or iTunes. |
| Connect your iPhone with USB | Plug the cable in again, unlock the iPhone and tap Trust. |
| icrcpy is not running on the iPhone | After a reboot, jailbreak again. If it stays, install the `.deb` again. |
| The PC and iPhone programs have different versions | Use `icrcpy.exe` and the `.deb` from the same release. |
| Another window is already connected | Close the other icrcpy window. |

- **No on-screen keyboard on the iPhone:** while connected, the iPhone believes it has an external keyboard. It comes back when you close icrcpy.
- **Slow or stuttering:** plug in directly, without a USB hub.
- **More than one iPhone:** choose with `icrcpy.exe --udid DEVICE_ID`.
- **Log:** `/var/mobile/Library/Logs/icrcpyd.log` on the iPhone

## License

icrcpy is released under the [Apache License 2.0](LICENSE).

Uses [FFmpeg 9.0.3](https://ffmpeg.org/releases/ffmpeg-9.0.3.tar.xz) (LGPL 2.1 or later, unmodified) and [SDL](https://libsdl.org) (zlib). Their license texts are in [licenses](licenses).

icrcpy is not connected to Apple or the scrcpy project.
