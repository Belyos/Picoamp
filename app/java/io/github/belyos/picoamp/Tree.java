package io.github.belyos.picoamp;

import java.io.ByteArrayOutputStream;
import java.nio.charset.StandardCharsets;
import java.util.*;

/** An AVS preset as a tree that can be changed. Everything that is not touched keeps its original bytes, unknown effects included. Plain Java. */
final class Tree {
    /** What an effect stores, one line of assets/avs.txt: key|name|group|variables|fields. */
    static final class Field { char t; String label = ""; int bit = -1, width, slot, def; float fd; String text = ""; String[] opt; int[] val; float lo, hi; }
    static final class Def { String key, name; char group; String[] vars; final ArrayList<Field> f = new ArrayList<>(); String slots = ""; final ArrayList<Field> own = new ArrayList<>(); int id() { return key.matches("-?\\d+") ? Integer.parseInt(key) : 0x4000; } }
    static final class Node {
        Node up; int id; byte[] tag, data = {}, head, cfg, cfgTag; ArrayList<Node> kids; boolean off; int nr, cfgNr, cfgId;
        boolean list() { return kids != null; }
        int depth() { int d = -1; for (Node n = up; n != null; n = n.up) d++; return d; }
    }

    private static final LinkedHashMap<String, Def> DEFS = new LinkedHashMap<>(); private static final LinkedHashMap<String, Integer> OLD = new LinkedHashMap<>();
    private static final String CFG = "AVS 2.8+ Effect List Config"; private static final int MAX = 15;
    static Def key(String k) { return DEFS.get(k); }
    static Collection<Def> defs() { return DEFS.values(); }
    static void learn(String file) {
        DEFS.clear(); OLD.clear(); for (String l : file.split("\n")) { String[] p = l.split("\\|", -1); if (l.startsWith("=")) { OLD.put(p[0].substring(1), Integer.parseInt(p[1])); continue; } if (p.length < 5) continue;
            Def d = new Def(); d.key = p[0]; d.name = p[1]; d.group = p[2].charAt(0); int at = 4; if (p[3].equals("n~")) { d.vars = p[4].split(" "); at = 5; } else d.vars = p[3].isEmpty() ? new String[0] : p[3].split(" ");
            Field last = null; for (int i = at; i < p.length; i++) { if (p[i].isEmpty()) continue; String[] q = p[i].split(":", 3); Field f = new Field(); f.t = q[0].charAt(0); String mod = q[0].substring(1); String rest = q.length > 2 ? q[2] : "";
                if (mod.startsWith("<")) { f.bit = Integer.parseInt(mod.substring(1, mod.indexOf('.'))); f.width = Integer.parseInt(mod.substring(mod.indexOf('.') + 1)); }
                if ("VSZM".indexOf(f.t) >= 0) { f.label = f.t == 'M' ? "3" : mod; f.text = p[i].substring(p[i].indexOf(':') + 1).replace("\\n", "\n"); }
                else if (f.t == 'n') { f.label = "On"; f.def = 1; }
                else { f.label = q[1]; String[] r = rest.split(":"); f.text = r[0];
                    if (f.t == 'x') { f.width = Integer.parseInt(q[1]); f.def = Integer.parseInt(r[0]); } else if (f.t == 'f') { f.fd = Float.parseFloat(r[0]); f.def = Float.floatToIntBits(f.fd); } else if (f.t == 'c') f.def = Integer.parseInt(r[0], 16); else if ("CK".indexOf(f.t) < 0) f.def = Integer.parseInt(r[0]);
                    if (f.t == 'i' || f.t == 'f') { f.lo = Float.parseFloat(r[1]); f.hi = Float.parseFloat(r[2]); }
                    if (f.t == 'B') { f.opt = r.length > 1 ? new String[]{"Replace", "Additive", "50-50", "Render mode"} : new String[]{"Replace", "Additive", "50-50"}; f.val = new int[]{0, 1, 2, 3}; }
                    if ("eum".indexOf(f.t) >= 0) { f.opt = r[1].split("/"); f.val = new int[f.opt.length]; for (int k = 0; k < f.opt.length; k++) { int z = f.opt[k].indexOf('~'); f.val[k] = z < 0 ? k : Integer.parseInt(f.opt[k].substring(z + 1)); if (z >= 0) f.opt[k] = f.opt[k].substring(0, z); } } }
                if (f.bit > 0 && last != null && last.bit >= 0 && f.bit > last.bit) f.slot = last.slot; else { f.slot = d.slots.length(); d.slots += f.t == 'B' ? "ii" : "VSZMCKx".indexOf(f.t) >= 0 ? f.t : 'i'; while (d.own.size() < d.slots.length()) d.own.add(f); }
                d.f.add(f); last = f; }
            DEFS.put(d.key, d); }
    }
    private static boolean has(String s, String t) { return s.toLowerCase(Locale.ROOT).contains(t.toLowerCase(Locale.ROOT)); }
    static Def def(Node n) {
        int id = n.id; if (id >= 0x4000) { String t = tag(n.tag); for (Map.Entry<String, Integer> e : OLD.entrySet()) if (has(t, e.getKey())) id = e.getValue(); if (id >= 0x4000) { for (Def d : DEFS.values()) if (d.id() == 0x4000 && has(t, d.name)) return d; return null; } }
        return DEFS.get(String.valueOf(id));
    }
    static String tag(byte[] t) { int n = 0; while (n < t.length && t[n] != 0) n++; return new String(t, 0, n, StandardCharsets.ISO_8859_1); }
    static String name(Node n) { Def d = def(n); return d != null ? d.name : n.tag != null ? tag(n.tag) : "Effect " + n.id; }
    /** What the author calls it: the comment his code starts with. */
    static String title(Node n) { String[] c = code(n); if (c != null) for (int k : new int[]{3, 1, 0, 2}) if (c[k] != null) { java.util.regex.Matcher m = java.util.regex.Pattern.compile("^\\s*(?:/\\*+\\s*(.{2,60}?)\\s*\\*+/|//+\\s*(.{2,60}?)\\s*(?:\n|$))").matcher(c[k]); if (m.find()) return m.group(1) != null ? m.group(1) : m.group(2); } return null; }
    /** Text of a comment effect. */
    static String note(Node n) { return n.id == 21 && n.data.length > 4 ? tag(Arrays.copyOfRange(n.data, 4, n.data.length)).replaceAll("\\s+", " ").trim() : ""; }
    /** False: Picoamp keeps the effect in the file but cannot draw it. */
    static boolean known(Node n) { Def d = def(n); return d != null && (d.group != '-' || !d.f.isEmpty()); }

