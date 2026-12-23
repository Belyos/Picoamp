<div align="center">

# Picoamp

**A tiny native music player for Android. It loads classic Winamp skins, plays tracker modules and runs AVS presets.**

[![Build](https://github.com/Belyos/Picoamp/actions/workflows/build.yml/badge.svg)](https://github.com/Belyos/Picoamp/actions/workflows/build.yml)
[![Release](https://img.shields.io/github/v/release/Belyos/Picoamp)](https://github.com/Belyos/Picoamp/releases/latest)
[![License: MIT](https://img.shields.io/badge/license-MIT-6EFFBE)](LICENSE)
![Android 9+](https://img.shields.io/badge/Android-9%2B-FF5C8A)

<img src="docs/player.gif" width="300" alt="Picoamp with a rollercoaster superscope in the playlist window"> <img src="docs/eq.png" width="236" alt="Equalizer and one wave per tracker channel">

</div>

> [!NOTE]
> **Vibe-coded with Claude.** Free, MIT licensed, no warranty of any kind. No ads, no tracking.

## What it does

- **Music:** MP3 (gapless), FLAC, Ogg Vorbis, WAV
- **Tracker modules:** IT, XM, S3M, MOD, STM, STX, MTM, 669, zipped modules and Unreal `.umx` packages
- **Skins:** classic `.wsz` skins from a file, or straight from a [Winamp Skin Museum](https://skins.webamp.org) link
- **Superscope:** write formulas and watch them change while the music plays
- **AVS presets:** loads classic `.avs` files and ZIP packs with its own engine, about 50 effects
- **The Mod Archive:** share a module link to Picoamp and it plays. Search inside the app works with your own API key
- **The rest:** 10-band EQ, spectrum and oscilloscope, background playback, lock screen and headset controls

Everything is under 1 MB, because there are no libraries in it. The decoders, the tracker engine, the skin renderer and the visualizer are written from scratch in C, with a thin layer of Java on top.

## Superscope that knows the notes

A tracker module is a score, not a recording. So Picoamp can tell a formula which channel plays which note right now.

<div align="center">
<img src="docs/orbit.gif" width="230" alt="One circle per tracker channel"> <img src="docs/tree.gif" width="230" alt="Tree with lights driven by tracker channels"> <img src="docs/ring.gif" width="230" alt="Waveform ring">
</div>

In the left picture every circle is one tracker channel. The language is the one AVS users know, plus a few extras:

| Name | Meaning |
|---|---|
| `nch` | number of channels |
| `note(c)`, `vol(c)`, `pan(c)` | pitch, loudness and position of channel `c` |
| `trig(c)` | jumps to 1 on a new note, then fades |
| `fx(c)`, `ins(c)` | effect and instrument |
| `bass`, `mid`, `treb`, `b` | levels and beat for any kind of music |
| `fade`, `zoom`, `rot`, `dx`, `dy` | what happens to the previous picture |

Without a module, eight frequency bands stand in for the channels, so every scope also works with MP3s.

**Controls:** tap the logo at the bottom right of the player to switch the scope on. Double tap for full screen, swipe for the next one, hold to edit the code.

## Install

**With [Obtainium](https://github.com/ImranR98/Obtainium)** (updates itself): add this address as an app.

```
https://github.com/Belyos/Picoamp
```

**By hand:** take the APK from the [latest release](https://github.com/Belyos/Picoamp/releases/latest). Nearly every current phone needs `arm64-v8a`. If you are not sure, take `universal`.

All releases are signed with the same key. SHA-256 of the certificate:

```
AB:2F:C6:09:D8:92:55:91:8B:2C:06:D0:12:BA:9D:DA:BD:2B:05:8B:ED:AE:93:54:71:C0:42:B0:D5:CA:23:87
```

## Build it yourself

No Gradle. You need a JDK and the Android SDK with a platform, build-tools and the NDK.

```sh
keytool -genkeypair -keystore my.jks -alias me -keyalg RSA -validity 10000
ANDROID_HOME=/path/to/sdk KEYSTORE=my.jks KSPASS=yourpassword ./build.sh            # arm64 + arm
ANDROID_HOME=/path/to/sdk KEYSTORE=my.jks KSPASS=yourpassword ./build.sh x86_64     # one target
```

| Folder | Content |
|---|---|
| `core/` | decoders, tracker engine, skins, scope, AVS, audio output (C) |
| `app/` | Java layer, resources, built-in scopes |
| `test/` | comparisons against reference decoders, and fuzzers |
| `tools/` | generator for the MP3 constant tables |

The decoders are compared with ffmpeg and libopenmpt, which are used for testing only and are not part of the app. The numbers in `core/mp3tab.h` are constants of the MP3 standard, recovered from the public-domain minimp3.

## Known gaps

- MP3 free format, Opus and AAC
- AdLib instruments in S3M, packed MODs, FAR and ULT
- AVS effects that need external files or plugins: Text, AVI, Picture, SVP, Texer images, most APE plugins
- AVS colours and timing can differ from the original. If a preset looks wrong, please open an issue

## Legal

Picoamp is an independent project. It is not affiliated with or endorsed by Winamp, the Winamp Skin Museum, Winamp Heritage or The Mod Archive. No skins, presets or music are bundled. They belong to their authors, and you load them yourself. The network is only used when you fetch a skin or use The Mod Archive.

[MIT](LICENSE)
