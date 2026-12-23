package io.github.belyos.picoamp;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.*;
import android.graphics.*;
import android.net.Uri;
import android.os.*;
import android.view.*;
import android.widget.EditText;
import android.widget.OverScroller;
import android.widget.Toast;
import java.io.*;
import java.net.HttpURLConnection;
import java.net.URL;
import java.nio.file.Files;
import java.util.*;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

public final class Main extends Activity {
    static final int FILES = 1, TREE = 2, SKIN = 3, W = 275, MAXSKIN = 16 << 20; static final String MUSEUM = "https://skins.webamp.org/";
    static final int PREV = 1, PLAY = 2, PAUSE = 3, STOP = 4, NEXT = 5, OPEN = 6, SHUF = 7, REP = 8, PLWIN = 10, SEEK = 11, MENU = 14, MIN = 18, CLOSE = 19, PRESET = 20, ADD = 21;
    private static boolean skinned; private V v;

    @Override protected void onCreate(Bundle b) {
        super.onCreate(b); P.init(this);
        if (!skinned) { skinned = true; String s = P.sp().getString("skin", ""); if (s.isEmpty() || !use(new File(dir(), s))) N.skin(null); }
        P.push(); v = new V(this); setContentView(v); getWindow().getDecorView().setBackgroundColor(Color.BLACK); if (b == null) handle(getIntent());
    }
    @Override protected void onNewIntent(Intent i) { super.onNewIntent(i); handle(i); }
    @Override protected void onStart() { super.onStart(); P.ui = v::refresh; v.reveal(); v.refresh(); }
    @Override protected void onStop() { super.onStop(); P.ui = null; P.save(); }

    private void handle(Intent i) {
        if (i == null || (i.getFlags() & Intent.FLAG_ACTIVITY_LAUNCHED_FROM_HISTORY) != 0) return; String a = i.getAction();
        if (Intent.ACTION_VIEW.equals(a) && i.getData() != null) P.addUris(Collections.singletonList(i.getData()), true);
        else if (Intent.ACTION_SEND.equals(a)) { Uri u = i.getParcelableExtra(Intent.EXTRA_STREAM); String t = i.getStringExtra(Intent.EXTRA_TEXT); if (u != null) P.addUris(Collections.singletonList(u), true); else if (t != null) ask(t); }
        i.setAction(Intent.ACTION_MAIN);
    }
    private void toast(String s) { Toast.makeText(this, s, Toast.LENGTH_LONG).show(); }

