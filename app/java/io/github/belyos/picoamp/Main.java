package io.github.belyos.picoamp;

import android.app.Activity;
import android.app.AlertDialog;
import android.app.PendingIntent;
import android.app.PictureInPictureParams;
import android.app.RemoteAction;
import android.content.*;
import android.graphics.*;
import android.net.Uri;
import android.os.*;
import android.view.*;
import android.widget.EditText;
import android.widget.LinearLayout;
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
    static final int FILES = 1, TREE = 2, SKIN = 3, AVS = 4, EXPORT = 5, W = 275, MAXSKIN = 16 << 20; static final String MUSEUM = "https://skins.webamp.org/";
    static final int PREV = 1, PLAY = 2, PAUSE = 3, STOP = 4, NEXT = 5, OPEN = 6, SHUF = 7, REP = 8, PLWIN = 10, SEEK = 11, MENU = 14, MIN = 18, CLOSE = 19, PRESET = 20, ADD = 21, LOGO = 22;
    static boolean skinned; private boolean mini; private int miniState; private V v; private final Arch arch = new Arch(this); private LinearLayout root; private Ide ed; private Fx fx; private Tree tree; private Tree.Node node; private byte[] avsNow, avsSaved; private boolean scopeOn, full; private String scopeName = ""; private String[] code = {"", "", "", ""}; private Object backCb;

    @Override protected void onCreate(Bundle b) {
        super.onCreate(b); P.init(this);
        if (!skinned) { skinned = true; String s = P.sp().getString("skin", ""); if (s.isEmpty() || !use(new File(dir(), s))) N.skin(null); }
        P.push(); v = new V(this); root = new LinearLayout(this); root.setOrientation(LinearLayout.VERTICAL); root.addView(v, new LinearLayout.LayoutParams(-1, 0, 1)); setContentView(root); insets(); scopeOn = P.sp().getBoolean("scopeOn", false); pickScope(P.sp().getString("scope", "03 Achterbahn"), false); getWindow().getDecorView().setBackgroundColor(Color.BLACK); if (b == null) handle(getIntent());
    }
    @Override protected void onNewIntent(Intent i) { super.onNewIntent(i); handle(i); }
    @Override protected void onStart() { super.onStart(); P.ui = v::refresh; v.reveal(); v.refresh(); }
    @Override protected void onStop() { super.onStop(); P.ui = null; P.save(); }

    /* ---- floating window: the player part of the skin, 275 x 116 just fits into what Android allows ---- */
    private boolean shrink() {
        if (P.state == 0 || !getPackageManager().hasSystemFeature(android.content.pm.PackageManager.FEATURE_PICTURE_IN_PICTURE)) return false; mini = true; boolean ok = false; try { ok = enterPictureInPictureMode(miniLook()); } catch (RuntimeException e) { } if (!ok) mini = false; return ok;
    }
    private PictureInPictureParams miniLook() {
        miniState = P.state; boolean on = P.state == 1; ArrayList<RemoteAction> l = new ArrayList<>(); l.add(knob(android.R.drawable.ic_media_previous, R.string.prev, "prev")); l.add(knob(on ? android.R.drawable.ic_media_pause : android.R.drawable.ic_media_play, on ? R.string.pause : R.string.play, "pp")); l.add(knob(android.R.drawable.ic_media_next, R.string.next, "next"));
        return new PictureInPictureParams.Builder().setAspectRatio(new android.util.Rational(W, 116)).setSourceRectHint(new Rect(v.ox, v.oy, v.ox + Math.round(W * v.S), v.oy + Math.round(116 * v.S))).setActions(l).build();
    }
    private RemoteAction knob(int icon, int text, String act) { return new RemoteAction(android.graphics.drawable.Icon.createWithResource(this, icon), getString(text), getString(text), PendingIntent.getService(this, act.hashCode(), new Intent(this, Svc.class).setAction(act), PendingIntent.FLAG_IMMUTABLE)); }
    @Override public void onPictureInPictureModeChanged(boolean on, android.content.res.Configuration c) { super.onPictureInPictureModeChanged(on, c); mini = on; if (!on) v.size(v.getWidth(), v.getHeight()); v.refresh(); }

    private void handle(Intent i) {
        if (i == null || (i.getFlags() & Intent.FLAG_ACTIVITY_LAUNCHED_FROM_HISTORY) != 0) return; String a = i.getAction();
        if (Intent.ACTION_VIEW.equals(a) && i.getData() != null) imp(Collections.singletonList(i.getData()));
        else if (Intent.ACTION_SEND.equals(a)) { Uri u = i.getParcelableExtra(Intent.EXTRA_STREAM); String t = i.getStringExtra(Intent.EXTRA_TEXT); if (u != null) imp(Collections.singletonList(u)); else if (Arch.id(t) != null) arch.link(t); else if (t != null) ask(t); }
        i.setAction(Intent.ACTION_MAIN);
    }
    private void toast(String s) { Toast.makeText(this, s, Toast.LENGTH_LONG).show(); }

    /* ---- skins ---- */
    private File dir() { File f = new File(getFilesDir(), "skins"); f.mkdirs(); return f; }
    private boolean use(File f) { try { boolean ok = N.skin(Files.readAllBytes(f.toPath())); Svc.refresh(); return ok; } catch (IOException e) { return false; } }
    private void install(byte[] z, String name) {
        if (!N.skin(z)) { toast(getString(R.string.badskin)); return; } Svc.refresh();
        name = name.replaceAll("[^\\p{L}\\p{N} ._()-]", "_"); if (name.length() > 80) name = name.substring(name.length() - 80); if (name.startsWith(".")) name = "_" + name;
        try { Files.write(new File(dir(), name).toPath(), z); P.sp().edit().putString("skin", name).apply(); } catch (IOException e) { toast(e.toString()); } v.refresh();
    }
    private static byte[] slurp(InputStream in) throws IOException { return slurp(in, MAXSKIN); }
    static byte[] slurp(InputStream in, int max) throws IOException { ByteArrayOutputStream o = new ByteArrayOutputStream(); byte[] b = new byte[65536]; int n; while ((n = in.read(b)) > 0) { o.write(b, 0, n); if (o.size() > max) throw new IOException("> " + (max >> 20) + " MB"); } return o.toByteArray(); }
    /** Museum page links carry the skin's MD5; anything else must be a direct https link. */
    static String resolve(String text) {
        Matcher m = Pattern.compile("https?://\\S+").matcher(text); if (!m.find()) return null; String u = m.group();
        Matcher k = Pattern.compile("https?://(?:skins\\.webamp\\.org|cdn\\.webampskins\\.org|r2\\.webampskins\\.org)/skins?/([0-9a-fA-F]{32}).*").matcher(u);
        if (k.matches()) return "https://cdn.webampskins.org/skins/" + k.group(1).toLowerCase(Locale.ROOT) + ".wsz";
        return u.startsWith("https://") ? u : null;
    }
    private void fetch(String text) {
        if (Arch.id(text) != null) { arch.link(text); return; } String u = resolve(text); if (u == null) { toast(getString(R.string.badlink)); return; } toast(getString(R.string.loading));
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
        AlertDialog d = dlg().setTitle("Skins").setItems(l.toArray(new String[0]), (x, w) -> { if (w == 0) ask(null); else if (w == 1) pick(SKIN); else if (w == 2) { N.skin(null); Svc.refresh(); P.sp().edit().putString("skin", "").apply(); } else if (use(new File(dir(), fs[w - 3]))) P.sp().edit().putString("skin", fs[w - 3]).apply(); v.refresh(); }).create();
        d.show(); d.getListView().setOnItemLongClickListener((a, x, w, id) -> { if (w < 3) return false; new File(dir(), fs[w - 3]).delete(); toast(getString(R.string.deleted) + " " + fs[w - 3]); d.dismiss(); return true; });
    }

    /* ---- superscope ---- */
    private File sdir() { File f = new File(getFilesDir(), "scopes"); f.mkdirs(); return f; }
    private ArrayList<String> scopeList() { ArrayList<String> l = new ArrayList<>(); try { l.addAll(Arrays.asList(getAssets().list("scopes"))); } catch (IOException e) { } Collections.sort(l); String[] f = sdir().list(); if (f != null) { Arrays.sort(f, String.CASE_INSENSITIVE_ORDER); for (String x : f) if (!l.contains(x)) l.add(x); } return l; }
    private static byte[][] enc(String[] c) { byte[][] b = new byte[4][]; for (int i = 0; i < 4; i++) b[i] = c[i].getBytes(java.nio.charset.StandardCharsets.UTF_8); return b; }
    private void pickScope(String n, boolean show) {
        if (ed != null) closeEditor(); if (fx != null) closeFx();
        byte[] b = null; File f = new File(sdir(), n); try { if (f.isFile()) b = Files.readAllBytes(f.toPath()); else try (InputStream in = getAssets().open("scopes/" + n)) { b = slurp(in); } } catch (IOException e) { }
        if (b == null) { if (!show) return; toast(n); return; }
        if (n.endsWith(".avs")) { String er = N.loadavs(b); if (er != null && er.startsWith("!")) { toast(getString(R.string.badavs)); return; } scopeName = n; code = null; tree = null; avsNow = avsSaved = b; P.sp().edit().putString("scope", n).apply(); if (show) { v.hint(); if (er != null && !er.isEmpty()) toast(getString(R.string.partavs) + " " + er); } return; }
        String[] c = new String(b, java.nio.charset.StandardCharsets.UTF_8).split("\u0001", -1); code = new String[]{"", "", "", ""}; System.arraycopy(c, 0, code, 0, Math.min(4, c.length)); Ide.saved = code.clone(); scopeName = n; String er = N.setscope(enc(code), false); if (er != null) toast(er); P.sp().edit().putString("scope", n).apply(); if (show) v.hint();
    }
    /** Sort out what was handed over by looking inside: skin, preset, preset pack or music. */
    private void imp(List<Uri> us) {
        ContentResolver cr = getContentResolver(); P.meta.execute(() -> { ArrayList<Uri> music = new ArrayList<>(); int n = 0; String first = null, bad = null;
            for (Uri x : us) try { String name = P.nameOf(x); byte[] h = new byte[19]; int k = 0; try (InputStream in = cr.openInputStream(x)) { int r; while (k < 19 && (r = in.read(h, k, 19 - k)) > 0) k += r; }
                if (k == 19 && new String(h, "ISO-8859-1").equals("Nullsoft AVS Preset")) { byte[] z; try (InputStream in = cr.openInputStream(x)) { z = slurp(in); } String f = fresh(name, z); if (first == null) first = f; n++; }
                else if (k > 4 && h[0] == 'P' && h[1] == 'K') { boolean skin = false; int m = 0; try (java.util.zip.ZipInputStream zi = new java.util.zip.ZipInputStream(cr.openInputStream(x))) { java.util.zip.ZipEntry e; long tot = 0; while ((e = zi.getNextEntry()) != null && n < 5000) { String en = e.getName(); String l = en.toLowerCase(Locale.ROOT); if (l.matches("(.*/)?main\\.bmp")) { skin = true; break; } if (!l.endsWith(".avs")) continue; byte[] z = slurp(zi); if ((tot += z.length) > 300L << 20) break; if (z.length < 25 || !new String(z, 0, 19, "ISO-8859-1").equals("Nullsoft AVS Preset")) continue; String f = fresh(en.substring(en.lastIndexOf('/') + 1), z); if (first == null) first = f; n++; m++; } }
                    if (skin) { byte[] z; try (InputStream in = cr.openInputStream(x)) { z = slurp(in); } P.main.post(() -> install(z, name)); } else if (m == 0) music.add(x); }
                else if (k > 1 && h[0] == 'M' && h[1] == 'Z') { byte[] z; try (InputStream in = cr.openInputStream(x)) { z = slurp(in); } LinkedHashMap<String, byte[]> m = Nsis.presets(z); if (m.isEmpty()) bad = getString(R.string.noexe); for (Map.Entry<String, byte[]> e : m.entrySet()) { String f = fresh(e.getKey(), e.getValue()); if (first == null) first = f; n++; } } else music.add(x);
            } catch (Exception e) { bad = String.valueOf(e.getMessage()); }
            String f = first, b = bad; int c = n; P.main.post(() -> { if (b != null) toast(b); if (f != null) { if (c > 1) toast(c + " " + getString(R.string.presets)); if (!scopeOn) setScope(true); pickScope(f, true); } if (!music.isEmpty()) P.addUris(music, true); }); });
    }
    /** Like put, but a different preset of the same name is kept. */
    private String fresh(String name, byte[] z) throws IOException { name = name.replaceAll("(?i)\\.avs$", ""); for (int k = 1; ; k++) { String m = safe(k == 1 ? name : name + " (" + k + ")"); File f = new File(sdir(), m); if (!f.isFile() || k > 99 || Arrays.equals(Files.readAllBytes(f.toPath()), z)) return put(m, z); } }
    private static String safe(String name) { String m = name.replaceAll("(?i)\\.avs$", "").replaceAll("[^\\p{L}\\p{N} ._()-]", "_"); if (m.length() > 80) m = m.substring(0, 80); return m + ".avs"; }
    private String put(String name, byte[] z) throws IOException { String m = safe(name); Files.write(new File(sdir(), m).toPath(), z); return m; }
    private void stepScope(int d) { ArrayList<String> l = scopeList(); if (l.isEmpty()) return; int i = l.indexOf(scopeName); pickScope(l.get(((i < 0 ? 0 : i + d) + l.size()) % l.size()), true); }
    private void setScope(boolean on) { scopeOn = on; P.sp().edit().putBoolean("scopeOn", on).apply(); if (on) { N.getprefs(P.prefs); if (P.prefs[5] <= 0) { P.prefs[5] = 1; N.prefs(P.prefs); } v.hint(); } v.refresh(); }
    private void toggleScope() { setScope(!scopeOn); }
    private void scopes() {
        ArrayList<String> l = scopeList(); l.add(0, getString(R.string.newscope)); l.add(1, getString(R.string.newavs)); l.add(2, getString(R.string.loadavs)); l.add(3, getString(R.string.moreavs)); AlertDialog d = dlg().setTitle("Superscope").setItems(l.toArray(new String[0]), (x, w) -> { if (!scopeOn) setScope(true); if (w == 0) { Ide.saved = null; code = new String[]{"n=200;", "", "", "x=i*2-1; y=v;"}; N.setscope(enc(code), false); scopeName = getString(R.string.newscope); edit(); } else if (w == 1) newFx(); else if (w == 2) pick(AVS); else if (w == 3) web("https://winampheritage.com/"); else pickScope(l.get(w), true); }).create();
        d.show(); d.getListView().setOnItemLongClickListener((a, x, w, id) -> { File f = new File(sdir(), l.get(w)); if (w < 4 || !f.isFile()) return false; f.delete(); toast(getString(R.string.deleted) + " " + l.get(w)); d.dismiss(); return true; });
    }
    @SuppressWarnings("deprecation") private void full(boolean on) {
        full = on; boolean ed = this.ed != null || fx != null; View d = getWindow().getDecorView(); d.setSystemUiVisibility(on && !ed ? View.SYSTEM_UI_FLAG_FULLSCREEN | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY | View.SYSTEM_UI_FLAG_LAYOUT_STABLE : 0); v.setKeepScreenOn(on); setRequestedOrientation(on && !ed ? android.content.pm.ActivityInfo.SCREEN_ORIENTATION_SENSOR : android.content.pm.ActivityInfo.SCREEN_ORIENTATION_PORTRAIT);
        if (Build.VERSION.SDK_INT >= 33) { if (on && backCb == null) { android.window.OnBackInvokedCallback cb = this::back; backCb = cb; getOnBackInvokedDispatcher().registerOnBackInvokedCallback(0, cb); } else if (!on && backCb != null) { getOnBackInvokedDispatcher().unregisterOnBackInvokedCallback((android.window.OnBackInvokedCallback) backCb); backCb = null; } }
        root.requestApplyInsets(); v.refresh();
    }
    private void back() { if (ed != null) closeEditor(); else if (fx != null) { if (!fx.back()) closeFx(); } else if (full) full(false); }
    @SuppressWarnings("deprecation") @Override public void onBackPressed() { if (full) back(); else super.onBackPressed(); }
    private boolean fullBefore;
    private void edit() {
        if (code == null) { openFx(); return; }
        fullBefore = full; Context c = new ContextThemeWrapper(this, android.R.style.Theme_Material);
        ed = new Ide(c, code, scopeName, null, new Ide.Host() { @Override public String compile(byte[][] b, boolean keep) { return N.setscope(b, keep); } @Override public void save() { Main.this.save(); } @Override public void close() { closeEditor(); } @Override public void redraw() { if (ed != null) code = ed.code; v.refresh(); } });
        root.addView(ed, new LinearLayout.LayoutParams(-1, 0, 1.3f)); full(true);
    }
    /* ---- AVS presets ---- */
    private void openFx() {
        if (Tree.defs().isEmpty()) try (InputStream in = getAssets().open("avs.txt")) { Tree.learn(new String(slurp(in), java.nio.charset.StandardCharsets.UTF_8)); } catch (IOException e) { }
        if (tree == null) tree = Tree.read(avsNow); if (tree == null) return; fullBefore = full; fx = new Fx(new ContextThemeWrapper(this, android.R.style.Theme_Material), tree, scopeName.replaceAll("\\.avs$", ""), avsSaved, new Fx.Host() {
            @Override public AlertDialog.Builder dlg() { return Main.this.dlg(); } @Override public void apply(Tree.Node n) { swap(n, true); } @Override public void save() { saveFx(); } @Override public void close() { closeFx(); } @Override public void code(Tree.Node n, boolean draw) { editNode(n); if (draw && ed != null) ed.pen(); } });
        root.addView(fx, new LinearLayout.LayoutParams(-1, 0, 1.3f)); full(true);
    }
    private String swap(Tree.Node n, boolean keep) { tree = fx.tree; avsNow = tree.bytes(); String e = N.editavs(avsNow, n == null ? 0 : n.list() ? n.cfgNr : n.nr, keep); v.refresh(); return e; }
    private void closeFx() { root.removeView(fx); fx = null; full(fullBefore); }
    private void editNode(Tree.Node n) {
        String[] c = Tree.code(n); if (c == null) return; Tree.Def d = Tree.def(n); node = n; swap(n, true); fx.setVisibility(View.GONE);
        ed = new Ide(fx.getContext(), c, d.name, d.vars, new Ide.Host() { @Override public void save() { saveFx(); } @Override public void close() { closeEditor(); } @Override public void redraw() { v.refresh(); }
            @Override public String compile(byte[][] b, boolean keep) { String[] s = new String[4]; for (int i = 0; i < 4; i++) s[i] = c[i] == null ? null : new String(b[i], java.nio.charset.StandardCharsets.UTF_8); fx.remember(n); Tree.code(n, s); return swap(n, keep); } });
        root.addView(ed, new LinearLayout.LayoutParams(-1, 0, 1.3f)); full(true);
    }
    private void saveFx() {
        String o = scopeName.replaceAll("\\.avs$", ""); if (avsSaved != null && !P.sp().getBoolean("mine:" + scopeName, false)) o += " 2"; EditText n = new EditText(new ContextThemeWrapper(this, android.R.style.Theme_Material_Dialog_Alert)); n.setSingleLine(); n.setText(o); n.selectAll(); if (ed != null) ed.flush(); byte[] b = fx.tree.bytes();
        dlg().setTitle(R.string.save).setView(n).setPositiveButton(android.R.string.ok, (d, w) -> { if (n.getText().toString().trim().isEmpty()) return; try { scopeName = put(n.getText().toString().trim(), b); avsSaved = b; P.sp().edit().putString("scope", scopeName).putBoolean("mine:" + scopeName, true).apply(); if (fx != null) fx.named(scopeName.replaceAll("\\.avs$", ""), b); toast(getString(R.string.savedas) + " " + scopeName); } catch (IOException e) { toast(e.toString()); } })
            .setNeutralButton(R.string.export, (d, w) -> { avsNow = b; try { startActivityForResult(new Intent(Intent.ACTION_CREATE_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType("application/octet-stream").putExtra(Intent.EXTRA_TITLE, n.getText().toString().trim() + ".avs"), EXPORT); } catch (ActivityNotFoundException e) { toast(e.getMessage()); } }).setNegativeButton(android.R.string.cancel, null).show();
    }
    private void newFx() { byte[] b = null; try (InputStream in = getAssets().open("avs.txt")) { Tree.learn(new String(slurp(in), java.nio.charset.StandardCharsets.UTF_8)); } catch (IOException e) { return; } tree = new Tree(); Tree.place(Tree.make(Tree.key("36")), tree.root, true); b = tree.bytes(); N.loadavs(b); code = null; avsNow = b; avsSaved = null; scopeName = getString(R.string.newname); openFx(); }
    private void save() {
        if (ed != null) code = ed.code;
        EditText n = new EditText(new ContextThemeWrapper(this, android.R.style.Theme_Material_Dialog_Alert)); n.setSingleLine(); n.setText(scopeName.replaceAll("^\\d\\d ", "")); n.selectAll();
        dlg().setTitle(R.string.save).setView(n).setPositiveButton(android.R.string.ok, (d, w) -> { String s = n.getText().toString().trim().replaceAll("[^\\p{L}\\p{N} _-]", "_"); if (s.isEmpty()) return; if (s.length() > 60) s = s.substring(0, 60); try { Files.write(new File(sdir(), s).toPath(), String.join("\u0001", code).getBytes(java.nio.charset.StandardCharsets.UTF_8)); Ide.saved = code.clone(); scopeName = s; P.sp().edit().putString("scope", s).apply(); if (ed != null) ed.named(s); } catch (IOException e) { toast(e.toString()); } }).setNegativeButton(android.R.string.cancel, null).show();
    }
    private void closeEditor() { if (node == null) code = ed.code; else ed.flush(); getSystemService(android.view.inputmethod.InputMethodManager.class).hideSoftInputFromWindow(root.getWindowToken(), 0); root.removeView(ed); ed = null; if (node == null) { full(fullBefore); return; } node = null; fx.setVisibility(View.VISIBLE); fx.show(); full(true); }
    @SuppressWarnings("deprecation") private void insets() {
        root.setOnApplyWindowInsetsListener((x, i) -> { int t = i.getSystemWindowInsetTop(), b = i.getSystemWindowInsetBottom(); if (i.getDisplayCutout() != null) t = Math.max(t, i.getDisplayCutout().getSafeInsetTop()); root.setPadding(0, 0, 0, ed != null || fx != null ? b : 0); if (!full) { v.top = t; v.bot = b; v.size(v.getWidth(), v.getHeight()); } return i; });
    }

    /* ---- menus ---- */
    private void pick(int what) {
        Intent i = what == TREE ? new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE) : new Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType("*/*").putExtra(Intent.EXTRA_ALLOW_MULTIPLE, what == FILES || what == AVS);
        if (what == FILES || what == TREE) i.putExtra(android.provider.DocumentsContract.EXTRA_INITIAL_URI, android.provider.DocumentsContract.buildDocumentUri("com.android.externalstorage.documents", "primary:Music"));
        try { startActivityForResult(i, what); } catch (ActivityNotFoundException e) { toast(e.getMessage()); }
    }
    private void add() { dlg().setItems(new String[]{getString(R.string.files), getString(R.string.folder), "ModArchive"}, (d, w) -> { if (w == 2) arch.open(); else pick(w == 0 ? FILES : TREE); }).show(); }
    private void menu() { dlg().setTitle("Picoamp").setItems(new String[]{getString(R.string.files), getString(R.string.folder), "ModArchive", "Skins", "Superscope", getString(R.string.clear), getString(R.string.about)}, (d, w) -> { if (w == 0) pick(FILES); else if (w == 1) pick(TREE); else if (w == 2) arch.open(); else if (w == 3) skins(); else if (w == 4) scopes(); else if (w == 5) P.clear(); else dlg().setTitle("Picoamp " + ver()).setMessage(R.string.abouttext).setPositiveButton(android.R.string.ok, null).show(); }).show(); }
    private String ver() { try { return getPackageManager().getPackageInfo(getPackageName(), 0).versionName; } catch (Exception e) { return ""; } }
    private static final String[] PN = {"Flat", "Bass", "Rock", "Pop", "Techno", "Voice", "Treble"}; private static final float[][] PV = {{0, 0, 0, 0, 0, 0, 0, 0, 0, 0}, {8, 7, 5, 2, 0, 0, 0, 0, 0, 0}, {5, 3, -2, -4, -1, 2, 5, 6, 6, 6}, {-1, 2, 4, 5, 3, 0, -1, -1, -1, -1}, {5, 4, 0, -3, -3, 0, 5, 6, 6, 5}, {-6, -3, 1, 4, 5, 4, 2, 0, -2, -4}, {0, 0, 0, 0, 0, 2, 4, 6, 7, 8}};
    private void presets() { dlg().setItems(PN, (d, w) -> { N.getprefs(P.prefs); float mx = 0; for (int i = 0; i < 10; i++) { P.prefs[10 + i] = PV[w][i]; mx = Math.max(mx, PV[w][i]); } P.prefs[9] = -mx / 2; P.prefs[6] = 1; N.prefs(P.prefs); P.save(); v.refresh(); }).show(); }
    @Override protected void onActivityResult(int q, int r, Intent d) {
        if (r != RESULT_OK || d == null) return; if (q == EXPORT) { if (d.getData() != null && avsNow != null) try (OutputStream o = getContentResolver().openOutputStream(d.getData(), "wt")) { o.write(avsNow); toast(getString(R.string.exported)); } catch (Exception e) { toast(String.valueOf(e.getMessage())); } return; } int fl = Intent.FLAG_GRANT_READ_URI_PERMISSION; ContentResolver cr = getContentResolver();
        if (q == TREE && d.getData() != null) { try { cr.takePersistableUriPermission(d.getData(), fl); } catch (SecurityException e) { } toast(getString(R.string.scanning)); P.addTree(d.getData(), n -> toast(n + " " + getString(R.string.found))); return; }
        ArrayList<Uri> u = new ArrayList<>(); if (d.getClipData() != null) for (int i = 0; i < d.getClipData().getItemCount(); i++) u.add(d.getClipData().getItemAt(i).getUri()); else if (d.getData() != null) u.add(d.getData());
        if (q == SKIN) { if (!u.isEmpty()) P.meta.execute(() -> { try (InputStream in = cr.openInputStream(u.get(0))) { byte[] z = slurp(in); String n = P.nameOf(u.get(0)); P.main.post(() -> install(z, n)); } catch (Exception e) { P.main.post(() -> toast(getString(R.string.failed) + " " + e.getMessage())); } }); return; }
        if (q == AVS) { imp(u); return; }
        for (Uri x : u) try { cr.takePersistableUriPermission(x, fl); } catch (SecurityException e) { } P.addUris(u, true);
    }
    void event(int e) {
        switch (e) { case PREV: P.step(-1); break; case PLAY: P.resume(); break; case PAUSE: P.playPause(); break; case STOP: P.stop(); break; case NEXT: P.step(1); break; case OPEN: case ADD: add(); break; case SHUF: case REP: P.save(); P.prepare(); break; case SEEK: P.seek(N.val()); break; case MENU: menu(); break; case MIN: if (!shrink()) moveTaskToBack(true); break; case CLOSE: P.stop(); finishAndRemoveTask(); break; case PRESET: presets(); break; case LOGO: toggleScope(); break; }
    }

    /** Draws the 275 px wide skin scaled up, with crisp playlist text on top. */
    final class V extends View {
        Bitmap bm; int H = 420, ox, oy, top, bot; float S = 1; final int[] r = new int[4]; final Paint p = new Paint(), t = new Paint(Paint.ANTI_ALIAS_FLAG | Paint.SUBPIXEL_TEXT_FLAG); final Rect dst = new Rect(), src = new Rect(); final RectF rc = new RectF();
        float sc, rowH, dy, lx, ly; boolean inList, moved; final OverScroller fl; VelocityTracker vt; final int slop; final Runnable longp = this::hold;
        V(Context c) { super(c); fl = new OverScroller(c); slop = ViewConfiguration.get(c).getScaledTouchSlop(); setHapticFeedbackEnabled(true); setContentDescription("Picoamp");
            gd = new GestureDetector(c, new GestureDetector.SimpleOnGestureListener() {
                @Override public boolean onDown(MotionEvent e) { return true; }
                @Override public boolean onDoubleTap(MotionEvent e) { if (ed == null && fx == null) full(!full); return true; }
                @Override public boolean onSingleTapConfirmed(MotionEvent e) { hint(); return true; }
                @Override public void onLongPress(MotionEvent e) { performHapticFeedback(HapticFeedbackConstants.LONG_PRESS); if (ed == null && fx == null) edit(); }
                @Override public boolean onFling(MotionEvent a, MotionEvent b, float vx, float vy) { if (ed != null || fx != null || Math.abs(vx) < Math.abs(vy)) return false; stepScope(vx < 0 ? 1 : -1); return true; } }); }
        final GestureDetector gd; Bitmap sb; long hintAt = -9999; boolean inScope;
        void hint() { hintAt = SystemClock.uptimeMillis(); refresh(); }
        void drawScope(Canvas c, int x0, int y0, int x1, int y1) {
            int w = x1 - x0, h = y1 - y0; if (w < 20 || h < 20) return; int fy1 = y1; if (code == null && h > w) { p.setColor(Color.BLACK); c.drawRect(x0, y0, x1, y1, p); y0 += (h - w) / 2; h = w; y1 = y0 + h; } /* presets are made for wide pictures */ float q = Math.min(1, Math.min(960f / w, Math.min(1100f / h, (float) Math.sqrt(420000f / ((float) w * h))))); int bw = Math.max(16, Math.round(w * q)), bh = Math.max(16, Math.round(h * q)); if (sb == null || sb.getWidth() != bw || sb.getHeight() != bh) sb = Bitmap.createBitmap(bw, bh, Bitmap.Config.ARGB_8888);
            N.scope(sb); dst.set(x0, y0, x1, y1); p.setFilterBitmap(true); c.drawBitmap(sb, null, dst, p); if (ed != null) ed.trace(c, p); long age = SystemClock.uptimeMillis() - hintAt;
            if (age < 3500) { int al = age < 2800 ? 255 : (int) (255 * (3500 - age) / 700); t.setTextAlign(Paint.Align.CENTER); t.setColor(Color.WHITE); t.setAlpha(al); t.setShadowLayer(6, 0, 0, Color.BLACK); float ts = t.getTextSize(), cx = (x0 + x1) / 2f, cy = fy1 - ts * 2.6f; c.drawText(scopeName, cx, cy, t); t.setTextSize(ts * .72f); t.setAlpha(al * 3 / 4); c.drawText(getString(R.string.scopehint), cx, cy + ts * 1.3f, t); t.setTextSize(ts); t.clearShadowLayer(); t.setAlpha(255); t.setTextAlign(Paint.Align.LEFT); }
            if (P.ui != null) postInvalidateOnAnimation();
        }
        @Override protected void onSizeChanged(int w, int h, int a, int b) { size(w, h); }
        void size(int w, int h) { if (full || mini) return; h -= top + bot; if (w <= 0 || h <= 0) return; S = Math.min(w / (float) W, h / 380f); H = (int) (h / S); ox = (int) ((w - W * S) / 2); oy = top; if (bm == null || bm.getHeight() != H) bm = Bitmap.createBitmap(W, H, Bitmap.Config.ARGB_8888); rowH = Math.max(15 * S, 34 * getResources().getDisplayMetrics().density); t.setTextSize(rowH * .46f); reveal(); refresh(); }
        void refresh() { postInvalidateOnAnimation(); }
        float max() { return Math.max(0, P.list.size() * rowH - (r[3] - r[1]) * S); }
        void reveal() { if (rowH <= 0 || bm == null) return; N.rect(H, r); float y = P.cur * rowH, h = (r[3] - r[1]) * S; if (P.cur >= 0 && (y < sc || y + rowH > sc + h)) sc = y - h / 3; sc = Math.max(0, Math.min(sc, max())); }
        int seen = -2;
        @Override protected void onDraw(Canvas c) {
            if (mini && bm != null) { if (miniState != P.state) try { setPictureInPictureParams(miniLook()); } catch (RuntimeException e) { } N.draw(bm, H, 0, 1); src.set(0, 0, W, 116); dst.set(0, 0, getWidth(), getHeight()); p.setFilterBitmap(getWidth() < 2 * W); c.drawBitmap(bm, src, dst, p); if (P.state == 1 && P.ui != null) postInvalidateOnAnimation(); else if (P.state == 2 && P.ui != null) postInvalidateDelayed(250); return; }
            if (full) { drawScope(c, 0, 0, getWidth(), getHeight()); return; }
            if (bm == null) return; N.rect(H, r); if (seen != P.cur) { seen = P.cur; if (!inList) reveal(); } if (fl.computeScrollOffset()) { sc = fl.getCurrY(); postInvalidateOnAnimation(); } float mx = max(); sc = Math.max(0, Math.min(sc, mx));
            N.draw(bm, H, mx > 0 ? sc / mx : 0, mx > 0 ? .5f : 1); dst.set(ox, oy, ox + Math.round(W * S), oy + Math.round(H * S)); p.setFilterBitmap(false); c.drawBitmap(bm, null, dst, p);
            if (r[3] > r[1]) { if (scopeOn) drawScope(c, ox + Math.round(r[0] * S), oy + Math.round(r[1] * S), ox + Math.round(r[2] * S), oy + Math.round(r[3] * S)); else list(c); }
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
            if (a == MotionEvent.ACTION_DOWN) inScope = full || scopeOn && y >= r[1] && y < r[3] && r[3] > r[1] && x >= r[0] && x < r[2];
            if (ed != null && ed.draw) return ed.stroke(e, getWidth(), getHeight());
            if (inScope) return gd.onTouchEvent(e);
            if (a == MotionEvent.ACTION_DOWN) { inList = !scopeOn && y >= r[1] && y < r[3] && r[3] > r[1]; moved = !fl.isFinished(); fl.abortAnimation(); lx = e.getX(); ly = dy = e.getY(); if (inList) { vt = VelocityTracker.obtain(); postDelayed(longp, ViewConfiguration.getLongPressTimeout()); } }
            if (inList) { if (vt != null) vt.addMovement(e);
                if (a == MotionEvent.ACTION_MOVE) { if (!moved && Math.abs(e.getY() - dy) > slop) { moved = true; removeCallbacks(longp); ly = e.getY(); } if (moved) { if (x >= 245 && lx > ox + 245 * S) sc = (y - r[1]) / (float) Math.max(1, r[3] - r[1]) * max(); else sc += ly - e.getY(); ly = e.getY(); } }
                else if (a == MotionEvent.ACTION_UP || a == MotionEvent.ACTION_CANCEL) { removeCallbacks(longp); if (a == MotionEvent.ACTION_UP) { if (!moved) { int i = row(e.getY()); if (i >= 0) P.play(i, 0); else if (P.list.isEmpty()) add(); } else if (vt != null) { vt.computeCurrentVelocity(1000); fl.fling(0, (int) sc, 0, (int) -vt.getYVelocity(), 0, 0, 0, (int) max()); } } if (vt != null) { vt.recycle(); vt = null; } inList = false; }
                refresh(); return true; }
            int k = a == MotionEvent.ACTION_DOWN ? 0 : a == MotionEvent.ACTION_UP ? 1 : a == MotionEvent.ACTION_MOVE ? 2 : a == MotionEvent.ACTION_CANCEL ? 3 : -1; if (k < 0) return true;
            int ev = N.touch(k, x, y, H); if (k == 1 && ev != 0) { performHapticFeedback(HapticFeedbackConstants.VIRTUAL_KEY); event(ev); } if (k == 1) P.save(); refresh(); return true;
        }
    }
}
