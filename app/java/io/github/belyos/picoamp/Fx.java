package io.github.belyos.picoamp;

import android.app.AlertDialog;
import android.content.Context;
import android.graphics.*;
import android.graphics.drawable.GradientDrawable;
import android.os.SystemClock;
import android.text.InputType;
import android.text.TextUtils;
import android.view.*;
import android.widget.*;
import java.util.*;

/** The effects of an AVS preset: a list that can be switched and sorted, and one page of controls per effect. */
final class Fx extends LinearLayout {
    interface Host { AlertDialog.Builder dlg(); void apply(Tree.Node n); void save(); void close(); void code(Tree.Node n, boolean draw); }
    Tree tree; String name; byte[] saved; private final Host host; private final float dp; private Tree.Node sel; private final TextView title, plus; private final ScrollView sv; private final LinearLayout box; private final View mark; private final ArrayDeque<byte[]> undo = new ArrayDeque<>(); private long undoAt; private Object undoKey; private int scroll;
    private static final int MINT = Ide.MINT, GREY = Ide.GREY, WHITE = Ide.WHITE, GOLD = Ide.GOLD, BLUE = 0xFF7FC8FF;

    Fx(Context c, Tree t, String name, byte[] saved, Host h) {
        super(c); host = h; tree = t; this.name = name; this.saved = saved; dp = getResources().getDisplayMetrics().density; setOrientation(VERTICAL); setBackgroundColor(0xFF14121E);
        LinearLayout top = new LinearLayout(c); title = text("", 14, MINT); title.setSingleLine(); title.setEllipsize(TextUtils.TruncateAt.END); title.setPadding(px(12), 0, 0, 0); title.setGravity(Gravity.CENTER_VERTICAL); title.setOnClickListener(x -> back()); top.addView(title, new LayoutParams(0, px(48), 1));
        for (Object[] o : new Object[][]{{"\u21B6", (OnClickListener) x -> undo(), R.string.undo}, {"+", (OnClickListener) x -> add(), R.string.addfx}, {"\u2713", (OnClickListener) x -> host.save(), R.string.save}, {"\u2715", (OnClickListener) x -> host.close(), R.string.close}}) { TextView k = text((String) o[0], 20, WHITE); k.setGravity(Gravity.CENTER); k.setOnClickListener((OnClickListener) o[1]); k.setContentDescription(c.getString((Integer) o[2])); top.addView(k, new LayoutParams(px(48), px(48))); }
        plus = (TextView) top.getChildAt(2); addView(top); FrameLayout f = new FrameLayout(c); sv = new ScrollView(c); box = new LinearLayout(c); box.setOrientation(VERTICAL); box.setPadding(0, 0, 0, px(24)); sv.addView(box); f.addView(sv, new FrameLayout.LayoutParams(-1, -1)); mark = new View(c); mark.setBackgroundColor(MINT); mark.setVisibility(GONE); f.addView(mark, new FrameLayout.LayoutParams(-1, px(3))); addView(f, new LayoutParams(-1, 0, 1)); show();
    }
    private int px(float v) { return (int) (v * dp); }
    private String str(int r) { return getContext().getString(r); }
    private TextView text(String s, int sp, int c) { TextView t = new TextView(getContext()); t.setText(s); t.setTextSize(sp); t.setTextColor(c); return t; }
    private static int color(Tree.Node n) { Tree.Def d = Tree.def(n); char g = !Tree.known(n) ? '-' : d.group; return g == 'L' ? GOLD : g == 'R' ? MINT : g == 'T' ? BLUE : g == 'M' ? 0xFFFF9ACB : GREY; }

    /* ---- changes ---- */
    /** Call before a change. Changes to the same thing in quick succession count as one step. */
    void remember(Object key) { long t = SystemClock.uptimeMillis(); if (key == null || key != undoKey || t - undoAt > 900) { undo.push(tree.bytes()); if (undo.size() > 40) undo.removeLast(); } undoKey = key; undoAt = t; }
    private void undo() { if (undo.isEmpty()) return; tree = Tree.read(undo.pop()); undoKey = null; int at = sel == null ? -1 : sel == tree.root ? 0 : sel.nr; Tree.Node was = sel; sel = null; host.apply(null); if (was != null) { if (was.up == null) sel = tree.root; else for (Tree.Node n : tree.rows()) if (n.nr == at && n.id == was.id) sel = n; } show(); }
    private void changed(Tree.Node n) { host.apply(n); head(); }
    private Tree.Node pend; private final Runnable soon = () -> { Tree.Node n = pend; pend = null; if (n != null) changed(n); };
    private void later(Tree.Node n) { if (pend == null) postOnAnimation(soon); pend = n; }

