package io.github.belyos.picoamp;

import android.content.ContentResolver;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.database.Cursor;
import android.media.AudioAttributes;
import android.media.AudioFocusRequest;
import android.media.AudioManager;
import android.net.Uri;
import android.os.Handler;
import android.os.Looper;
import android.os.ParcelFileDescriptor;
import android.provider.DocumentsContract;
import java.io.*;
import java.nio.charset.StandardCharsets;
import java.util.*;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

/** Playlist and playback state. Main thread only, except the io executor. */
final class P {
    static final class Item { Uri uri; String name, title; long ms = -1; boolean asked; String label() { return title != null && !title.isEmpty() ? title : name; } }
    static final Handler main = new Handler(Looper.getMainLooper());
    static final ExecutorService io = Executors.newSingleThreadExecutor(), meta = Executors.newSingleThreadExecutor();
    static final ArrayList<Item> list = new ArrayList<>();
    static final float[] prefs = new float[20];
    static Context app; static int cur = -1, next = -1, state, fails; static Runnable ui; static String[] inf;
    private static int gen; private static final ArrayDeque<Item> hist = new ArrayDeque<>(); private static final Random rnd = new Random(); private static ArrayList<Item> bag = new ArrayList<>();
    private static AudioFocusRequest focus; private static boolean resume;

    static SharedPreferences sp() { return app.getSharedPreferences("p", 0); }
    static void init(Context c) {
        if (app != null) return;
        app = c.getApplicationContext();
        String[] s = sp().getString("ui", "0.8,0,0,0,0,1,0,1,0").split(",");
        for (int i = 0; i < s.length && i < 20; i++) try { prefs[i] = Float.parseFloat(s[i]); } catch (NumberFormatException e) { }
        N.prefs(prefs);
        try (BufferedReader r = new BufferedReader(new InputStreamReader(new FileInputStream(new File(app.getFilesDir(), "list")), StandardCharsets.UTF_8))) {
            String l; while ((l = r.readLine()) != null) { String[] f = l.split("\t", 4); if (f.length < 4) continue; Item i = new Item(); i.uri = Uri.parse(f[0]); i.ms = Long.parseLong(f[1]); i.name = f[2]; i.title = f[3]; list.add(i); }
        } catch (IOException | NumberFormatException e) { }
        cur = Math.min(sp().getInt("cur", -1), list.size() - 1);
    }
    static void save() {
        N.getprefs(prefs); StringBuilder b = new StringBuilder(); for (float f : prefs) b.append(f).append(',');
        sp().edit().putString("ui", b.toString()).putInt("cur", cur).apply();
    }
    private static String cl(String s) { return s == null ? "" : s.replace('\t', ' ').replace('\n', ' ').replace('\r', ' '); }
    static void saveList() {
        StringBuilder b = new StringBuilder(); for (Item i : list) b.append(i.uri).append('\t').append(i.ms).append('\t').append(cl(i.name)).append('\t').append(cl(i.title)).append('\n');
        String t = b.toString(); io.execute(() -> { try { File f = new File(app.getFilesDir(), "list.tmp"); try (FileOutputStream o = new FileOutputStream(f)) { o.write(t.getBytes(StandardCharsets.UTF_8)); } f.renameTo(new File(app.getFilesDir(), "list")); } catch (IOException e) { } });
    }
    static void changed() { if (ui != null) ui.run(); Svc.refresh(); }

