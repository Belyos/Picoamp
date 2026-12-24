package io.github.belyos.picoamp;

import java.util.*;

/** The thinking part of the scope editor. Plain Java, no Android, so it can be tested anywhere. */
final class Pico {
    static final int NUM = 1, ID = 2, FN = 3, OP = 4, REM = 5; static final String[] SEC = {"init", "frame", "beat", "point"};
    static final class Tok { int a, b, k; String s; }
    /** name -> {signature, description}, in the order of the help file */
    final LinkedHashMap<String, String[]> help = new LinkedHashMap<>();
    Pico(String file) { this(file, null); }
    /** With a list of names: only those and the functions AVS has as well. Lines with a plus are about AVS only. */
    Pico(String file, String[] only) { List<String> o = only == null ? null : Arrays.asList(only); HashMap<String, String> d = new HashMap<>(); if (o != null) for (String l : file.split("\n")) { String[] f = l.split("\\|", 2); if (f.length == 2) d.put(f[0], f[1]); } if (o != null) for (String n : o) help.put(n, new String[]{n, d.getOrDefault("+" + n, d.getOrDefault(n, ""))});
        for (String l : file.split("\n")) { String[] f = l.split("\\|", 2); if (f.length == 2 && f[0].charAt(0) != '+' && (o == null || f[0].indexOf('(') > 0 && !f[0].matches("(note|vol|trig|pan|fx|ins|frac|mix)\\(.*"))) help.put(f[0].replaceAll("\\(.*", ""), new String[]{f[0], f[1]}); } }
    boolean fn(String n) { String[] h = help.get(n); return h != null && h[0].indexOf('(') > 0; }

    static ArrayList<Tok> scan(CharSequence s) {
        ArrayList<Tok> l = new ArrayList<>(); int n = s.length();
        for (int i = 0; i < n; ) { char c = s.charAt(i), d = i + 1 < n ? s.charAt(i + 1) : 0; int a = i, k;
            if (c <= ' ') { i++; continue; }
            if (c == '/' && d == '/') { while (i < n && s.charAt(i) != '\n') i++; k = REM; }
            else if (c == '/' && d == '*') { i += 2; while (i < n && !(s.charAt(i) == '/' && s.charAt(i - 1) == '*' && i > a + 2)) i++; i = Math.min(n, i + 1); k = REM; }
            else if (dig(c) || c == '.' && dig(d)) { while (i < n && (dig(s.charAt(i)) || s.charAt(i) == '.')) i++; k = NUM; }
            else if (Character.isLetter(c) || c == '_' || c == '$') { i++; while (i < n && (Character.isLetterOrDigit(s.charAt(i)) || s.charAt(i) == '_')) i++; k = c == '$' ? NUM : ID; if (k == ID) { int j = i; while (j < n && s.charAt(j) <= ' ') j++; if (j < n && s.charAt(j) == '(') k = FN; } }
            else { i++; k = OP; }
            Tok t = new Tok(); t.a = a; t.b = i; t.k = k; t.s = s.subSequence(a, i).toString(); if (k == ID || k == FN) t.s = t.s.toLowerCase(Locale.ROOT); l.add(t); }
        return l;
    }
    private static boolean dig(char c) { return c >= '0' && c <= '9'; }

    /** Variables that get a value anywhere. */
    static TreeSet<String> vars(String[] code) {
        TreeSet<String> r = new TreeSet<>(); for (String c : code) { ArrayList<Tok> t = scan(c); for (int i = 0; i + 1 < t.size(); i++) { if (t.get(i).k != ID) continue; String o = t.get(i + 1).s, p = i + 2 < t.size() ? t.get(i + 2).s : ""; if (o.equals("=") && !p.equals("=") || p.equals("=") && "+-*/%|&^".contains(o) || i > 1 && t.get(i - 1).s.equals("(") && t.get(i - 2).s.equals("assign")) r.add(t.get(i).s); } } return r;
    }
    /** First variable that is read but never set: nearly always a typo. */
    Tok orphan(String src, Set<String> vars) { for (Tok t : scan(src)) if (t.k == ID && !vars.contains(t.s) && !help.containsKey(t.s) && !t.s.matches("reg\\d\\d")) return t; return null; }