    /* ---- file ---- */
    private static final class Rd { final byte[] b; int p; final int e; Rd(byte[] b, int p, int e) { this.b = b; this.p = p; this.e = e; } int left() { return e - p; }
        int i() { if (e - p < 4) { p = e; return 0; } int v = b[p] & 255 | (b[p + 1] & 255) << 8 | (b[p + 2] & 255) << 16 | (b[p + 3] & 255) << 24; p += 4; return v; }
        byte[] take(int n) { n = Math.max(0, Math.min(n, e - p)); byte[] r = Arrays.copyOfRange(b, p, p + n); p += n; return r; } }
    private static void i(ByteArrayOutputStream o, int v) { o.write(v); o.write(v >> 8); o.write(v >> 16); o.write(v >> 24); }
    private static void raw(ByteArrayOutputStream o, byte[] b) { o.write(b, 0, b.length); }

    Node root = new Node(); byte[] sig = "Nullsoft AVS Preset 0.2\u001a".getBytes(StandardCharsets.ISO_8859_1); private byte[] end = {};
    Tree() { root.kids = new ArrayList<>(); root.head = new byte[]{1}; root.id = -2; }
    static Tree read(byte[] b) {
        if (b.length < 25 || !new String(b, 0, 22, StandardCharsets.ISO_8859_1).equals("Nullsoft AVS Preset 0.")) return null; Tree t = new Tree(); t.sig = Arrays.copyOf(b, 24); Rd r = new Rd(b, 24, b.length); t.list(t.root, r, 0); t.end = r.take(r.left()); return t;
    }
    private static boolean chain(byte[] b, int p, int e) { while (p < e) { if (e - p < 8) return false; Rd r = new Rd(b, p, e); int id = r.i(); if (id >= 0x4000) { if (r.left() < 36) return false; r.p += 32; } else if (id < -2 || id > 60) return false; int n = r.i(); if (n < 0 || n > r.left()) return false; p = r.p + n; } return true; }
    private void list(Node n, Rd r, int depth) {
        n.kids = new ArrayList<>(); int a = r.p; if (r.left() > 0 && r.b[r.p++] < 0) { int b = r.p, x = r.i() >>> 24; for (int k = 1; k < 9 && k * 4 < x; k++) r.i(); /* the length may or may not count its own four bytes, so take what parses */
            for (int o : new int[]{b + x, b + x + 4, b + 36}) if (x > 0 && o <= r.e && chain(r.b, o, r.e)) { r.p = o; break; } }
        n.head = Arrays.copyOfRange(r.b, a, r.p);
        while (r.left() >= 8) { int at = r.p; Node k = new Node(); k.up = n; k.id = r.i(); if (k.id >= 0x4000) { if (r.left() < 36) { r.p = at; break; } k.tag = r.take(32); } int l = r.i(); int e = l < 0 || l > r.left() ? r.e : r.p + l; Rd q = new Rd(r.b, r.p, e); r.p = e;
            if (k.tag != null && has(tag(k.tag), "Effect List Config") && n.cfg == null && n.kids.isEmpty()) { n.cfg = q.take(q.left()); n.cfgTag = k.tag; n.cfgId = k.id; continue; }
            if (k.id == -2 && depth < MAX) { list(k, q, depth + 1); k.data = q.take(q.left()); if (Arrays.equals(k.head, OFF) && k.kids.size() == 1 && k.cfg == null && k.data.length == 0 && !k.kids.get(0).list() && !k.kids.get(0).off) { k = k.kids.get(0); k.up = n; k.off = true; } } else k.data = q.take(q.left()); n.kids.add(k); }
    }
    /** An effect without a switch of its own is turned off by putting it into a disabled effect list, which every AVS understands. */
    private static final byte[] OFF = head(new int[]{2 | 1 << 8, 128, 128, 0, 0, 0, 0, 0, 0});
    private static byte[] head(int[] p) { ByteArrayOutputStream o = new ByteArrayOutputStream(); o.write(p[0] & 255 | 128); i(o, p[0] & 0xffffff | 36 << 24); for (int k = 1; k < 9; k++) i(o, p[k]); return o.toByteArray(); }
    private int count;
    byte[] bytes() { ByteArrayOutputStream o = new ByteArrayOutputStream(); raw(o, sig); count = 0; body(o, root); raw(o, end); return o.toByteArray(); }
    private void body(ByteArrayOutputStream o, Node n) { raw(o, n.head); if (n.cfg != null) { n.cfgNr = ++count; i(o, n.cfgId); raw(o, n.cfgTag); i(o, n.cfg.length); raw(o, n.cfg); } for (Node k : n.kids) { if (k.off) { count++; ByteArrayOutputStream q = new ByteArrayOutputStream(); raw(q, OFF); one(q, k); i(o, -2); i(o, q.size()); raw(o, q.toByteArray()); } else one(o, k); } }
    private void one(ByteArrayOutputStream o, Node k) { k.nr = ++count; i(o, k.id); if (k.tag != null) raw(o, k.tag); byte[] d = k.data; if (k.list()) { ByteArrayOutputStream q = new ByteArrayOutputStream(); body(q, k); raw(q, k.data); d = q.toByteArray(); } i(o, d.length); raw(o, d); }

