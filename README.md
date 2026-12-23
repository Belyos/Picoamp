# Picoamp

A tiny native Android music player with classic skin support. No libraries, no Gradle, no ads, no tracking.

> **Vibe-coded.** This app was written by an AI (Claude) together with a human. It is free, MIT licensed and comes with no warranty.

- Plays MP3 (MPEG 1/2/2.5 Layer III, gapless), FLAC (4 to 32 bit, also in Ogg), Ogg Vorbis, IT, S3M, XM, MOD and WAV, also zipped modules (.itz .mdz .xmz .s3z)
- Loads classic Winamp 2 skins (`.wsz`) from a file or a Winamp Skin Museum link
- Also STM, STX, MTM, 669, Soundtracker 15-sample MODs and Unreal `.umx` packages
- Superscope with a live code editor, including variables per tracker channel
- Plays classic AVS presets (`.avs`, also in ZIP packs) with its own engine
- The Mod Archive: search with your own API key, or share a link to Picoamp
- 10-band EQ, spectrum and oscilloscope, background playback with media controls
- Android 9 or newer, arm64-v8a and armeabi-v7a

## Build

    ANDROID_HOME=/path/to/sdk KEYSTORE=my.jks KSPASS=... ./build.sh

Needs the SDK platform, build-tools, NDK and a JDK.

## Layout

- `core/` decoders, tracker engine, skin renderer, audio engine (C)
- `app/` thin Java layer, manifest, resources
- `test/` comparison and fuzzing tools. ffmpeg/libopenmpt are used there as references only
- `tools/gen_mp3_tables.py` produces `core/mp3tab.h`. The numbers are the constants of ISO/IEC 11172-3 and 13818-3, recovered from the public-domain (CC0) minimp3

## Known gaps

Packed MODs, MP3 free format, AdLib instruments in S3M, FAR/ULT, a few tracker edge cases, and AVS effects that need external files (Text, AVI, Picture, SVP, Texer images).

Independent project, not affiliated with or endorsed by Winamp or the Winamp Skin Museum. No skins are bundled.