    /* ---- skins ---- */
    private File dir() { File f = new File(getFilesDir(), "skins"); f.mkdirs(); return f; }
    private boolean use(File f) { try { return N.skin(Files.readAllBytes(f.toPath())); } catch (IOException e) { return false; } }
    private void install(byte[] z, String name) {
        if (!N.skin(z)) { toast(getString(R.string.badskin)); return; }
        name = name.replaceAll("[^\\p{L}\\p{N} ._()-]", "_"); if (name.length() > 80) name = name.substring(name.length() - 80); if (name.startsWith(".")) name = "_" + name;
        try { Files.write(new File(dir(), name).toPath(), z); P.sp().edit().putString("skin", name).apply(); } catch (IOException e) { toast(e.toString()); } v.refresh();
    }
    private static byte[] slurp(InputStream in) throws IOException { ByteArrayOutputStream o = new ByteArrayOutputStream(); byte[] b = new byte[65536]; int n; while ((n = in.read(b)) > 0) { o.write(b, 0, n); if (o.size() > MAXSKIN) throw new IOException("> 16 MB"); } return o.toByteArray(); }
    /** Museum page links carry the skin's MD5; anything else must be a direct https link. */
    static String resolve(String text) {
        Matcher m = Pattern.compile("https?://\\S+").matcher(text); if (!m.find()) return null; String u = m.group();
        Matcher k = Pattern.compile("https?://(?:skins\\.webamp\\.org|cdn\\.webampskins\\.org|r2\\.webampskins\\.org)/skins?/([0-9a-fA-F]{32}).*").matcher(u);
        if (k.matches()) return "https://cdn.webampskins.org/skins/" + k.group(1).toLowerCase(Locale.ROOT) + ".wsz";
        return u.startsWith("https://") ? u : null;
    }
    private void fetch(String text) {
        String u = resolve(text); if (u == null) { toast(getString(R.string.badlink)); return; } toast(getString(R.string.loading));
        P.meta.execute(() -> { try {
            HttpURLConnection c = null; IOException bad = null;
            for (String x : new String[]{u, u.replace("//cdn.webampskins", "//r2.webampskins")}) { if (c != null && x.equals(u)) break; try { c = (HttpURLConnection) new URL(x).openConnection(); c.setConnectTimeout(15000); c.setReadTimeout(20000); c.setRequestProperty("User-Agent", "Picoamp"); int rc = c.getResponseCode(); if (rc != 200) throw new IOException("HTTP " + rc); bad = null; break; } catch (IOException e) { bad = e; } }
            if (bad != null) throw bad;
            byte[] z; try (InputStream in = c.getInputStream()) { z = slurp(in); } String cd = c.getHeaderField("Content-Disposition"), n = u.replaceAll("[?#].*", ""); n = Uri.decode(n.substring(n.lastIndexOf('/') + 1)); if (cd != null) { Matcher m = Pattern.compile("filename=\"?([^\";]+)").matcher(cd); if (m.find()) n = m.group(1); } if (n.isEmpty()) n = "skin.wsz";
            String name = n; P.main.post(() -> install(z, name));
        } catch (Exception e) { P.main.post(() -> toast(getString(R.string.failed) + " " + e.getMessage())); } });
    }
    private AlertDialog.Builder dlg() { return new AlertDialog.Builder(this, android.R.style.Theme_Material_Dialog_Alert); }
    private void ask(String pre) {
        EditText e = new EditText(new ContextThemeWrapper(this, android.R.style.Theme_Material_Dialog_Alert)); e.setHint(MUSEUM + "skin/…"); e.setSingleLine(); e.setInputType(android.text.InputType.TYPE_CLASS_TEXT | android.text.InputType.TYPE_TEXT_VARIATION_URI);
        if (pre == null) { ClipData c = getSystemService(ClipboardManager.class).getPrimaryClip(); CharSequence s = c != null && c.getItemCount() > 0 ? c.getItemAt(0).getText() : null; if (s != null && s.toString().contains("webamp")) pre = s.toString(); } if (pre != null) e.setText(pre);
        dlg().setTitle(R.string.skinlink).setMessage(R.string.skinhelp).setView(e).setPositiveButton(R.string.load, (d, w) -> fetch(e.getText().toString())).setNeutralButton(R.string.museum, (d, w) -> web(MUSEUM)).setNegativeButton(android.R.string.cancel, null).show();
    }
    private void web(String u) { try { startActivity(new Intent(Intent.ACTION_VIEW, Uri.parse(u))); } catch (ActivityNotFoundException e) { toast(u); } }
    private void skins() {
        String[] f = dir().list(); if (f == null) f = new String[0]; Arrays.sort(f, String.CASE_INSENSITIVE_ORDER); ArrayList<String> l = new ArrayList<>(Arrays.asList(getString(R.string.skinlink), getString(R.string.skinfile), getString(R.string.skindef))); l.addAll(Arrays.asList(f)); String[] fs = f;
        AlertDialog d = dlg().setTitle("Skins").setItems(l.toArray(new String[0]), (x, w) -> { if (w == 0) ask(null); else if (w == 1) pick(SKIN); else if (w == 2) { N.skin(null); P.sp().edit().putString("skin", "").apply(); } else if (use(new File(dir(), fs[w - 3]))) P.sp().edit().putString("skin", fs[w - 3]).apply(); v.refresh(); }).create();
        d.show(); d.getListView().setOnItemLongClickListener((a, x, w, id) -> { if (w < 3) return false; new File(dir(), fs[w - 3]).delete(); toast(getString(R.string.deleted) + " " + fs[w - 3]); d.dismiss(); return true; });
    }