    /* ---- values ---- */
    /** One object per slot: Integer, int[] (colours, matrix), String[] (code), byte[] (skipped); the last one is whatever follows. */
    static Object[] get(Node n, Def d) {
        byte[] b = n.list() ? flat(n.head) : n.data; Rd r = new Rd(b, 0, b.length); Object[] v = new Object[d.slots.length() + 1];
        for (int s = 0; s < d.slots.length(); s++) { Field f = d.own.get(s); switch (d.slots.charAt(s)) {
            case 'C': { int c = r.i(); if (c < 0 || c > 16) c = 0; int[] a = new int[c]; for (int k = 0; k < c; k++) a[k] = r.i(); v[s] = a; break; }
            case 'K': { int[] a = new int[49]; for (int k = 0; k < 49; k++) a[k] = r.i(); v[s] = a; break; }
            case 'x': v[s] = r.take(f.width); break;
            case 'S': { String[] a = new String[f.label.length()]; for (int k = 0; k < a.length; k++) a[k] = str(r.take(len(r))); v[s] = a; break; }
            case 'Z': { String[] a = new String[f.label.length()]; for (int k = 0; k < a.length; k++) { int e = r.p; while (e < r.e && r.b[e] != 0) e++; a[k] = str(r.take(e - r.p)); if (r.left() > 0) r.p++; } v[s] = a; break; }
            case 'V': { String[] a = new String[f.label.length()]; boolean nw = r.left() > 0 && r.b[r.p] == 1; if (nw) r.p++; for (int k = 0; k < a.length; k++) a[k] = str(nw ? r.take(len(r)) : r.take(256)); v[s] = a; break; }
            case 'M': { String c = ""; if ((Integer) v[0] == 32767) { if (r.left() > 0 && r.b[r.p] == 1) { r.p++; c = str(r.take(len(r))); } else c = str(r.take(256)); } v[s] = new String[]{c}; break; }
            default: v[s] = r.i(); } }
        if (!d.f.isEmpty() && d.f.get(0).t == 'm' && (Integer) v[0] == 0 && r.left() >= 4) v[0] = r.i(); v[v.length - 1] = r.take(r.left()); return v;
    }
    private static int len(Rd r) { int n = r.i(); return n < 0 ? r.left() : n; }
    private static String str(byte[] b) { return tag(b).replace("\r\n", "\n"); }
    private static void put(ByteArrayOutputStream o, String s) { byte[] b = s.replace("\n", "\r\n").getBytes(StandardCharsets.ISO_8859_1); if (b.length == 0) { i(o, 0); return; } i(o, b.length + 1); raw(o, b); o.write(0); }
    static void set(Node n, Def d, Object[] v) {
        ByteArrayOutputStream o = new ByteArrayOutputStream(); boolean move = !d.f.isEmpty() && d.f.get(0).t == 'm'; int late = 0; if (move) { int e = (Integer) v[0]; if (e > 15 && e != 32767) late = e; }
        for (int s = 0; s < d.slots.length(); s++) switch (d.slots.charAt(s)) {
            case 'C': i(o, ((int[]) v[s]).length); case 'K': for (int x : (int[]) v[s]) i(o, x); break;
            case 'x': raw(o, (byte[]) v[s]); break;
            case 'V': o.write(1); case 'S': for (String x : (String[]) v[s]) put(o, x); break;
            case 'Z': for (String x : (String[]) v[s]) { raw(o, x.replace("\n", "\r\n").getBytes(StandardCharsets.ISO_8859_1)); o.write(0); } break;
            case 'M': if ((Integer) v[0] == 32767) { o.write(1); put(o, ((String[]) v[s])[0]); } break;
            default: i(o, s == 0 && late > 0 ? 0 : (Integer) v[s]); }
        if (late > 0) i(o, late); else raw(o, (byte[]) v[v.length - 1]);          /* the numbers above 15 came later and sit at the end */
        byte[] b = o.toByteArray(); if (!n.list()) n.data = b; else if (n.up == null) n.head = new byte[]{(byte) (b[0] & 1)}; else { Rd r = new Rd(b, 0, b.length); int[] p = new int[9]; for (int k = 0; k < 9; k++) p[k] = r.i(); n.head = head(p); }
    }
    private static byte[] flat(byte[] h) { ByteArrayOutputStream o = new ByteArrayOutputStream(); if (h.length == 0) return new byte[36]; if (h[0] >= 0) i(o, h[0]); else { Rd r = new Rd(h, 1, h.length); i(o, r.i() & 0xffffff); raw(o, r.take(r.left())); } return Arrays.copyOf(o.toByteArray(), 36); }
    static int num(Object[] v, Field f) { int x = (Integer) v[f.slot]; if (f.t == 'B') return x == 1 ? 1 : x == 2 ? f.opt.length > 3 ? 3 : 1 : x != 0 ? 1 : (Integer) v[f.slot + 1] != 0 ? 2 : 0; if (f.bit >= 0) x = x >>> f.bit & (1 << f.width) - 1; if ("bn".indexOf(f.t) >= 0) return x != 0 ? 1 : 0; return f.t == 'c' ? x & 0xffffff : x; }
    static void num(Object[] v, Field f, int x) { if (f.t == 'B') { v[f.slot] = x == 1 ? 1 : x == 3 ? 2 : 0; v[f.slot + 1] = x == 2 ? 1 : 0; } else if (f.bit >= 0) { int m = (1 << f.width) - 1; v[f.slot] = (Integer) v[f.slot] & ~(m << f.bit) | (x & m) << f.bit; } else v[f.slot] = x; }

