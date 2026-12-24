package io.github.belyos.picoamp;

import android.content.Context;
import android.graphics.*;
import android.text.*;
import android.text.style.BackgroundColorSpan;
import android.text.style.ForegroundColorSpan;
import android.view.*;
import android.widget.*;
import java.io.IOException;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;
import java.util.*;

/** Scope editor: colours, completion, error marks, live values, numbers you can drag and doodles that become code. */
final class Ide extends LinearLayout {
    static final int MINT = 0xFF6EFFBE, PINK = 0xFFFF7A9A, GOLD = 0xFFFFC454, GREY = 0xFF8A84A8, WHITE = 0xFFE8E4FF; private static final int[] ORDER = {3, 1, 2, 0};
    interface Host { void save(); void close(); void redraw(); String compile(byte[][] code, boolean keep); }
    private final boolean flow;
    static String[] saved; String[] code; boolean draw; private final Host host; private Pico pico; private final boolean avs; private final float dp; private final TextView st; private final Ed ed; private final LinearLayout chips; private final HorizontalScrollView bar; private final TextView[] tab = new TextView[4]; private final TextView pen;
    private int sec = 3; private boolean mute; private TreeSet<String> vars = new TreeSet<>(); private final ArrayDeque<String[]> undo = new ArrayDeque<>(); private long undoAt; private String name, watch; private int errSec = -1, errAt; private String errText; private Pico.Tok warn;
    private float[] px = new float[4096], py = new float[4096]; private int pn; private final Path path = new Path();

    /** names: the variables of an AVS effect, null for a scope. Parts that are null in code do not exist there. */
    Ide(Context c, String[] code, String name, String[] names, Host h) {
        super(c); host = h; avs = names != null; flow = avs && Arrays.asList(names).contains("alpha") && Arrays.asList(names).contains("d"); this.name = name; this.code = code.clone(); for (int i = 0; i < 4; i++) if (code[i] == null) this.code[i] = ""; dp = getResources().getDisplayMetrics().density; setOrientation(VERTICAL); setBackgroundColor(0xFF14121E);
        { String f = ""; String l = Locale.getDefault().getLanguage().equals("de") ? "de" : "en"; try (InputStream in = c.getAssets().open("help/" + l + ".txt")) { f = new String(Main.slurp(in, 1 << 16), StandardCharsets.UTF_8); } catch (IOException e) { } pico = new Pico(f, names); }
        LinearLayout top = new LinearLayout(c); for (int i : ORDER) { TextView t = tab[i] = key(Pico.SEC[i], x -> show(i)); top.addView(t, new LayoutParams(0, (int) (44 * dp), 1.2f)); if (code[i] == null) t.setVisibility(GONE); }
        top.addView(key("\u21B6", x -> back()), new LayoutParams(0, (int) (44 * dp), .8f)); top.addView(pen = key("\u270E", x -> { draw = !draw; pn = 0; path.reset(); hideKeys(); info(); host.redraw(); }), new LayoutParams(0, (int) (44 * dp), .8f)); top.addView(key("\u2713", x -> host.save()), new LayoutParams(0, (int) (44 * dp), .8f)); top.addView(key(avs ? "\u2190" : "\u2715", x -> host.close()), new LayoutParams(0, (int) (44 * dp), .8f)); addView(top);
        pen.setContentDescription(c.getString(R.string.draw)); if (avs && !Arrays.asList(names).contains("drawmode") && !flow) pen.setVisibility(GONE); st = new TextView(c); st.setTypeface(Typeface.MONOSPACE); st.setTextSize(12); st.setPadding((int) (10 * dp), (int) (4 * dp), (int) (10 * dp), (int) (4 * dp)); st.setMinLines(2); st.setMaxLines(2); st.setEllipsize(TextUtils.TruncateAt.END); addView(st);
        ed = new Ed(c); addView(ed, new LayoutParams(-1, 0, 1)); chips = new LinearLayout(c); bar = new HorizontalScrollView(c); bar.setHorizontalScrollBarEnabled(false); bar.setBackgroundColor(0xFF221E33); bar.addView(chips); addView(bar, new LayoutParams(-1, (int) (46 * dp)));
        vars = Pico.vars(this.code); int s = 3; for (int i : new int[]{0, 2, 1, 3}) if (code[i] != null && (s == 3 && code[3] == null || !code[i].trim().isEmpty())) s = i; show(s);
    }
    private TextView key(String s, OnClickListener l) { TextView t = new TextView(getContext()); t.setText(s); t.setGravity(Gravity.CENTER); t.setTextColor(WHITE); t.setTextSize(s.length() == 1 ? 19 : 13); t.setTypeface(Typeface.MONOSPACE); TypedValue v = new TypedValue(); getContext().getTheme().resolveAttribute(android.R.attr.selectableItemBackground, v, true); t.setBackgroundResource(v.resourceId); t.setOnClickListener(l); return t; }
    private static final class TypedValue extends android.util.TypedValue { }
    @Override protected void onAttachedToWindow() { super.onAttachedToWindow(); post(this::info); }
    /** Start with the pen in hand. */
    void pen() { draw = true; info(); host.redraw(); }
    void hideKeys() { getContext().getSystemService(android.view.inputmethod.InputMethodManager.class).hideSoftInputFromWindow(getWindowToken(), 0); }
    void named(String n) { name = n; info(); }

