package io.github.belyos.picoamp;

import android.app.Activity;
import android.app.AlertDialog;
import android.app.Dialog;
import android.content.ContentValues;
import android.content.Intent;
import android.net.Uri;
import android.os.Build;
import android.util.Xml;
import android.view.*;
import android.view.inputmethod.EditorInfo;
import android.view.inputmethod.InputMethodManager;
import android.widget.*;
import java.io.*;
import java.net.HttpURLConnection;
import java.net.URL;
import java.util.*;
import java.util.regex.Matcher;
import java.util.regex.Pattern;
import org.xmlpull.v1.XmlPullParser;

/** The Mod Archive: search through its official XML API (personal key) and downloads by link. */
final class Arch {
    static final String SITE = "https://modarchive.org/", API = "https://api.modarchive.org/"; static final int MAX = 64 << 20;
    static final class Mod { String title = "", file = "", fmt = "", url = "", size = "", artist = ""; }
    static final class Page { final ArrayList<Mod> mods = new ArrayList<>(); String error, sponsor = ""; int pages; }
    private final Activity a; private String q = ""; private int page, gen; private boolean busy; private Page last;
    Arch(Activity a) { this.a = a; }

    /** Module id from any modarchive.org page or download link, or null. */
    static String id(String s) { if (s == null || !s.contains("modarchive.org")) return null; Matcher m = Pattern.compile("(?:moduleid|query)=(\\d{1,9})").matcher(s); return m.find() ? m.group(1) : null; }
    private void toast(String s) { Toast.makeText(a, s, Toast.LENGTH_LONG).show(); }
    private String s(int id) { return a.getString(id); }
    private AlertDialog.Builder dlg() { return new AlertDialog.Builder(a, android.R.style.Theme_Material_Dialog_Alert); }
    static HttpURLConnection get(String u) throws IOException { HttpURLConnection c = (HttpURLConnection) new URL(u).openConnection(); c.setConnectTimeout(15000); c.setReadTimeout(30000); c.setRequestProperty("User-Agent", "Picoamp"); int r = c.getResponseCode(); if (r != 200) { c.disconnect(); throw new IOException("HTTP " + r); } return c; }

    static Page parse(InputStream in) throws Exception {
        XmlPullParser x = Xml.newPullParser(); x.setInput(in, null); Page p = new Page(); Mod m = null; boolean sp = false; String tag = "", parent = "", artist = ""; ArrayDeque<String> st = new ArrayDeque<>();
        for (int e = x.getEventType(); e != XmlPullParser.END_DOCUMENT; e = x.next()) {
            if (e == XmlPullParser.START_TAG) { tag = x.getName(); st.push(tag); if (tag.equals("module")) { m = new Mod(); } else if (tag.equals("sponsor")) sp = true; }
            else if (e == XmlPullParser.END_TAG) { String n = x.getName(); if (!st.isEmpty()) st.pop(); if (n.equals("module") && m != null) { if (!m.url.isEmpty()) p.mods.add(m); m = null; } else if (n.equals("sponsor")) sp = false; tag = ""; }
            else if (e == XmlPullParser.TEXT && !tag.isEmpty()) { String t = x.getText().trim(); if (t.isEmpty()) continue; boolean top = st.size() > 1 && m != null; if (top) { Iterator<String> i = st.iterator(); i.next(); parent = i.next(); }
                if (m != null) { if (parent.equals("module")) switch (tag) { case "songtitle": m.title += t; break; case "filename": m.file += t; break; case "format": m.fmt += t; break; case "url": m.url += t; break; case "size": m.size += t; break; } else if (tag.equals("alias") && m.artist.isEmpty()) m.artist = t; }
                else if (sp && tag.equals("text")) p.sponsor += t; else if (tag.equals("error")) p.error = t; else if (tag.equals("totalpages")) try { p.pages = Integer.parseInt(t); } catch (NumberFormatException z) { } }
        }
        return p;
    }