    /** Code as init, frame, beat, point; null where the effect has no such part. Null if it has no code at all. */
    static String[] code(Node n) {
        if (n.list()) { if (n.up == null) return null; if (n.cfg == null) return new String[]{"", "", null, null}; Rd r = new Rd(n.cfg, 0, n.cfg.length); r.i(); String a = str(r.take(len(r))); return new String[]{a, str(r.take(len(r))), null, null}; }
        Def d = def(n); if (d == null) return null; Object[] v = get(n, d); for (Field f : d.f) if ("VSZM".indexOf(f.t) >= 0) { if (f.t == 'M' && (Integer) v[0] != 32767) return null; String[] c = new String[4], x = (String[]) v[f.slot]; for (int k = 0; k < x.length; k++) c[f.label.charAt(k) - '0'] = x[k]; return c; } return null;
    }
    static void code(Node n, String[] c) {
        if (n.list()) { boolean on = n.cfg != null && new Rd(n.cfg, 0, n.cfg.length).i() != 0; if (n.cfg == null) { on = true; if (c[0].isEmpty() && c[1].isEmpty()) return; n.cfgId = 0x4000; n.cfgTag = Arrays.copyOf(CFG.getBytes(StandardCharsets.ISO_8859_1), 32); } ByteArrayOutputStream o = new ByteArrayOutputStream(); i(o, on ? 1 : 0); put(o, c[0]); put(o, c[1]); n.cfg = o.toByteArray(); return; }
        Def d = def(n); Object[] v = get(n, d); for (Field f : d.f) if ("VSZM".indexOf(f.t) >= 0) { String[] x = (String[]) v[f.slot]; for (int k = 0; k < x.length; k++) { String s = c[f.label.charAt(k) - '0']; if (s != null) x[k] = s; } set(n, d, v); return; }
    }
    static boolean codeOn(Node n) { return n.cfg != null && new Rd(n.cfg, 0, n.cfg.length).i() != 0; }
    static void codeOn(Node n, boolean on) { if (n.cfg == null) code(n, new String[]{"", "enabled=1;", null, null}); n.cfg = n.cfg.clone(); for (int k = 0; k < Math.min(4, n.cfg.length); k++) n.cfg[k] = (byte) (k == 0 && on ? 1 : 0); }