    boolean back() { if (sel == null) return false; sel = null; show(); sv.post(() -> sv.scrollTo(0, scroll)); return true; }
    private void open(Tree.Node n) { scroll = sv.getScrollY(); sel = n; show(); sv.scrollTo(0, 0); }
    void named(String n, byte[] b) { name = n; saved = b; head(); }
    private void head() { title.setText(sel != null ? "\u2190  " + (sel.up == null ? str(R.string.mainlist) : Tree.name(sel)) : name + (Arrays.equals(tree.bytes(), saved) ? "" : " \u00B7 " + str(R.string.unsaved))); title.setTextColor(sel != null ? color(sel) : MINT); }
    void show() { box.removeAllViews(); head(); if (sel == null) { list(); } else page(sel); }

    /* ---- the list ---- */
    private static final int ROW = 46; private ArrayList<Tree.Node> rows;
    private void list() { rows = tree.rows(); rows.add(0, tree.root); for (Tree.Node n : rows) box.addView(row(n), new LayoutParams(-1, px(ROW))); if (rows.size() == 1) { TextView t = text(str(R.string.nofx), 14, GREY); t.setPadding(px(16), px(12), px(16), 0); box.addView(t); } }
    private View row(Tree.Node n) {
        LinearLayout r = new LinearLayout(getContext()); r.setGravity(Gravity.CENTER_VERTICAL); boolean root = n.up == null, on = Tree.on(n), dim = !on; for (Tree.Node u = n.up; u != null; u = u.up) dim |= !Tree.on(u); r.setPadding(px(root ? 0 : 14 * n.depth()), 0, 0, 0); r.setAlpha(dim ? .45f : 1);
        TextView dot = text(root ? "\u25BE" : on ? "\u25CF" : "\u25CB", 17, color(n)); dot.setGravity(Gravity.CENTER); if (!root) { dot.setContentDescription(str(on ? R.string.off : R.string.on) + " " + Tree.name(n)); dot.setOnClickListener(x -> { remember(null); Tree.on(n, !on); changed(n); int y = sv.getScrollY(); show(); sv.post(() -> sv.scrollTo(0, y)); }); } r.addView(dot, new LayoutParams(px(46), -1));
        LinearLayout t = new LinearLayout(getContext()); t.setOrientation(VERTICAL); t.setGravity(Gravity.CENTER_VERTICAL); String own = Tree.title(n), note = Tree.note(n); TextView a = text(root ? str(R.string.mainlist) : own != null ? own : Tree.name(n), 15, Tree.known(n) || !note.isEmpty() ? WHITE : GREY); a.setEllipsize(TextUtils.TruncateAt.END); a.setSingleLine(); t.addView(a); String s = own != null ? Tree.name(n) : !note.isEmpty() ? note : Tree.known(n) ? peek(n) : str(R.string.kept); if (!s.isEmpty()) { TextView b = text(s, 11, GREY); b.setTypeface(Typeface.MONOSPACE); b.setSingleLine(); b.setEllipsize(TextUtils.TruncateAt.END); t.addView(b); } r.addView(t, new LayoutParams(0, -1, 1)); t.setOnClickListener(x -> open(n));
        if (!root) { TextView g = text("\u2261", 24, GREY); g.setGravity(Gravity.CENTER); g.setContentDescription(str(R.string.move) + " " + Tree.name(n)); g.setOnTouchListener((x, e) -> drag(n, r, e)); r.addView(g, new LayoutParams(px(50), -1)); } return r;
    }
    private static String peek(Tree.Node n) { String[] c = Tree.code(n); if (c == null) return ""; for (int k : new int[]{3, 1, 2, 0}) if (c[k] != null && !c[k].trim().isEmpty()) return c[k].trim().replaceAll("\\s+", " "); return ""; }