    private void show(int s) { sec = s; mute = true; ed.setText(code[s]); mute = false; paint(); info(); chips(); }
    private void remember() { long t = android.os.SystemClock.uptimeMillis(); if (t - undoAt > 900) { undo.push(code.clone()); if (undo.size() > 60) undo.removeLast(); } undoAt = t; }
    private void back() { if (undo.isEmpty()) return; code = undo.pop(); undoAt = 0; vars = Pico.vars(code); int at = Math.max(0, ed.getSelectionStart()); show(sec); ed.setSelection(Math.min(at, ed.length())); run(false); }

    /** Compile. The running picture keeps its variables unless the init part changed. */
    private void run(boolean keep) {
        byte[][] b = new byte[4][]; for (int i = 0; i < 4; i++) b[i] = code[i].getBytes(StandardCharsets.UTF_8); String e = host.compile(b, keep); errSec = -1; warn = null; vars = Pico.vars(code);
        if (e != null) { for (int i = 0; i < 4; i++) if (e.startsWith(Pico.SEC[i])) errSec = i; int p = N.errpos(); if (errSec >= 0) errAt = avs ? lines(code[errSec], p) : new String(b[errSec], 0, Math.min(p, b[errSec].length), StandardCharsets.UTF_8).length(); errText = e; }
        else for (int i : ORDER) if ((warn = pico.orphan(code[i], vars)) != null) { errSec = i; errAt = warn.a; errText = null; break; }
        paint(); info(); chips(); host.redraw();
    }
    /** Apply what was typed in the last moment. */
    void flush() { if (dirty) { removeCallbacks(later); later.run(); } }
    /** Presets have two characters per line end, the text field has one. */
    private static int lines(String s, int p) { s = s.replace("\n", "\r\n"); return s.substring(0, Math.min(p, s.length())).replace("\r", "").length(); }
    private boolean dirty; private boolean keep = true; private final Runnable later = () -> { dirty = false; boolean k = this.keep; this.keep = true; run(k); };
    private void edited(String s) { if (s.equals(code[sec])) return; remember(); if (sec == 0) keep = false; code[sec] = s; dirty = true; removeCallbacks(later); postDelayed(later, 200); paint(); }