    /** Fetch a module, store it where the user can find it, add it to the playlist and play. */
    void download(String url, String name) {
        toast(s(R.string.fetching)); P.meta.execute(() -> { try {
            HttpURLConnection c = get(url); String n = name, cd = c.getHeaderField("Content-Disposition"); if (cd != null) { Matcher m = Pattern.compile("filename=\"?([^\";]+)").matcher(cd); if (m.find()) n = m.group(1); } if (n == null || n.isEmpty()) { n = Uri.decode(url.substring(url.lastIndexOf('#') + 1)); if (n.contains("/")) n = "module.mod"; } n = n.replaceAll("[\\\\/:*?\"<>|\\p{Cntrl}]", "_"); if (n.length() > 100) n = n.substring(n.length() - 100);
            byte[] b; try (InputStream in = c.getInputStream()) { b = Main.slurp(in, MAX); } if (b.length < 64 || new String(b, 0, 15, "ISO-8859-1").toLowerCase(Locale.ROOT).contains("<html") || b[0] == '<') throw new IOException(s(R.string.nomod));
            Uri u = store(n, b); P.main.post(() -> P.addUris(Collections.singletonList(u), true));
        } catch (Exception e) { P.main.post(() -> toast(s(R.string.failed) + " " + e.getMessage())); } });
    }
    private Uri store(String n, byte[] b) throws IOException {
        if (Build.VERSION.SDK_INT >= 29) { ContentValues v = new ContentValues(); v.put("_display_name", n); v.put("mime_type", "application/octet-stream"); v.put("relative_path", "Download/Picoamp"); Uri u = a.getContentResolver().insert(android.provider.MediaStore.Downloads.EXTERNAL_CONTENT_URI, v); if (u == null) throw new IOException("MediaStore"); try (OutputStream o = a.getContentResolver().openOutputStream(u)) { o.write(b); } return u; }
        File d = new File(a.getFilesDir(), "mods"); d.mkdirs(); File f = new File(d, n); try (FileOutputStream o = new FileOutputStream(f)) { o.write(b); } return Uri.fromFile(f);
    }
    void link(String text) { String id = id(text); if (id != null) download(API + "downloads.php?moduleid=" + id, null); else toast(s(R.string.badlink)); }

    void open() { String k = P.sp().getString("makey", ""); if (k.isEmpty()) setup(); else search(k); }
    void setup() {
        EditText e = new EditText(new ContextThemeWrapper(a, android.R.style.Theme_Material_Dialog_Alert)); e.setHint(R.string.makey); e.setSingleLine(); e.setText(P.sp().getString("makey", ""));
        dlg().setTitle("The Mod Archive").setMessage(R.string.mahelp).setView(e).setPositiveButton(android.R.string.ok, (d, w) -> { String t = e.getText().toString().trim(); if (id(t) != null) { link(t); return; } P.sp().edit().putString("makey", t).apply(); if (!t.isEmpty()) search(t); }).setNeutralButton(R.string.website, (d, w) -> web(SITE)).setNegativeButton(android.R.string.cancel, null).show();
    }
    private void web(String u) { try { a.startActivity(new Intent(Intent.ACTION_VIEW, Uri.parse(u))); } catch (RuntimeException e) { toast(u); } }