    static int dist(String a, String b) { /* edits, a swap of neighbours counts as one */
        int[][] d = new int[a.length() + 1][b.length() + 1];
        for (int i = 0; i <= a.length(); i++) for (int j = 0; j <= b.length(); j++) { if (i == 0 || j == 0) { d[i][j] = i + j; continue; } int e = a.charAt(i - 1) == b.charAt(j - 1) ? 0 : 1; d[i][j] = Math.min(Math.min(d[i - 1][j], d[i][j - 1]) + 1, d[i - 1][j - 1] + e); if (i > 1 && j > 1 && a.charAt(i - 1) == b.charAt(j - 2) && a.charAt(i - 2) == b.charAt(j - 1)) d[i][j] = Math.min(d[i][j], d[i - 2][j - 2] + 1); }
        return d[a.length()][b.length()];
    }
    String nearest(String w, boolean call, Set<String> vars) { String r = null; int m = w.length() < 4 ? 2 : 3; ArrayList<String> l = new ArrayList<>(help.keySet()); if (!call) l.addAll(0, vars); for (String h : l) { if (fn(h) != call || h.equals(w)) continue; int d = dist(w, h) + (w.charAt(0) == h.charAt(0) ? 0 : 1); if (d < m) { m = d; r = h; } } return r == null && !call ? nearest(w, true, vars) : r; }

    /** Completions for the word left of the cursor. */
    List<String> complete(String w, Set<String> vars) { ArrayList<String> r = new ArrayList<>(); if (w.isEmpty()) return r; for (String v : vars) if (v.startsWith(w) && !v.equals(w) && !help.containsKey(v)) r.add(v); for (String h : help.keySet()) if (h.startsWith(w) && (!h.equals(w) || fn(h))) r.add(h); if (r.isEmpty() && w.length() > 2) for (String h : help.keySet()) if (h.contains(w) && !h.equals(w)) r.add(h); return r; }

    /** The number under or right next to a text position, with its minus sign when that belongs to it. */
    static Tok number(CharSequence s, int at) {
        ArrayList<Tok> l = scan(s); for (int i = 0; i < l.size(); i++) { Tok t = l.get(i); if (t.k != NUM || t.s.charAt(0) == '$' || at < t.a - 1 || at > t.b + 1) continue; if (t.s.indexOf('.') != t.s.lastIndexOf('.')) return null; if (i > 0 && l.get(i - 1).s.equals("-") && l.get(i - 1).b == t.a && (i == 1 || l.get(i - 2).k == OP && !l.get(i - 2).s.equals(")"))) { t.a--; t.s = "-" + t.s; } return t; } return null;
    }
    static String nudge(String v, int steps) { int p = v.indexOf('.'), d = p < 0 ? 0 : Math.min(5, v.length() - p - 1); double x = Double.parseDouble(v) + steps * Math.pow(10, -d); String r = String.format(Locale.ROOT, "%." + d + "f", x); return r.matches("-0\\.?0*") ? r.substring(1) : r; }