    private float dx0; private int dropAt; private Tree.Node to; private boolean inner; private float lastY; private final int[] loc = new int[2];
    /** The handle was grabbed: a line shows where the effect would land, sideways decides whether inside or outside of a list. */
    private boolean drag(Tree.Node n, View r, MotionEvent e) {
        int a = e.getActionMasked(); if (a == MotionEvent.ACTION_DOWN) { sv.requestDisallowInterceptTouchEvent(true); dx0 = e.getRawX(); to = null; r.setBackgroundColor(0x336EFFBE); performHapticFeedback(HapticFeedbackConstants.CLOCK_TICK); }
        if (a == MotionEvent.ACTION_DOWN || a == MotionEvent.ACTION_MOVE) { lastY = e.getRawY(); aim(n, e.getRawX()); int h = sv.getHeight(); sv.getLocationOnScreen(loc); float y = lastY - loc[1]; if (y < px(40)) sv.scrollBy(0, -px(10)); else if (y > h - px(40)) sv.scrollBy(0, px(10)); }
        else if (a == MotionEvent.ACTION_UP || a == MotionEvent.ACTION_CANCEL) { mark.setVisibility(GONE); r.setBackground(null); if (a == MotionEvent.ACTION_UP && to != null && to != n) { byte[] was = tree.bytes(); if (Tree.place(n, to, inner)) { undo.push(was); undoKey = null; changed(n); } int y = sv.getScrollY(); show(); sv.post(() -> sv.scrollTo(0, y)); } }
        return true;
    }
    private void aim(Tree.Node n, float x) {
        sv.getLocationOnScreen(loc); int p = Math.max(1, Math.min(rows.size(), Math.round((lastY - loc[1] + sv.getScrollY()) / px(ROW)))); int k = p - 1; while (Tree.inside(rows.get(k), n)) k--; Tree.Node t = rows.get(k); int want = n.depth() + Math.round((x - dx0) / px(26)); boolean more = false; if (t.list()) for (Tree.Node q : t.kids) more |= q != n;
        inner = t.list() && (t.up == null || more || want > t.depth()); if (!inner) while (want < t.depth() && t.up != tree.root) { ArrayList<Tree.Node> s = t.up.kids; int i = s.size() - 1; if (s.get(i) == n) i--; if (s.get(i) != t) break; t = t.up; }
        if (p != dropAt || t != to) performHapticFeedback(HapticFeedbackConstants.CLOCK_TICK); dropAt = p; to = t; int d = inner ? t.depth() + 1 : t.depth(); FrameLayout.LayoutParams l = (FrameLayout.LayoutParams) mark.getLayoutParams(); l.leftMargin = px(14 + 14 * Math.max(0, d)); l.topMargin = p * px(ROW) - sv.getScrollY() - px(1); mark.setLayoutParams(l); mark.setVisibility(VISIBLE);
    }

    private void add() {
        Tree.Node at = sel; ArrayList<Tree.Def> l = new ArrayList<>(); for (Tree.Def d : Tree.defs()) if (d.group != '-') l.add(d); l.sort((a, b) -> a.group != b.group ? "RTML".indexOf(a.group) - "RTML".indexOf(b.group) : a.name.compareTo(b.name)); String[] s = new String[l.size() + 1]; s[0] = "\u219D  " + str(R.string.flow); for (int i = 0; i < l.size(); i++) { char g = l.get(i).group; s[i + 1] = (g == 'R' ? "\u270E  " : g == 'T' ? "\u223F  " : "\u2699  ") + l.get(i).name; }
        host.dlg().setTitle(R.string.addfx).setItems(s, (d, w) -> { if (w == 0) { current(at); return; } Tree.Node n = Tree.make(l.get(w - 1)); remember(null); boolean ok; if (at == null || at.up == null) { ArrayList<Tree.Node> k = tree.root.kids; ok = k.isEmpty() ? Tree.place(n, tree.root, true) : Tree.place(n, k.get(k.size() - 1), false); } else ok = Tree.place(n, at, at.list()); if (ok) { changed(n); open(n); } }).show();
    }

