#!/bin/sh
# Builds a signed APK with nothing but the Android SDK/NDK command line tools. No Gradle, no libraries.
# usage: ANDROID_HOME=... KEYSTORE=... KSPASS=... ./build.sh [abi ...]
set -e
cd "$(dirname "$0")"; SDK=${ANDROID_HOME:?set ANDROID_HOME}; BT=${TOOLS:+$SDK/build-tools/$TOOLS}; BT=${BT:-$(ls -d "$SDK"/build-tools/* | sort -V | tail -1)}; NDK=${NDK:+$SDK/ndk/$NDK}; NDK=${NDK:-$(ls -d "$SDK"/ndk/* | sort -V | tail -1)}; JAR=${PLATFORM:+$SDK/platforms/$PLATFORM/android.jar}; JAR=${JAR:-$(ls -d "$SDK"/platforms/android-*/android.jar | sort -V | tail -1)}; CC=$(ls -d "$NDK"/toolchains/llvm/prebuilt/*/bin)
O=build; rm -rf $O; mkdir -p $O/gen $O/cls $O/apk
for a in ${@:-arm64-v8a armeabi-v7a}; do case $a in arm64-v8a) t=aarch64-linux-android28;; armeabi-v7a) t=armv7a-linux-androideabi28;; x86_64) t=x86_64-linux-android28;; esac
  mkdir -p $O/apk/lib/$a $O/o/$a; F="--target=$t -ffast-math -fno-finite-math-only -fvisibility=hidden -ffunction-sections -fdata-sections -fmerge-all-constants -fno-unwind-tables -fno-asynchronous-unwind-tables -fPIC -Wall -Wextra -Wno-misleading-indentation"
  for f in core/*.c; do case $f in core/mp3.c|core/player.c|core/mod.c|core/scope.c|core/avs.c|core/flac.c|core/vorbis.c) L=-O2;; *) L=-Oz;; esac; "$CC/clang" $F $L -c $f -o $O/o/$a/$(basename $f .c).o; done
  "$CC/clang" --target=$t -shared -o $O/apk/lib/$a/libpicoamp.so $O/o/$a/*.o -Wl,--gc-sections,-s,--icf=all,-z,max-page-size=16384,--build-id=none -laaudio -ljnigraphics -llog -lm
done
"$BT/aapt2" compile --dir app/res -o $O/res.zip
"$BT/aapt2" link -o $O/base.apk -I "$JAR" -A app/assets --manifest app/AndroidManifest.xml --java $O/gen $O/res.zip --auto-add-overlay
javac -nowarn -Xlint:-options -source 11 -target 11 -classpath "$JAR" -d $O/cls $(find app/java $O/gen -name '*.java')
cat > $O/keep.txt <<K
-allowaccessmodification
-repackageclasses ''
-keep class io.github.belyos.picoamp.Main { <init>(); }
-keep class io.github.belyos.picoamp.Svc { <init>(); }
-keepclasseswithmembernames class * { native <methods>; }
-keep class io.github.belyos.picoamp.N { static void ended(boolean); native <methods>; }
K
java -cp "$BT/lib/d8.jar" com.android.tools.r8.R8 --release --min-api 28 --lib "$JAR" --pg-conf $O/keep.txt --output $O/apk $(find $O/cls -name '*.class')
# small files, then the page-aligned libraries, then the big dex: hardly any padding
cp $O/base.apk $O/un.apk; (cd $O/apk; zip -q -0 -r ../un.apk lib; zip -q -9 ../un.apk classes.dex)
"$BT/zipalign" -f -P 16 4 $O/un.apk $O/al.apk
"$BT/apksigner" sign --ks "${KEYSTORE:?set KEYSTORE}" --ks-pass env:KSPASS --out $O/picoamp.apk $O/al.apk
ls -l $O/picoamp.apk