    /* ---- doodles ---- */
    /** Turns a finger line into a sum of cosines per axis. Points are in units of half the shorter side. Null if it is only a dot. */
    static String[] doodle(float[] x, float[] y, int n, boolean avs) {
        final int N = 512; double[] s = new double[n]; for (int i = 1; i < n; i++) s[i] = s[i - 1] + Math.hypot(x[i] - x[i - 1], y[i] - y[i - 1]); if (n < 3 || s[n - 1] < .15) return null;
        double[] u = new double[N], v = new double[N]; for (int i = 0, j = 0; i < N; i++) { double t = s[n - 1] * (i + .5) / N; while (j < n - 2 && s[j + 1] < t) j++; double f = s[j + 1] > s[j] ? Math.min(1, Math.max(0, (t - s[j]) / (s[j + 1] - s[j]))) : 0; u[i] = x[j] + f * (x[j + 1] - x[j]); v[i] = y[j] + f * (y[j + 1] - y[j]); }
        String X = sum(u), Y = sum(v);
        if (avs) return new String[]{"n=400;", "ax=if(above(w,h),h/w,1); ay=if(above(w,h),1,w/h);\nt=t+0.03;\nk=1+getspec(0.05,0.1,0)*0.3;", "", "p=i*$PI;\nx=" + X + ";\ny=" + Y + ";\nx=(x*k+v*0.05)*ax; y=(y*k+v*0.05)*ay;\nred=0.6+0.4*sin(i*6+t);\ngreen=0.6+0.4*sin(i*6+t+2);\nblue=0.6+0.4*sin(i*6+t+4);"};
        return new String[]{"n=400; g=0;", "ax=if(w>h,h/w,1); ay=if(w>h,1,w/h);\ng=g*0.9; fade=0.8; zoom=1.01;\nk=1+bass*0.2+g*0.1;", "g=1;",
            "p=i*$PI;\nx=" + X + ";\ny=" + Y + ";\nx=(x*k+v*0.05)*ax; y=(y*k+getosc(1-i,0,0)*0.05)*ay;\nred=0.6+0.4*sin(i*6+time); green=0.6+0.4*sin(i*6+time+2);\nblue=0.6+0.4*sin(i*6+time+4); linesize=1.5+g*2;"};
    }
    /** A line drawn over the picture becomes a current along it, as code for Dynamic Movement. Null if the line is too short. */
    static String[] flow(float[] x, float[] y, int n) {
        double len = 0; for (int i = 1; i < n; i++) len += Math.hypot(x[i] - x[i - 1], y[i] - y[i - 1]); if (len < 0.15) return null; int k = (int) Math.max(3, Math.min(14, Math.round(len / 0.3))); double[] a = new double[k + 1], b = new double[k + 1]; int j = 1; double at = 0;
        for (int i = 0; i <= k; i++) { double want = len * i / k; while (j < n - 1) { double d = Math.hypot(x[j] - x[j - 1], y[j] - y[j - 1]); if (at + d >= want) break; at += d; j++; } double d = Math.hypot(x[j] - x[j - 1], y[j] - y[j - 1]), t = d > 0 ? Math.max(0, Math.min(1, (want - at) / d)) : 0; a[i] = x[j - 1] + (x[j] - x[j - 1]) * t; b[i] = y[j - 1] + (y[j] - y[j - 1]) * t; }
        StringBuilder s = new StringBuilder("a=x*ax; c=y*ay;\np=0; q=0; s=0.15;\n"); for (int i = 0; i < k; i++) { double u = a[i + 1] - a[i], v = b[i + 1] - b[i], l = Math.max(1e-6, Math.hypot(u, v)); s.append("g=sqr(a").append(num(-(a[i] + a[i + 1]) / 2)).append(")+sqr(c").append(num(-(b[i] + b[i + 1]) / 2)).append(");\ng=exp(-g*size); p=p").append(num(u / l)).append("*g;\nq=q").append(num(v / l)).append("*g; s=s+g;\n"); }
        return new String[]{"", "size=6;\nspeed=0.02+0.06*getspec(0.05,0.1,0);\nax=if(above(w,h),w/h,1);\nay=if(above(w,h),1,h/w);", "", s + "x=x-p/s*speed/ax;\ny=y-q/s*speed/ay;\nd=sqrt((sqr(x*w)+sqr(y*h))/(w*w+h*h));\nr=atan2(y*h,x*w)+$PI/2;"};
    }
    private static String num(double v) { return String.format(Locale.ROOT, "%+.2f", v); }
    private static String sum(double[] v) {
        int N = v.length, K = 48; double[] c = new double[K]; for (int k = 0; k < K; k++) { for (int i = 0; i < N; i++) c[k] += v[i] * Math.cos(Math.PI * k * (i + .5) / N); c[k] *= (k == 0 ? 1. : 2.) / N; }
        /* biggest first until the line is close enough, then write them in order */
        Integer[] o = new Integer[K - 1]; for (int k = 1; k < K; k++) o[k - 1] = k; Arrays.sort(o, (a, b) -> Double.compare(Math.abs(c[b]), Math.abs(c[a]))); double e = 0; for (int k = 1; k < K; k++) e += c[k] * c[k] / 2; TreeSet<Integer> use = new TreeSet<>(); for (int k : o) { if (Math.sqrt(Math.max(0, e)) < .006 || Math.abs(c[k]) < .002) break; use.add(k); e -= c[k] * c[k] / 2; }
        StringBuilder b = new StringBuilder(String.format(Locale.ROOT, "%.3f", c[0])); int w = b.length() + 2; for (int k : use) { String t = (c[k] < 0 ? "-" : "+") + String.format(Locale.ROOT, "%.3f", Math.abs(c[k])) + (k == 1 ? "*cos(p)" : "*cos(p*" + k + ")"); if (w + t.length() > 34) { b.append('\n'); w = 0; } b.append(t); w += t.length(); } return b.toString();
    }
}