    /* ---- menus ---- */
    private void pick(int what) {
        Intent i = what == TREE ? new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE) : new Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType("*/*").putExtra(Intent.EXTRA_ALLOW_MULTIPLE, what == FILES);
        if (what != SKIN) i.putExtra(android.provider.DocumentsContract.EXTRA_INITIAL_URI, android.provider.DocumentsContract.buildDocumentUri("com.android.externalstorage.documents", "primary:Music"));
        try { startActivityForResult(i, what); } catch (ActivityNotFoundException e) { toast(e.getMessage()); }
    }
    private void add() { dlg().setItems(new String[]{getString(R.string.files), getString(R.string.folder)}, (d, w) -> pick(w == 0 ? FILES : TREE)).show(); }
    private void menu() { dlg().setTitle("Picoamp").setItems(new String[]{getString(R.string.files), getString(R.string.folder), "Skins", getString(R.string.clear), getString(R.string.about)}, (d, w) -> { if (w == 0) pick(FILES); else if (w == 1) pick(TREE); else if (w == 2) skins(); else if (w == 3) P.clear(); else dlg().setTitle("Picoamp " + ver()).setMessage(R.string.abouttext).setPositiveButton(android.R.string.ok, null).show(); }).show(); }
    private String ver() { try { return getPackageManager().getPackageInfo(getPackageName(), 0).versionName; } catch (Exception e) { return ""; } }
    private static final String[] PN = {"Flat", "Bass", "Rock", "Pop", "Techno", "Voice", "Treble"}; private static final float[][] PV = {{0, 0, 0, 0, 0, 0, 0, 0, 0, 0}, {8, 7, 5, 2, 0, 0, 0, 0, 0, 0}, {5, 3, -2, -4, -1, 2, 5, 6, 6, 6}, {-1, 2, 4, 5, 3, 0, -1, -1, -1, -1}, {5, 4, 0, -3, -3, 0, 5, 6, 6, 5}, {-6, -3, 1, 4, 5, 4, 2, 0, -2, -4}, {0, 0, 0, 0, 0, 2, 4, 6, 7, 8}};
    private void presets() { dlg().setItems(PN, (d, w) -> { N.getprefs(P.prefs); float mx = 0; for (int i = 0; i < 10; i++) { P.prefs[10 + i] = PV[w][i]; mx = Math.max(mx, PV[w][i]); } P.prefs[9] = -mx / 2; P.prefs[6] = 1; N.prefs(P.prefs); P.save(); v.refresh(); }).show(); }
    @Override protected void onActivityResult(int q, int r, Intent d) {
        if (r != RESULT_OK || d == null) return; int fl = Intent.FLAG_GRANT_READ_URI_PERMISSION; ContentResolver cr = getContentResolver();
        if (q == TREE && d.getData() != null) { try { cr.takePersistableUriPermission(d.getData(), fl); } catch (SecurityException e) { } toast(getString(R.string.scanning)); P.addTree(d.getData(), n -> toast(n + " " + getString(R.string.found))); return; }
        ArrayList<Uri> u = new ArrayList<>(); if (d.getClipData() != null) for (int i = 0; i < d.getClipData().getItemCount(); i++) u.add(d.getClipData().getItemAt(i).getUri()); else if (d.getData() != null) u.add(d.getData());
        if (q == SKIN) { if (!u.isEmpty()) P.meta.execute(() -> { try (InputStream in = cr.openInputStream(u.get(0))) { byte[] z = slurp(in); String n = P.nameOf(u.get(0)); P.main.post(() -> install(z, n)); } catch (Exception e) { P.main.post(() -> toast(getString(R.string.failed) + " " + e.getMessage())); } }); return; }
        for (Uri x : u) try { cr.takePersistableUriPermission(x, fl); } catch (SecurityException e) { } P.addUris(u, true);
    }
    void event(int e) {
        switch (e) { case PREV: P.step(-1); break; case PLAY: P.resume(); break; case PAUSE: P.playPause(); break; case STOP: P.stop(); break; case NEXT: P.step(1); break; case OPEN: case ADD: add(); break; case SHUF: case REP: P.save(); P.prepare(); break; case SEEK: P.seek(N.val()); break; case MENU: menu(); break; case MIN: moveTaskToBack(true); break; case CLOSE: P.stop(); finishAndRemoveTask(); break; case PRESET: presets(); break; }
    }

    /** Draws the 275 px wide skin scaled up, with crisp playlist text on top. */
    final class V extends View {
        Bitmap bm; int H = 420, ox, oy, top, bot; float S = 1; final int[] r = new int[4]; final Paint p = new Paint(), t = new Paint(Paint.ANTI_ALIAS_FLAG | Paint.SUBPIXEL_TEXT_FLAG); final Rect dst = new Rect(); final RectF rc = new RectF();
        float sc, rowH, dy, lx, ly; boolean inList, moved; final OverScroller fl; VelocityTracker vt; final int slop; final Runnable longp = this::hold;
        V(Context c) { super(c); fl = new OverScroller(c); slop = ViewConfiguration.get(c).getScaledTouchSlop(); setHapticFeedbackEnabled(true); setContentDescription("Picoamp");
            setOnApplyWindowInsetsListener((x, i) -> { top = i.getSystemWindowInsetTop(); bot = i.getSystemWindowInsetBottom(); if (Build.VERSION.SDK_INT >= 28 && i.getDisplayCutout() != null) top = Math.max(top, i.getDisplayCutout().getSafeInsetTop()); size(getWidth(), getHeight()); return i; }); }
        @Override protected void onSizeChanged(int w, int h, int a, int b) { size(w, h); }
        void size(int w, int h) { h -= top + bot; if (w <= 0 || h <= 0) return; S = Math.min(w / (float) W, h / 380f); H = (int) (h / S); ox = (int) ((w - W * S) / 2); oy = top; if (bm == null || bm.getHeight() != H) bm = Bitmap.createBitmap(W, H, Bitmap.Config.ARGB_8888); rowH = Math.max(15 * S, 34 * getResources().getDisplayMetrics().density); t.setTextSize(rowH * .46f); reveal(); refresh(); }
        void refresh() { postInvalidateOnAnimation(); }
        float max() { return Math.max(0, P.list.size() * rowH - (r[3] - r[1]) * S); }
        void reveal() { if (rowH <= 0 || bm == null) return; N.rect(H, r); float y = P.cur * rowH, h = (r[3] - r[1]) * S; if (P.cur >= 0 && (y < sc || y + rowH > sc + h)) sc = y - h / 3; sc = Math.max(0, Math.min(sc, max())); }
        int seen = -2;
        @Override protected void onDraw(Canvas c) {
            if (bm == null) return; N.rect(H, r); if (seen != P.cur) { seen = P.cur; if (!inList) reveal(); } if (fl.computeScrollOffset()) { sc = fl.getCurrY(); postInvalidateOnAnimation(); } float mx = max(); sc = Math.max(0, Math.min(sc, mx));
            N.draw(bm, H, mx > 0 ? sc / mx : 0, mx > 0 ? .5f : 1); dst.set(ox, oy, ox + Math.round(W * S), oy + Math.round(H * S)); p.setFilterBitmap(false); c.drawBitmap(bm, null, dst, p);
            if (r[3] > r[1]) list(c);
            if (P.state == 1 && P.ui != null) postInvalidateOnAnimation(); else if (P.state == 2 && P.ui != null) postInvalidateDelayed(250);
        }
        void list(Canvas c) {
            float x0 = ox + r[0] * S, x1 = ox + r[2] * S, y0 = oy + r[1] * S, y1 = oy + r[3] * S; c.save(); c.clipRect(x0, y0, x1, y1); float pad = 3 * S, base = rowH / 2 - (t.ascent() + t.descent()) / 2;
            if (P.list.isEmpty()) { t.setColor(N.color(0)); t.setTextAlign(Paint.Align.CENTER); c.drawText(getString(R.string.empty), (x0 + x1) / 2, (y0 + y1) / 2, t); t.setTextAlign(Paint.Align.LEFT); }
            for (int i = (int) (sc / rowH); i < P.list.size(); i++) { float y = y0 + i * rowH - sc; if (y > y1) break; P.Item it = P.list.get(i); P.want(it); if (i == P.cur) { p.setColor(N.color(3)); c.drawRect(x0, y, x1, y + rowH, p); p.setColor(Color.BLACK); }
                t.setColor(N.color(i == P.cur ? 1 : 0)); String d = it.ms > 0 ? P.time(it.ms) : ""; float w = t.measureText(d); c.drawText(d, x1 - w - pad, y + base, t); String s = (i + 1) + ". " + it.label(); float av = x1 - x0 - w - 4 * pad; if (t.measureText(s) > av) { int k = t.breakText(s, true, av - t.measureText("…"), null); s = s.substring(0, Math.max(0, k)) + "…"; } c.drawText(s, x0 + pad, y + base, t); }
            c.restore();
        }
        int row(float y) { int i = (int) ((y - oy - r[1] * S + sc) / rowH); return i >= 0 && i < P.list.size() ? i : -1; }
        void hold() { int i = row(ly); if (i < 0 || moved) return; moved = true; performHapticFeedback(HapticFeedbackConstants.LONG_PRESS); P.Item it = P.list.get(i); dlg().setTitle(it.label()).setMessage(it.name).setPositiveButton(R.string.remove, (d, w) -> { int k = P.list.indexOf(it); if (k >= 0) P.remove(k); }).setNegativeButton(android.R.string.cancel, null).show(); }
        @Override public boolean onTouchEvent(MotionEvent e) {
            int a = e.getActionMasked(), x = (int) Math.floor((e.getX() - ox) / S), y = (int) Math.floor((e.getY() - oy) / S);
            if (a == MotionEvent.ACTION_DOWN) { inList = y >= r[1] && y < r[3] && r[3] > r[1]; moved = !fl.isFinished(); fl.abortAnimation(); lx = e.getX(); ly = dy = e.getY(); if (inList) { vt = VelocityTracker.obtain(); postDelayed(longp, ViewConfiguration.getLongPressTimeout()); } }
            if (inList) { if (vt != null) vt.addMovement(e);
                if (a == MotionEvent.ACTION_MOVE) { if (!moved && Math.abs(e.getY() - dy) > slop) { moved = true; removeCallbacks(longp); ly = e.getY(); } if (moved) { if (x >= 245 && lx > ox + 245 * S) sc = (y - r[1]) / (float) Math.max(1, r[3] - r[1]) * max(); else sc += ly - e.getY(); ly = e.getY(); } }
                else if (a == MotionEvent.ACTION_UP || a == MotionEvent.ACTION_CANCEL) { removeCallbacks(longp); if (a == MotionEvent.ACTION_UP) { if (!moved) { int i = row(e.getY()); if (i >= 0) P.play(i, 0); else if (P.list.isEmpty()) add(); } else if (vt != null) { vt.computeCurrentVelocity(1000); fl.fling(0, (int) sc, 0, (int) -vt.getYVelocity(), 0, 0, 0, (int) max()); } } if (vt != null) { vt.recycle(); vt = null; } inList = false; }
                refresh(); return true; }
            int k = a == MotionEvent.ACTION_DOWN ? 0 : a == MotionEvent.ACTION_UP ? 1 : a == MotionEvent.ACTION_MOVE ? 2 : a == MotionEvent.ACTION_CANCEL ? 3 : -1; if (k < 0) return true;
            int ev = N.touch(k, x, y, H); if (k == 1 && ev != 0) { performHapticFeedback(HapticFeedbackConstants.VIRTUAL_KEY); event(ev); } if (k == 1) P.save(); refresh(); return true;
        }
    }
}