    /* ---- library ---- */
    static boolean plays(String n) { n = n.toLowerCase(Locale.ROOT); return n.matches("(mod|s3m|xm|it|stm|mtm)\\..+|.+\\.(mp3|flac|ogg|oga|it|xm|s3m|mod|wav|umx|stm|stx|mtm|669|st26|wow|nt|itz|xmz|s3z|mdz)"); }
    static String nameOf(Uri u) {
        try (Cursor c = app.getContentResolver().query(u, new String[]{"_display_name"}, null, null, null)) { if (c != null && c.moveToFirst() && c.getString(0) != null) return c.getString(0); } catch (RuntimeException e) { }
        String s = u.getLastPathSegment(); return s == null ? "?" : s.substring(s.lastIndexOf('/') + 1);
    }
    static void add(List<Item> l, boolean play) { int at = list.size(); list.addAll(l); bag.clear(); saveList(); if (play && !l.isEmpty()) play(at, 0); else { prepare(); changed(); } }
    static void addUris(List<Uri> us, boolean play) { io.execute(() -> { ArrayList<Item> l = new ArrayList<>(); for (Uri u : us) { Item i = new Item(); i.uri = u; i.name = nameOf(u); l.add(i); } main.post(() -> add(l, play)); }); }
    static void addTree(Uri tree, java.util.function.IntConsumer done) {
        io.execute(() -> { ArrayList<Item> l = new ArrayList<>(); try { walk(tree, DocumentsContract.getTreeDocumentId(tree), l, 0); } catch (RuntimeException e) { } main.post(() -> { add(l, state == 0); done.accept(l.size()); }); });
    }
    private static void walk(Uri tree, String id, ArrayList<Item> out, int depth) {
        if (depth > 12 || out.size() > 20000) return;
        ArrayList<String[]> dirs = new ArrayList<>(); ArrayList<Item> f = new ArrayList<>();
        try (Cursor c = app.getContentResolver().query(DocumentsContract.buildChildDocumentsUriUsingTree(tree, id), new String[]{"document_id", "_display_name", "mime_type"}, null, null, null)) {
            while (c != null && c.moveToNext()) { String n = c.getString(1); if (n == null) continue; if (DocumentsContract.Document.MIME_TYPE_DIR.equals(c.getString(2))) dirs.add(new String[]{n, c.getString(0)}); else if (plays(n)) { Item i = new Item(); i.name = n; i.uri = DocumentsContract.buildDocumentUriUsingTree(tree, c.getString(0)); f.add(i); } }
        } catch (RuntimeException e) { return; }
        f.sort((a, b) -> a.name.compareToIgnoreCase(b.name)); dirs.sort((a, b) -> a[0].compareToIgnoreCase(b[0])); out.addAll(f); for (String[] d : dirs) walk(tree, d[1], out, depth + 1);
    }
    static long open(Item i) {
        try (ParcelFileDescriptor p = app.getContentResolver().openFileDescriptor(i.uri, "r")) { return p == null ? 0 : N.open(p.getFd()); } catch (IOException | RuntimeException e) { return 0; }
    }
    private static void apply(Item i, String[] f) { i.title = f[0]; i.ms = Long.parseLong(f[2]); }
    /** Fill in title and length for a visible row. */
    static void want(Item i) {
        if (i.ms >= 0 || i.asked) return; i.asked = true;
        meta.execute(() -> { long h = open(i); if (h == 0) return; String[] f = N.info(h).split("\t", 6); N.free(h); main.post(() -> { apply(i, f); if (ui != null) ui.run(); main.removeCallbacks(saver); main.postDelayed(saver, 3000); }); });
    }
    private static final Runnable saver = P::saveList;

