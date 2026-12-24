package io.github.belyos.picoamp;

import android.graphics.Bitmap;

/** Bridge to the native core. */
final class N {
    static { System.loadLibrary("picoamp"); }
    static native long open(int fd);
    static native void free(long h);
    static native String info(long h);
    static native void play(long h, long ms);
    static native void next(long h);
    static native void pause(boolean p);
    static native void stop();
    static native void seek(long ms);
    static native long pos();
    static native void vol(float v, float b);
    static native void duck(boolean d);
    static native boolean skin(byte[] zip);
    static native void state(int st, byte[] title, long len, int kbps, int hz, int ch);
    static native void prefs(float[] f);
    static native void getprefs(float[] f);
    static native void draw(Bitmap b, int h, float scroll, float thumb);
    static native int touch(int a, int x, int y, int h);
    static native double val();
    static native void rect(int h, int[] r);
    static native int color(int i);
    /** init, frame, beat, point as UTF-8. Returns null or an error message. */
    static native String setscope(byte[][] code, boolean keep);
    /** Byte offset of the last error inside its section. */
    static native int errpos();
    static native double scopevar(String name);
    static native boolean scope(Bitmap b);
    /** Loads an AVS preset. Null or empty = fine, "!" = unusable, else the names of unsupported effects. */
    static native String loadavs(byte[] f);
    /** Swaps the running preset for an edited one. want = number of the effect being worked on; returns the first error in its code or null. */
    static native String editavs(byte[] f, int want, boolean keep);
    /** Called from the audio thread when a track has finished. */
    static void ended(boolean hasNext) { P.main.post(() -> P.onEnded(hasNext)); }
}