    private void search(String key) {
        Dialog d = new Dialog(a, android.R.style.Theme_Material_NoActionBar); android.content.Context c = d.getContext(); float dp = a.getResources().getDisplayMetrics().density; int pad = (int) (12 * dp);
        LinearLayout l = new LinearLayout(c); l.setOrientation(LinearLayout.VERTICAL); l.setBackgroundColor(0xFF14121E); l.setOnApplyWindowInsetsListener((v, i) -> { v.setPadding(0, i.getSystemWindowInsetTop(), 0, i.getSystemWindowInsetBottom()); return i; });
        LinearLayout bar = new LinearLayout(c); bar.setPadding(pad, pad / 2, pad, 0); EditText e = new EditText(c); e.setSingleLine(); e.setHint(R.string.mahint); e.setImeOptions(EditorInfo.IME_ACTION_SEARCH); e.setText(q); bar.addView(e, new LinearLayout.LayoutParams(0, -2, 1)); Button k = new Button(c, null, android.R.attr.borderlessButtonStyle); k.setText(R.string.key); bar.addView(k); l.addView(bar);
        TextView st = new TextView(c); st.setPadding(pad, 0, pad, pad / 2); st.setTextColor(0xFFFFC454); st.setTextSize(12); l.addView(st);
        ArrayList<Mod> r = new ArrayList<>(); BaseAdapter ad = new BaseAdapter() {
            @Override public int getCount() { return r.size(); } @Override public Object getItem(int i) { return r.get(i); } @Override public long getItemId(int i) { return i; }
            @Override public View getView(int i, View v, ViewGroup g) { TwoLineListItem t = (TwoLineListItem) (v != null ? v : LayoutInflater.from(c).inflate(android.R.layout.simple_list_item_2, g, false)); Mod m = r.get(i); t.getText1().setText(m.title.isEmpty() ? m.file : m.title); t.getText2().setText(m.file + "  \u00B7  " + m.fmt + "  \u00B7  " + m.size + (m.artist.isEmpty() ? "" : "  \u00B7  " + m.artist)); return t; } };
        ListView v = new ListView(c); v.setAdapter(ad); l.addView(v, new LinearLayout.LayoutParams(-1, 0, 1)); Button cl = new Button(c, null, android.R.attr.borderlessButtonStyle); cl.setText(R.string.close); cl.setOnClickListener(x -> d.dismiss()); l.addView(cl);
        Runnable load = () -> { if (busy || q.isEmpty()) return; busy = true; int g = gen, n = page + 1; st.setText(R.string.searching); String u = API + "xml-tools.php?key=" + Uri.encode(key) + "&request=search&type=filename_or_songtitle&query=" + Uri.encode(q) + "&page=" + n;
            P.meta.execute(() -> { Page p; try (InputStream in = get(u).getInputStream()) { p = parse(in); } catch (Exception x) { p = new Page(); p.error = String.valueOf(x.getMessage()).replace(key, "***"); } Page f = p; P.main.post(() -> { busy = false; if (g != gen || !d.isShowing()) return; if (f.error != null) { st.setText(f.error); page = 1 << 20; return; } page = n; last = f; r.addAll(f.mods); ad.notifyDataSetChanged(); st.setText(r.isEmpty() ? s(R.string.nothing) : r.size() + (n < f.pages ? "+" : "") + " " + s(R.string.hits) + (f.sponsor.isEmpty() ? "" : "  \u00B7  " + f.sponsor)); }); }); };
        v.setOnScrollListener(new AbsListView.OnScrollListener() { @Override public void onScrollStateChanged(AbsListView w, int s) { } @Override public void onScroll(AbsListView w, int f, int n, int t) { if (t > 0 && f + n >= t - 5 && last != null && page < last.pages && !busy) load.run(); } });
        v.setOnItemClickListener((p, w, i, id) -> download(r.get(i).url, r.get(i).file));
        e.setOnEditorActionListener((w, x, y) -> { q = e.getText().toString().trim(); gen++; page = 0; last = null; busy = false; r.clear(); ad.notifyDataSetChanged(); a.getSystemService(InputMethodManager.class).hideSoftInputFromWindow(e.getWindowToken(), 0); if (id(q) != null) link(q); else load.run(); return true; });
        k.setOnClickListener(x -> { d.dismiss(); setup(); }); d.setContentView(l); page = 0; last = null; d.show(); if (!q.isEmpty()) load.run(); else { e.requestFocus(); d.getWindow().setSoftInputMode(WindowManager.LayoutParams.SOFT_INPUT_STATE_VISIBLE | WindowManager.LayoutParams.SOFT_INPUT_ADJUST_RESIZE); }
    }
}