    /** Draw a current: a Dynamic Movement that comes before everything else, so that it moves what the last frame left behind. */
    private void current(Tree.Node at) {
        boolean first = at == null || at.up == null, fades = false; for (Tree.Node k : tree.rows()) { Tree.Def d = Tree.def(k); fades |= d != null && d.group == 'T'; } remember(null); Tree.Node n = Tree.make(Tree.key("43")); if (!(first ? Tree.place(n, tree.root, true) : Tree.place(n, at, at.list()))) return;
        if (first && !fades) { Tree.Def d = Tree.key("3"); Tree.Node f = Tree.make(d); Object[] v = Tree.get(f, d); Tree.num(v, d.f.get(0), 3); Tree.set(f, d, v); Tree.place(f, tree.root, true); } if (first) { Tree.Def r = Tree.def(tree.root); Object[] v = Tree.get(tree.root, r); Tree.num(v, r.f.get(0), 0); Tree.set(tree.root, r, v); }     /* a picture that is wiped every frame cannot flow */
        Tree.code(n, new String[]{"", "", "", ""}); changed(n); open(n); host.code(n, true);
    }

    /* ---- one effect ---- */
    private void page(Tree.Node n) {
        Tree.Def d = Tree.def(n); if (n.up != null) { LinearLayout r = new LinearLayout(getContext()); r.setPadding(px(6), 0, px(6), 0); boolean on = Tree.on(n);
            chip(r, (on ? "\u25CF " : "\u25CB ") + str(on ? R.string.on : R.string.off), on ? MINT : GREY, () -> { remember(null); Tree.on(n, !on); changed(n); show(); }); chip(r, str(R.string.copy), WHITE, () -> { Tree.Node c = Tree.copy(n); remember(null); if (Tree.place(c, n, false)) { changed(c); open(c); } }); chip(r, str(R.string.remove), 0xFFFF7A9A, () -> { remember(null); Tree.remove(n); sel = null; changed(tree.root); show(); }); box.addView(r); }
        if (d == null || !Tree.known(n)) { TextView t = text(n.id == 21 ? Tree.note(n) : str(R.string.keptlong), 14, GREY); t.setPadding(px(14), px(8), px(14), 0); box.addView(t); return; }
        String[] c = Tree.code(n); if (n.list() && n.up != null) check(str(R.string.usecode), Tree.codeOn(n), b -> { remember(null); Tree.codeOn(n, b); changed(n); show(); }); if (c != null && (!n.list() || Tree.codeOn(n))) codeBox(n, c);
        Object[] v = Tree.get(n, d); for (Tree.Field f : d.f) { if (n.up == null && !f.label.startsWith("Clear")) break; control(n, d, v, f); }
    }
    private void chip(LinearLayout r, String s, int c, Runnable go) { TextView t = text(s, 14, c); t.setGravity(Gravity.CENTER); t.setPadding(px(10), 0, px(10), 0); GradientDrawable g = new GradientDrawable(); g.setColor(0xFF221E33); g.setCornerRadius(px(8)); t.setBackground(g); t.setOnClickListener(x -> go.run()); LayoutParams l = new LayoutParams(0, px(42), 1); l.setMargins(px(6), px(4), px(6), px(6)); r.addView(t, l); }
    private void codeBox(Tree.Node n, String[] c) {
        StringBuilder b = new StringBuilder(); for (int k : new int[]{3, 1, 2, 0}) if (c[k] != null && !c[k].trim().isEmpty()) b.append(b.length() > 0 ? "\n" : "").append(Pico.SEC[k]).append("  ").append(c[k].trim().replaceAll("\\s+", " ")); TextView t = text(b.length() == 0 ? str(R.string.nocode) : b.toString(), 12, BLUE); t.setTypeface(Typeface.MONOSPACE); t.setMaxLines(5); t.setEllipsize(TextUtils.TruncateAt.END); t.setPadding(px(12), px(10), px(12), px(10)); t.setMinHeight(px(46)); t.setContentDescription(str(R.string.editcode)); GradientDrawable g = new GradientDrawable(); g.setColor(0xFF1D1A2C); g.setStroke(px(1), 0xFF3A3456); g.setCornerRadius(px(8)); t.setBackground(g); t.setOnClickListener(x -> host.code(n, false)); LayoutParams l = new LayoutParams(-1, -2); l.setMargins(px(12), px(4), px(12), px(8)); box.addView(t, l);
    }
    private interface To<T> { void set(T t); }
    private void check(String s, boolean on, To<Boolean> to) { CheckBox b = new CheckBox(getContext()); b.setText(s); b.setTextSize(15); b.setTextColor(WHITE); b.setButtonTintList(android.content.res.ColorStateList.valueOf(MINT)); b.setChecked(on); b.setOnCheckedChangeListener((x, k) -> to.set(k)); LayoutParams l = new LayoutParams(-1, px(44)); l.leftMargin = px(8); box.addView(b, l); }
    private LinearLayout line(String label) { LinearLayout r = new LinearLayout(getContext()); r.setGravity(Gravity.CENTER_VERTICAL); r.setPadding(px(14), 0, px(12), 0); TextView t = text(label, 15, WHITE); r.addView(t, new LayoutParams(0, -2, 2)); box.addView(r, new LayoutParams(-1, px(46))); return r; }