    /* ---- looks ---- */
    private void paint() {
        Editable s = ed.getText(); for (Object o : s.getSpans(0, s.length(), ForegroundColorSpan.class)) s.removeSpan(o); for (Object o : s.getSpans(0, s.length(), BackgroundColorSpan.class)) s.removeSpan(o);
        ArrayList<Pico.Tok> l = Pico.scan(s); for (Pico.Tok t : l) { int c = t.k == Pico.REM ? 0xFF6B6688 : t.k == Pico.NUM ? GOLD : t.k == Pico.FN ? 0xFF7FC8FF : t.k == Pico.ID ? pico.help.containsKey(t.s) ? MINT : WHITE : GREY; s.setSpan(new ForegroundColorSpan(c), t.a, t.b, Spanned.SPAN_EXCLUSIVE_EXCLUSIVE); }
        if (errSec == sec && s.length() > 0) { int a = Math.min(errAt, s.length() - 1), b = a + 1; for (Pico.Tok t : l) if (t.a <= errAt && t.b >= errAt) { a = t.a; b = t.b; if (t.b > errAt) break; } s.setSpan(new BackgroundColorSpan(warn != null ? 0x55FFC454 : 0x77FF3860), a, Math.max(b, a + 1), Spanned.SPAN_EXCLUSIVE_EXCLUSIVE); }
        for (int i = 0; i < 4; i++) { tab[i].setTextColor(i == errSec ? warn != null ? GOLD : PINK : i == sec ? MINT : GREY); tab[i].setTypeface(Typeface.MONOSPACE, i == sec ? Typeface.BOLD : Typeface.NORMAL); }
        pen.setTextColor(draw ? MINT : WHITE);
    }
    private String word() { int e = ed.getSelectionStart(), a = e; CharSequence s = ed.getText(); if (e < 0 || e > s.length()) return ""; while (a > 0 && (Character.isLetterOrDigit(s.charAt(a - 1)) || s.charAt(a - 1) == '_')) a--; String w = s.subSequence(a, e).toString().toLowerCase(Locale.ROOT); return w.isEmpty() || Character.isDigit(w.charAt(0)) ? "" : w; }
    private String full() { int p = ed.getSelectionStart(); for (Pico.Tok t : Pico.scan(ed.getText())) if ((t.k == Pico.ID || t.k == Pico.FN) && t.a <= p && t.b >= p) return t.s; return ""; }
    private String fix() { if (errSec != sec) return null; String s = code[sec]; for (Pico.Tok t : Pico.scan(s)) if (t.a == errAt && (t.k == Pico.FN || t.k == Pico.ID)) { boolean call = t.k == Pico.FN; if (warn == null && (!call || pico.fn(t.s))) return null; return pico.nearest(t.s, call, vars); } return null; }
    void info() {
        removeCallbacks(tick); watch = null; if (pen != null) pen.setTextColor(draw ? MINT : WHITE);
        if (draw) { say(getContext().getString(flow ? R.string.flowhint : R.string.drawhint), MINT); return; }
        String f = fix(); if (errSec >= 0) { String m = warn != null ? Pico.SEC[errSec] + ": " + warn.s + " " + getContext().getString(R.string.unset) : errText; say(m + (f != null ? "\n" + getContext().getString(R.string.meant) + " " + f + "?" : ""), warn != null ? GOLD : PINK); return; }
        String w = full(); String[] h = pico.help.get(w); boolean var = !w.isEmpty() && !pico.fn(w); if (var && (h != null || vars.contains(w))) { watch = w; tick.run(); return; } if (h != null) { say(h[0] + "\n" + h[1], WHITE); return; }
        say(name + (avs || Arrays.equals(code, saved) ? "" : " \u00B7 " + getContext().getString(R.string.unsaved)) + "\n" + getContext().getString(R.string.idehint), MINT);
    }
    private void say(String s, int c) { st.setText(s); st.setTextColor(c); }
    private final Runnable tick = new Runnable() { @Override public void run() { if (watch == null || getParent() == null) return; double x = N.scopevar(watch); String[] h = pico.help.get(watch); int n = (int) Math.max(0, Math.min(16, Math.abs(x) * 16)); StringBuilder b = new StringBuilder(watch).append(" = ").append(String.format(Locale.ROOT, Math.abs(x) < 100 ? "%.3f  " : "%.0f  ", x)); if (Math.abs(x) <= 1.5) for (int i = 0; i < n; i++) b.append('\u2588'); say(b + "\n" + (h != null ? h[1] : ""), WHITE); postDelayed(this, 80); } };