    /* ---- on and off ---- */
    private static Field sw(Node n) { Def d = def(n); if (d != null) for (Field f : d.f) if (f.t == 'n') return f; return null; }
    static boolean on(Node n) { if (n.off) return false; if (n.list()) return n.up == null || (flat(n.head)[0] & 2) == 0; Field f = sw(n); return f == null || num(get(n, def(n)), f) != 0; }
    static void on(Node n, boolean on) {
        if (n.list()) { Def d = def(n); Object[] v = get(n, d); v[0] = (Integer) v[0] & ~2 | (on ? 0 : 2); set(n, d, v); return; }
        if (n.off) { n.off = false; if (on(n) == on) return; } Field f = sw(n); if (f == null) { n.off = !on; return; } Def d = def(n); Object[] v = get(n, d); num(v, f, on ? 1 : 0); set(n, d, v);
    }

    /* ---- structure ---- */
    static Node make(Def d) {
        Node n = new Node(); n.id = d.id(); if (n.id == 0x4000) n.tag = Arrays.copyOf(d.key.getBytes(StandardCharsets.ISO_8859_1), 32); if (n.id == -2) { n.kids = new ArrayList<>(); n.head = head(new int[]{1 << 8, 128, 128, 0, 0, 0, 0, 0, 1}); return n; }
        Object[] v = new Object[d.slots.length() + 1]; v[v.length - 1] = new byte[0]; for (int s = 0; s < d.slots.length(); s++) { Field f = d.own.get(s); switch (d.slots.charAt(s)) {
            case 'C': case 'K': { String[] p = f.text.split(","); int[] a = new int[p.length]; for (int k = 0; k < a.length; k++) a[k] = Integer.parseInt(p[k], f.t == 'C' ? 16 : 10); v[s] = a; break; }
            case 'x': { byte[] b = new byte[f.width]; b[0] = (byte) f.def; v[s] = b; break; }
            case 'V': case 'S': case 'Z': case 'M': { String[] a = new String[f.label.length()], p = f.text.split("~", -1); for (int k = 0; k < a.length; k++) a[k] = k < p.length ? p[k] : ""; v[s] = a; break; }
            default: v[s] = 0; } }
        for (Field f : d.f) if ("VSZMCKx".indexOf(f.t) < 0) num(v, f, f.def); set(n, d, v); return n;
    }
    ArrayList<Node> rows() { ArrayList<Node> l = new ArrayList<>(); walk(root, l); return l; }
    private static void walk(Node n, ArrayList<Node> l) { for (Node k : n.kids) { l.add(k); if (k.list()) walk(k, l); } }
    static boolean inside(Node n, Node box) { for (; n != null; n = n.up) if (n == box) return true; return false; }
    static int height(Node n) { int h = 0; if (n.list()) { for (Node k : n.kids) h = Math.max(h, height(k)); h++; } return h; }
    /** Puts n after a, or at the start of a if a is a list and inner is set. False if that is impossible. */
    static boolean place(Node n, Node a, boolean inner) {
        if (inside(a, n)) return false; Node box = inner ? a : a.up; if (box == null || !box.list() || box.depth() + 1 + height(n) > MAX - 1) return false; if (n.up != null) n.up.kids.remove(n); box.kids.add(inner ? 0 : box.kids.indexOf(a) + 1, n); n.up = box; return true;
    }
    static void remove(Node n) { n.up.kids.remove(n); n.up = null; }
    static Node copy(Node n) { Node c = new Node(); c.id = n.id; c.tag = n.tag; c.data = n.data; c.head = n.head; c.cfg = n.cfg; c.cfgTag = n.cfgTag; c.cfgId = n.cfgId; c.off = n.off; if (n.list()) { c.kids = new ArrayList<>(); for (Node k : n.kids) { Node q = copy(k); q.up = c; c.kids.add(q); } } return c; }
}