    /* ---- transport ---- */
    static Item item() { return cur >= 0 && cur < list.size() ? list.get(cur) : null; }
    static void play(int n, long ms) {
        if (n < 0 || n >= list.size()) return; if (!focus()) return;
        Item i = list.get(n), o = item(); if (o != null && o != i) { hist.push(o); if (hist.size() > 200) hist.removeLast(); }
        cur = n; next = -1; int g = ++gen; bag.remove(i);
        io.execute(() -> { long h = open(i); String[] f = h == 0 ? null : N.info(h).split("\t", 6); main.post(() -> {
            if (g != gen) { if (h != 0) N.free(h); return; }
            if (h == 0) { i.title = "\u26A0 " + i.name; if (++fails < Math.min(list.size(), 20)) step(1); else { fails = 0; stop(); } return; }
            fails = 0; apply(i, f); N.play(h, ms); begin(f); }); });
    }
    private static void begin(String[] f) { inf = f; state = 1; push(); prepare(); save(); Svc.start(app); changed(); }
    static void push() { Item i = item(); String t = i == null ? "Picoamp" : (cur + 1) + ". " + i.label() + (i.ms > 0 ? " (" + time(i.ms) + ")" : ""); String[] f = inf; boolean on = state != 0 && f != null; N.state(state, t.getBytes(StandardCharsets.UTF_8), on ? Long.parseLong(f[2]) : 0, on ? Integer.parseInt(f[3]) : 0, on ? Integer.parseInt(f[4]) : 0, on ? Integer.parseInt(f[5]) : 0); }
    static String time(long ms) { long s = ms / 1000; return s >= 3600 ? String.format(Locale.ROOT, "%d:%02d:%02d", s / 3600, s / 60 % 60, s % 60) : String.format(Locale.ROOT, "%d:%02d", s / 60, s % 60); }
    private static int pick() {
        N.getprefs(prefs); int n = list.size(); if (n == 0) return -1;
        if (prefs[2] > 0) { if (bag.isEmpty()) { bag = new ArrayList<>(list); if (n > 1) bag.remove(item()); if (prefs[3] <= 0 && hist.size() >= n - 1 && n > 1) { bag.clear(); return -1; } } return bag.isEmpty() ? -1 : list.indexOf(bag.get(rnd.nextInt(bag.size()))); }
        return cur + 1 < n ? cur + 1 : prefs[3] > 0 ? 0 : -1;
    }
    /** Open the following track ahead of time so the switch is gapless. */
    static void prepare() {
        if (state == 0) return; int k = pick(), g = ++gen; next = -1; N.next(0); if (k < 0) return; Item i = list.get(k);
        io.execute(() -> { long h = open(i); String[] f = h == 0 ? null : N.info(h).split("\t", 6); main.post(() -> { if (g != gen || state == 0) { if (h != 0) N.free(h); return; } next = list.indexOf(i); if (h != 0) { nextInf = f; N.next(h); } }); });
    }
    private static String[] nextInf;
    static void onEnded(boolean had) {
        if (had && next >= 0 && next < list.size() && nextInf != null) { Item o = item(); if (o != null) hist.push(o); cur = next; bag.remove(item()); apply(item(), nextInf); begin(nextInf); }
        else if (state == 1) { int k = pick(); if (k >= 0) play(k, 0); else { state = 0; push(); abandon(); Svc.end(); changed(); } }
    }
    static void step(int d) {
        if (list.isEmpty()) return;
        if (d < 0) { if (state != 0 && N.pos() > 3000) { N.seek(0); return; } N.getprefs(prefs); if (prefs[2] > 0 && !hist.isEmpty()) { int k = list.indexOf(hist.pop()); if (k >= 0) { play(k, 0); if (!hist.isEmpty()) hist.pop(); return; } } play(cur > 0 ? cur - 1 : list.size() - 1, 0); return; }
        int k = pick(); play(k >= 0 ? k : 0, 0);
    }
    static void playPause() { if (state == 1) pause(); else resume(); }
    static void resume() { if (state == 2) { if (!focus()) return; N.pause(false); state = 1; push(); Svc.start(app); changed(); } else if (state == 0 && !list.isEmpty()) play(Math.max(cur, 0), 0); else if (state == 1) N.seek(0); }
    static void pause() { if (state == 1) { N.pause(true); state = 2; push(); changed(); } }
    static void stop() { gen++; next = -1; N.stop(); state = 0; push(); abandon(); save(); Svc.end(); changed(); }
    static void seek(double f) { Item i = item(); if (i != null && i.ms > 0) { N.seek((long) (f * i.ms)); Svc.refresh(); } }
    static void remove(int n) { Item c = item(), r = list.remove(n); bag.remove(r); hist.removeIf(x -> x == r); if (c == r) { stop(); cur = Math.min(n, list.size() - 1); } else cur = list.indexOf(c); saveList(); prepare(); push(); changed(); }
    static void clear() { stop(); list.clear(); bag.clear(); hist.clear(); cur = -1; saveList(); push(); changed(); }

    private static boolean focus() {
        AudioManager am = app.getSystemService(AudioManager.class);
        if (focus == null) focus = new AudioFocusRequest.Builder(AudioManager.AUDIOFOCUS_GAIN).setAudioAttributes(new AudioAttributes.Builder().setUsage(AudioAttributes.USAGE_MEDIA).setContentType(AudioAttributes.CONTENT_TYPE_MUSIC).build()).setWillPauseWhenDucked(false).setOnAudioFocusChangeListener(c -> {
            if (c == AudioManager.AUDIOFOCUS_LOSS) { resume = false; pause(); } else if (c == AudioManager.AUDIOFOCUS_LOSS_TRANSIENT) { resume = state == 1; pause(); } else if (c == AudioManager.AUDIOFOCUS_LOSS_TRANSIENT_CAN_DUCK) N.duck(true); else if (c == AudioManager.AUDIOFOCUS_GAIN) { N.duck(false); if (resume) { resume = false; resume(); } } }, main).build();
        return am.requestAudioFocus(focus) == AudioManager.AUDIOFOCUS_REQUEST_GRANTED;
    }
    private static void abandon() { if (focus != null) app.getSystemService(AudioManager.class).abandonAudioFocusRequest(focus); }
}