    /* ---- completion bar ---- */
    private void chip(String s, int c, Runnable r) { TextView t = key(s, x -> r.run()); t.setTextColor(c); t.setTextSize(15); t.setMinWidth((int) (42 * dp)); t.setPadding((int) (12 * dp), 0, (int) (12 * dp), 0); chips.addView(t, new LayoutParams(-2, -1)); }
    private void chips() {
        chips.removeAllViews(); bar.scrollTo(0, 0); String f = fix(); if (f != null) chip("\u2192 " + f, GOLD, () -> { int a = errAt, b = a; Editable s = ed.getText(); while (b < s.length() && (Character.isLetterOrDigit(s.charAt(b)) || s.charAt(b) == '_')) b++; if (a <= s.length()) s.replace(a, b, f); });
        String w = word(); int k = 0; for (String n : pico.complete(w, vars)) { if (k++ > 12) break; boolean fn = pico.fn(n); chip(fn ? pico.help.get(n)[0] : n, fn ? 0xFF7FC8FF : MINT, () -> put(w.length(), n, fn)); }
        for (String o : new String[]{";", "=", "(", ")", "*", "+", "-", "/", ".", ",", "<", ">", "\u21B5"}) chip(o, GREY, () -> { int a = Math.max(0, ed.getSelectionStart()), b = Math.max(a, ed.getSelectionEnd()); ed.getText().replace(a, b, o.equals("\u21B5") ? "\n" : o); });
        if (w.isEmpty()) for (String n : avs ? new String[]{"x", "y", "d", "r", "i", "v", "b", "red", "green", "blue", "sin", "cos", "getosc", "getspec", "if"} : new String[]{"bass", "time", "v", "i", "trig", "vol", "note", "sin", "cos"}) if (pico.help.containsKey(n)) { boolean fn = pico.fn(n); chip(fn ? pico.help.get(n)[0] : n, fn ? 0xFF7FC8FF : MINT, () -> put(0, n, fn)); }
    }
    private void put(int left, String n, boolean fn) { int e = Math.max(0, ed.getSelectionStart()), a = Math.max(0, e - left); Editable s = ed.getText(); boolean open = fn && (e >= s.length() || s.charAt(e) != '('); s.replace(a, e, n + (open ? "()" : "")); if (fn) ed.setSelection(Math.min(s.length(), a + n.length() + 1)); }

