<div align="center">

# Picoamp

A small music player for Android that uses classic Winamp skins.

[![Build](https://github.com/Belyos/Picoamp/actions/workflows/build.yml/badge.svg)](https://github.com/Belyos/Picoamp/actions/workflows/build.yml)
[![Release](https://img.shields.io/github/v/release/Belyos/Picoamp)](https://github.com/Belyos/Picoamp/releases/latest)

<img src="docs/player.gif" width="300" alt="Picoamp with a rollercoaster superscope in the playlist window"> <img src="docs/eq.png" width="236" alt="Equalizer and one wave per tracker channel">

</div>

I still use Winamp on my desktop and wanted something like it on my phone. Picoamp is vibe-coded with Claude, so expect some rough edges and please report what breaks. It needs Android 9.

## Features

- MP3, FLAC, Ogg Vorbis and WAV, gapless for MP3
- IT, XM, S3M, MOD, STM, STX, MTM and 669 modules, zipped ones too. It also opens Unreal `.umx` files.
- Winamp 2 skins (`.wsz`). Paste a link from the [Winamp Skin Museum](https://skins.webamp.org) and the app downloads the skin.
- A superscope with a small code editor. You can also draw a line and get the formula for it.
- The minimize button shrinks the player to a floating window that stays on top of other apps
- AVS presets (`.avs`, a ZIP full of them, or the `.exe` installers on Winamp Heritage). About 50 effects work, and you can edit the presets on the phone.
- Modules from The Mod Archive: share the link to Picoamp. Searching in the app needs your own API key.
- 10-band equalizer
- Background playback with lock screen and headset buttons

The arm64 APK is about 390 KB. I didn't use any libraries, the decoders and the AVS engine were written for this project in C. The Java part only does the Android stuff.

## Superscope

Tap the logo in the bottom right corner of the player to turn it on. Double tap for full screen, swipe to change the scope, hold to edit the code.

<div align="center">
<img src="docs/orbit.gif" width="230" alt="One circle per tracker channel"> <img src="docs/tree.gif" width="230" alt="Tree with lights driven by tracker channels"> <img src="docs/ring.gif" width="230" alt="Waveform ring">
</div>

It takes the same kind of code as the superscope in AVS. When a module is playing you can also read the tracker channels, which is how the circles on the left work: each one follows a channel.

| Name | Meaning |
|---|---|
| `nch` | number of channels |
| `note(c)`, `vol(c)`, `pan(c)` | pitch, volume and panning of channel `c` |
| `trig(c)` | 1 when a note starts, then fades out |
| `fx(c)`, `ins(c)` | current effect and instrument |
| `bass`, `mid`, `treb`, `b` | levels and beat, for any format |
| `fade`, `zoom`, `rot`, `dx`, `dy` | how the previous frame is faded and moved |

With an MP3 the channel functions return eight frequency bands, so the same scopes still move.

<img src="docs/editor.png" width="260" align="right" alt="The scope editor with a ring above the code">

The editor compiles while you type and marks the first mistake. A bar above the keyboard completes names and explains them. If the cursor is on a variable you see its current value.

Numbers can be dragged sideways, which is easier than typing on a phone. The pencil button lets you draw one line with your finger. Picoamp turns it into a sum of cosines and writes the code for you.

<br clear="right">

## Preset packs

Most packs from back then are Windows installers made with NSIS. Picoamp unpacks them itself: Menu, Superscope, Load AVS presets, then pick the `.exe`. Only the presets are taken out. The program inside is never run, and the plugins (`.ape`) that some packs bring along are ignored.

## Editing AVS presets

<img src="docs/effects.png" width="260" align="right" alt="The effect list of a preset below the running picture">

Hold the picture while a preset is running and you get the list of its effects. Tap the dot to turn one off, drag the handle to move it, also in and out of effect lists. Tap a name for its settings. Code opens in the same editor as above. If the code starts with a comment, that is shown as the name.

The picture keeps running while you change things. Saving writes a normal `.avs` file, and with Export you can put it anywhere. Effects Picoamp doesn't know stay in the file as they were. Presets you downloaded are not overwritten, the first save gets a new name.

You can also draw movement. Tap + and "Draw a current", then draw one line over the picture. Everything flows along it: a circle makes a whirlpool, a line upwards makes flames. Picoamp writes this as code for a normal Dynamic Movement, so you can change it afterwards.

<br clear="right">

## Install

In [Obtainium](https://github.com/ImranR98/Obtainium), add `https://github.com/Belyos/Picoamp`.

Or download the APK from the [releases page](https://github.com/Belyos/Picoamp/releases/latest). Take `arm64-v8a` unless you have a very old phone. `universal` runs on everything but is bigger.

Certificate SHA-256, if you want to check the signature:

```
AB:2F:C6:09:D8:92:55:91:8B:2C:06:D0:12:BA:9D:DA:BD:2B:05:8B:ED:AE:93:54:71:C0:42:B0:D5:CA:23:87
```

## Building

You need a JDK and the Android SDK including the NDK. There is no Gradle project, just a shell script.

```sh
keytool -genkeypair -keystore my.jks -alias me -keyalg RSA -validity 10000
ANDROID_HOME=/path/to/sdk KEYSTORE=my.jks KSPASS=yourpassword ./build.sh            # arm64 + arm
ANDROID_HOME=/path/to/sdk KEYSTORE=my.jks KSPASS=yourpassword ./build.sh x86_64     # one target
```

The C code is in `core/`, the Android part in `app/`. `test/` has the fuzzers and scripts that compare the decoders with ffmpeg and libopenmpt. Those two are only used for testing. The tables in `core/mp3tab.h` are constants from the MP3 standard, extracted from minimp3 (public domain) with `tools/gen_mp3_tables.py`.

## What doesn't work

- AAC, Opus, free-format MP3
- AdLib instruments in S3M files, packed MODs, FAR, ULT
- AVS effects that load external files (Text, AVI, Picture, SVP, Texer images) and most APE plugins
- Some presets look different from the original. Open an issue with the `.avs` attached and I'll have a look.

## License

[MIT](LICENSE). There is no warranty.

Picoamp has nothing to do with Winamp, the Skin Museum, Winamp Heritage or The Mod Archive. Skins, presets and music belong to the people who made them and are not included. The app only goes online to fetch a skin or to use The Mod Archive.