    private void control(Tree.Node n, Tree.Def d, Object[] v, Tree.Field f) {
        To<Integer> put = x -> { remember(f); Tree.num(v, f, x); Tree.set(n, d, v); later(n); };
        switch (f.t) {
            case 'b': check(f.label, Tree.num(v, f) != 0, b -> put.set(b ? 1 : 0)); break;
            case 'i': { int x = Tree.num(v, f), lo = (int) Math.min(f.lo, x), hi = (int) Math.max(f.hi, x); slide(line(f.label), hi - lo, x - lo, k -> String.valueOf(k + lo), k -> put.set(k + lo)); break; }
            case 'f': { float x = Float.intBitsToFloat(Tree.num(v, f)); x = x >= f.lo && x <= f.hi ? x : f.fd; slide(line(f.label), 200, Math.round((x - f.lo) / (f.hi - f.lo) * 200), k -> String.format(Locale.ROOT, "%.2f", f.lo + k * (f.hi - f.lo) / 200), k -> put.set(Float.floatToIntBits(f.lo + k * (f.hi - f.lo) / 200))); break; }
            case 'e': case 'u': case 'm': case 'B': { LinearLayout r = line(f.label); TextView t = text("", 15, GOLD); t.setGravity(Gravity.END); r.addView(t, new LayoutParams(0, -2, 3)); Runnable paint = () -> { int x = Tree.num(v, f), i = 0; while (i < f.val.length && f.val[i] != x) i++; t.setText((i < f.opt.length ? f.opt[i] : String.valueOf(x)) + "  \u25BE"); }; paint.run();
                r.setOnClickListener(q -> host.dlg().setTitle(f.label).setItems(f.opt, (z, w) -> { if (f.t == 'm' && f.val[w] == 32767) for (Tree.Field k : d.f) if (k.t == 'M' && ((String[]) v[k.slot])[0].isEmpty()) v[k.slot] = new String[]{k.text}; put.set(f.val[w]); paint.run(); if (f.t == 'm') show(); }).show()); break; }
            case 'c': { LinearLayout r = line(f.label); swatch(r, Tree.num(v, f), f.label, put, null); break; }
            case 'C': { LinearLayout r = line(f.label); int[] a = (int[]) v[f.slot]; HorizontalScrollView hs = new HorizontalScrollView(getContext()); LinearLayout in = new LinearLayout(getContext()); hs.addView(in); r.addView(hs, new LayoutParams(0, -2, 3)); To<int[]> all = x -> { remember(f); v[f.slot] = x; Tree.set(n, d, v); later(n); };
                for (int i = 0; i < a.length; i++) { int k = i; swatch(in, a[i] & 0xffffff, f.label, x -> { int[] q = ((int[]) v[f.slot]).clone(); q[k] = x; all.set(q); }, a.length < 2 ? null : () -> { int[] q = new int[a.length - 1]; for (int j = 0, m = 0; j < a.length; j++) if (j != k) q[m++] = ((int[]) v[f.slot])[j]; all.set(q); show(); }); }
                if (a.length < 16) { TextView t = text("+", 22, GREY); t.setGravity(Gravity.CENTER); t.setOnClickListener(x -> { int[] q = Arrays.copyOf((int[]) v[f.slot], a.length + 1); q[a.length] = 0xFFFFFF; all.set(q); show(); }); in.addView(t, new LayoutParams(px(40), px(40))); } break; }
            case 'K': { LinearLayout r = line(f.label); r.addView(text("7 \u00D7 7  \u25BE", 15, GOLD)); r.setOnClickListener(x -> { int[] a = (int[]) v[f.slot]; StringBuilder b = new StringBuilder(); for (int i = 0; i < 49; i++) b.append(a[i]).append(i % 7 == 6 ? "\n" : "  "); EditText t = new EditText(new ContextThemeWrapper(getContext(), android.R.style.Theme_Material_Dialog_Alert)); t.setTypeface(Typeface.MONOSPACE); t.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_MULTI_LINE | InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS); t.setText(b.toString().trim());
                host.dlg().setTitle(f.label).setView(t).setPositiveButton(android.R.string.ok, (z, w) -> { String[] p = t.getText().toString().trim().split("[^-0-9]+"); int[] q = new int[49]; for (int i = 0; i < 49 && i < p.length; i++) try { q[i] = Integer.parseInt(p[i]); } catch (NumberFormatException e) { } remember(null); v[f.slot] = q; Tree.set(n, d, v); changed(n); }).setNegativeButton(android.R.string.cancel, null).show(); }); break; }
        }
    }
    private interface Say { String of(int k); }
    private void slide(LinearLayout r, int max, int at, Say say, To<Integer> to) { SeekBar b = bar(max, at, MINT); TextView t = text(say.of(at), 13, GOLD); t.setGravity(Gravity.END); b.setOnSeekBarChangeListener(new Bar(k -> { t.setText(say.of(k)); to.set(k); })); r.addView(b, new LayoutParams(0, px(44), 3)); r.addView(t, new LayoutParams(px(46), -2)); }
    private SeekBar bar(int max, int at, int c) { SeekBar b = new SeekBar(getContext()); b.setMax(max); b.setProgress(at); android.content.res.ColorStateList l = android.content.res.ColorStateList.valueOf(c); b.setProgressTintList(l); b.setThumbTintList(l); return b; }
    private static final class Bar implements SeekBar.OnSeekBarChangeListener { final To<Integer> to; Bar(To<Integer> t) { to = t; } @Override public void onProgressChanged(SeekBar s, int k, boolean user) { if (user) to.set(k); } @Override public void onStartTrackingTouch(SeekBar s) { } @Override public void onStopTrackingTouch(SeekBar s) { } }
    private void swatch(LinearLayout r, int c, String label, To<Integer> to, Runnable remove) {
        View s = new View(getContext()); GradientDrawable g = new GradientDrawable(); g.setCornerRadius(px(8)); g.setStroke(px(1), 0xFF5A5478); g.setColor(c | 0xFF000000); s.setBackground(g); s.setContentDescription(label); int[] now = {c}; LayoutParams l = new LayoutParams(px(38), px(32)); l.setMargins(px(3), 0, px(3), 0); r.addView(s, l);
        s.setOnClickListener(x -> { LinearLayout b = new LinearLayout(getContext()); b.setOrientation(VERTICAL); b.setPadding(px(16), px(12), px(16), 0); for (int k = 16; k >= 0; k -= 8) { int sh = k; SeekBar q = bar(255, now[0] >> k & 255, k == 16 ? 0xFFFF6070 : k == 8 ? 0xFF60E080 : 0xFF6FA0FF); q.setOnSeekBarChangeListener(new Bar(z -> { now[0] = now[0] & ~(255 << sh) | z << sh; g.setColor(now[0] | 0xFF000000); to.set(now[0]); })); b.addView(q, new LayoutParams(-1, px(46))); }
            AlertDialog.Builder d = host.dlg().setTitle(label).setView(b).setPositiveButton(android.R.string.ok, null); if (remove != null) d.setNeutralButton(R.string.remove, (z, w) -> remove.run()); AlertDialog a = d.create(); if (a.getWindow() != null) { a.getWindow().clearFlags(WindowManager.LayoutParams.FLAG_DIM_BEHIND); a.getWindow().setGravity(Gravity.BOTTOM); } a.show(); });
    }
}