    /** Text field where numbers can be dragged sideways. */
    private final class Ed extends EditText {
        private Pico.Tok num; private String from; private float x0, y0; private int last; private boolean drag; private final int slop;
        Ed(Context c) { super(c); slop = ViewConfiguration.get(c).getScaledTouchSlop(); setTypeface(Typeface.MONOSPACE); setTextSize(16); setGravity(Gravity.TOP); setBackground(null); setPadding((int) (10 * dp), (int) (4 * dp), (int) (10 * dp), (int) (8 * dp)); setHorizontallyScrolling(false); setLineSpacing(4 * dp, 1);
            setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_MULTI_LINE | InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS | InputType.TYPE_TEXT_VARIATION_VISIBLE_PASSWORD); setTypeface(Typeface.MONOSPACE); setImeOptions(android.view.inputmethod.EditorInfo.IME_FLAG_NO_EXTRACT_UI);
            addTextChangedListener(new TextWatcher() { @Override public void beforeTextChanged(CharSequence s, int a, int b, int d) { } @Override public void onTextChanged(CharSequence s, int a, int b, int d) { } @Override public void afterTextChanged(Editable s) { if (!mute) edited(s.toString()); } }); }
        @Override protected void onSelectionChanged(int a, int b) { super.onSelectionChanged(a, b); if (Ide.this.ed != null && !mute && !drag) { info(); if (chips != null) chips(); } }
        @Override public boolean onTouchEvent(MotionEvent e) {
            int a = e.getActionMasked();
            if (a == MotionEvent.ACTION_DOWN) { drag = false; x0 = e.getX(); y0 = e.getY(); last = 0; num = null; Layout l = getLayout(); if (l != null) { float ty = y0 - getTotalPaddingTop() + getScrollY(); if (ty >= 0 && ty <= l.getHeight()) { num = Pico.number(getText(), getOffsetForPosition(x0, y0)); from = num == null ? null : num.s; } } }
            else if (a == MotionEvent.ACTION_MOVE && num != null) { float d = e.getX() - x0;
                if (!drag) { if (Math.abs(e.getY() - y0) > slop * 1.5f) num = null; else if (Math.abs(d) > slop) { drag = true; x0 = e.getX(); d = 0; cancelLongPress(); MotionEvent c = MotionEvent.obtain(e); c.setAction(MotionEvent.ACTION_CANCEL); super.onTouchEvent(c); c.recycle(); getParent().requestDisallowInterceptTouchEvent(true); undoAt = 0; performHapticFeedback(HapticFeedbackConstants.CLOCK_TICK); } }
                if (drag) { int k = (int) (d / (7 * dp)); if (k != last) { last = k; String n = Pico.nudge(from, k); int b = Math.min(num.b, getText().length()); mute = true; getText().replace(num.a, b, n); mute = false; num.b = num.a + n.length(); remember(); undoAt = Long.MAX_VALUE; code[sec] = getText().toString(); removeCallbacks(later); run(sec != 0); say(from + "  \u2192  " + n, GOLD); } return true; } }
            else if ((a == MotionEvent.ACTION_UP || a == MotionEvent.ACTION_CANCEL) && drag) { drag = false; undoAt = 0; info(); return true; }
            return super.onTouchEvent(e);
        }
    }

    /* ---- doodling, called by the picture view ---- */
    boolean stroke(MotionEvent e, int w, int h) {
        int a = e.getActionMasked(); float s = Math.min(w, h) / 2f; if (a == MotionEvent.ACTION_DOWN) { pn = 0; path.reset(); path.moveTo(e.getX(), e.getY()); }
        if (a == MotionEvent.ACTION_DOWN || a == MotionEvent.ACTION_MOVE) { for (int i = 0; i <= e.getHistorySize() && pn < px.length; i++) { float x = i < e.getHistorySize() ? e.getHistoricalX(i) : e.getX(), y = i < e.getHistorySize() ? e.getHistoricalY(i) : e.getY(); px[pn] = (x - w / 2f) / s; py[pn++] = (y - h / 2f) / s; path.lineTo(x, y); } }
        else if (a == MotionEvent.ACTION_UP) { String[] c = flow ? Pico.flow(px, py, pn) : Pico.doodle(px, py, pn, avs); path.reset(); if (c != null) { undoAt = 0; remember(); undoAt = 0; code = c; draw = false; show(3); run(false); if (errSec < 0) { watch = null; removeCallbacks(tick); say(flow ? "\u2713 " + getContext().getString(R.string.flowdone) : "\u2713 " + (c[3].split("cos\\(").length - 1) + " " + getContext().getString(R.string.cosines), MINT); } } }
        host.redraw(); return true;
    }
    void trace(Canvas c, Paint p) { if (!draw) return; Paint.Style o = p.getStyle(); p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(5 * dp); p.setStrokeCap(Paint.Cap.ROUND); p.setStrokeJoin(Paint.Join.ROUND); p.setColor(MINT); c.drawPath(path, p); p.setStyle(o); p.setStrokeWidth(0); p.setColor(Color.BLACK); }
}
