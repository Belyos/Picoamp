package io.github.belyos.picoamp;

import java.nio.charset.Charset;
import java.nio.charset.StandardCharsets;
import java.util.*;
import java.util.zip.Inflater;

/** Gets AVS presets out of Windows installers made with NSIS. Reads the archive only, nothing in it is ever run. Written from the file format. */
final class Nsis {
    private static final int MAX = 48 << 20;
    private static int i(byte[] b, int p) { return p < 0 || p > b.length - 4 ? 0 : b[p] & 255 | (b[p + 1] & 255) << 8 | (b[p + 2] & 255) << 16 | b[p + 3] << 24; }
    private static boolean at(byte[] b, int p, String s) { if (p < 0 || p > b.length - s.length()) return false; for (int k = 0; k < s.length(); k++) if ((b[p + k] & 255) != s.charAt(k)) return false; return true; }
    private static final String AVS = "Nullsoft AVS Preset 0.";

    /** Name to preset, in the order of the installer. Empty if there are none or the file is something else. */
    static LinkedHashMap<String, byte[]> presets(byte[] f) {
        LinkedHashMap<String, byte[]> r = new LinkedHashMap<>(); int p = 0; while (p < f.length - 28 && !(at(f, p, "\u00ef\u00be\u00ad\u00de") && (at(f, p + 4, "NullsoftInst") || at(f, p + 4, "nsisinstall")))) p++; if (p >= f.length - 28) return r;
        int hl = i(f, p + 16); p += 24; byte[] h; TreeMap<Integer, byte[]> found = new TreeMap<>(); int l = i(f, p);
        h = l == hl || l < 0 && (l & 0x7fffffff) <= f.length - p - 4 ? part(f, p) : new byte[0]; if (h.length == hl) {      /* every file packed on its own */
            p += 4 + (l & 0x7fffffff); for (int q = p, tot = 0; q <= f.length - 8; ) { int n = i(f, q) & 0x7fffffff; if (n > f.length - q - 4) break; byte[] b = part(f, q); if (at(b, 0, AVS)) { found.put(q - p, b); if ((tot += b.length) > MAX) break; } q += 4 + n; }
        } else {                                                                              /* all in one stream */
            byte[] a = unpack(f, p, f.length, MAX); int n = i(a, 0); if (n < 0 || n > a.length - 4) return r; h = Arrays.copyOfRange(a, 4, 4 + n); int s = 4 + n;
            for (int q = s; q <= a.length - 4; ) { n = i(a, q); if (n < 0 || n > a.length - q - 4) break; if (at(a, q + 4, AVS)) found.put(q - s, Arrays.copyOfRange(a, q + 4, q + 4 + n)); q += 4 + n; }
        }
        /* the script says "write block X to file Y": two numbers next to each other, where they are depends on the version. Usually command 20 stands before them */
        int s = i(h, 28), e = i(h, 36); if (s < 0 || s > h.length) s = 0; if (e <= s || e > h.length) e = h.length; boolean wide = at(h, s, "\0\0"); HashMap<Integer, String> names = new HashMap<>();
        for (int pass = 0; pass < 2; pass++) for (int q = 8; q <= h.length - 8; q += 4) if ((pass == 1 || i(h, q - 8) == 20) && found.containsKey(i(h, q + 4))) { String n = str(h, s, i(h, q), e, wide); if (n != null) names.putIfAbsent(i(h, q + 4), n); }
        int k = 0; for (Map.Entry<Integer, byte[]> x : found.entrySet()) { k++; String n = names.get(x.getKey()); if (n == null) n = "Preset " + k + ".avs"; while (r.containsKey(n)) n = n.replaceAll("(?i)\\.avs$", "") + " " + k + ".avs"; r.put(n, x.getValue()); } return r;
    }
    private static String str(byte[] h, int s, int o, int e, boolean wide) {
        if (o < 0 || o > e - s) return null; int w = wide ? 2 : 1, a = s + o * w, b = a; while (b >= a && b <= e - w && b - a < 600 && (h[b] != 0 || wide && h[b + 1] != 0)) b += w; if (b <= a) return null; Charset c = wide ? StandardCharsets.UTF_16LE : Charset.isSupported("windows-1252") ? Charset.forName("windows-1252") : StandardCharsets.ISO_8859_1;
        String t = new String(h, a, b - a, c); if (!t.toLowerCase(Locale.ROOT).endsWith(".avs")) return null; t = t.substring(Math.max(t.lastIndexOf('\\'), t.lastIndexOf('/')) + 1); return t.length() > 4 ? t : null;
    }
    private static byte[] part(byte[] f, int p) { int l = i(f, p), n = Math.min(l & 0x7fffffff, f.length - p - 4); return l < 0 ? unpack(f, p + 4, p + 4 + n, MAX) : Arrays.copyOfRange(f, p + 4, p + 4 + n); }
    /** Whatever could be unpacked; broken data just ends early. */
    private static byte[] unpack(byte[] f, int p, int e, int max) {
        if (e - p < 6) return new byte[0]; Out o = new Out(max); if ((f[p] == 0 || f[p] == 1) && f[p + 1] == 0x5d) p++;
        try { if (f[p] == 0x5d && f[p + 1] == 0 && f[p + 2] == 0) new Lzma(f, p, e, o); else if (f[p] == 0x31 && (f[p + 1] & 255) < 14) new Bz(f, p, e, o); else { Inflater z = new Inflater(true); try { z.setInput(f, p, e - p); byte[] b = new byte[65536]; int n; while ((n = z.inflate(b)) > 0) for (int k = 0; k < n; k++) o.put(b[k]); } finally { z.end(); } } }
        catch (RuntimeException | java.util.zip.DataFormatException x) { /* keep what is there */ }
        return Arrays.copyOf(o.b, o.n);
    }
    private static final class Out { byte[] b = new byte[1 << 16]; int n; final int max; Out(int m) { max = m; } void put(int v) { if (n == b.length) { if (n >= max) throw new IllegalStateException(); b = Arrays.copyOf(b, Math.min(max, n * 2)); } b[n++] = (byte) v; } }

    /** LZMA. The output is its own dictionary. */
    private static final class Lzma {
        final byte[] f; int p; final int e; int range = -1, code;
        final short[] pr = new short[1846 + (768 << 4)];
        static final int REP = 192, REP0 = 204, REP1 = 216, REP2 = 228, LONG = 240, SLOT = 432, SPEC = 688, ALIGN = 802, LEN = 818, RLEN = 1332, LIT = 1846;
        int bit(int i) { int b = (range >>> 11) * pr[i], r; if (Integer.compareUnsigned(code, b) < 0) { range = b; pr[i] += 2048 - pr[i] >> 5; r = 0; } else { range -= b; code -= b; pr[i] -= pr[i] >> 5; r = 1; } norm(); return r; }
        void norm() { if (range >>> 24 == 0) { if (p >= e + 8) throw new IllegalStateException(); range <<= 8; code = code << 8 | (p < e ? f[p] & 255 : 0); p++; } }
        int tree(int i, int n) { int m = 1; for (int k = 0; k < n; k++) m = m << 1 | bit(i + m); return m - (1 << n); }
        int back(int i, int n) { int m = 1, r = 0; for (int k = 0; k < n; k++) { int b = bit(i + m); m = m << 1 | b; r |= b << k; } return r; }
        int len(int i, int ps) { return bit(i) == 0 ? tree(i + 2 + (ps << 3), 3) : bit(i + 1) == 0 ? 8 + tree(i + 130 + (ps << 3), 3) : 16 + tree(i + 258, 8); }
        Lzma(byte[] f, int a, int e, Out o) {
            this.f = f; this.e = e; p = a + 6; for (int k = 0; k < 4; k++) code = code << 8 | f[p++] & 255; Arrays.fill(pr, (short) 1024); int st = 0, r0 = 0, r1 = 0, r2 = 0, r3 = 0;   /* lc 3, lp 0, pb 2 is all NSIS uses */
            while (true) { int ps = o.n & 3;
                if (bit((st << 4) + ps) == 0) { int l = LIT + 768 * (o.n > 0 ? (o.b[o.n - 1] & 255) >> 5 : 0), m = 1; if (st > 6) { int c = o.b[o.n - r0 - 1] & 255; while (m < 256) { int k = c >> 7 & 1; c <<= 1; int b = bit(l + (1 + k << 8) + m); m = m << 1 | b; if (b != k) break; } } while (m < 256) m = m << 1 | bit(l + m); o.put(m); st = st < 4 ? 0 : st < 10 ? st - 3 : st - 6; continue; }
                int n; if (bit(REP + st) == 0) { r3 = r2; r2 = r1; r1 = r0; n = len(LEN, ps); st = st < 7 ? 7 : 10; int s = tree(SLOT + (Math.min(n, 3) << 6), 6); if (s < 4) r0 = s; else { int d = (s >> 1) - 1; r0 = (2 | s & 1) << d; if (s < 14) r0 += back(SPEC + r0 - s, d); else { int x = 0; for (int k = d - 4; k > 0; k--) { range >>>= 1; int t = code - range >>> 31; code -= range & t - 1; x = x << 1 | 1 - t; norm(); } r0 += (x << 4) + back(ALIGN, 4); } } if (r0 == -1) return; }
                else { if (bit(REP0 + st) == 0) { if (bit(LONG + (st << 4) + ps) == 0) { st = st < 7 ? 9 : 11; o.put(o.b[o.n - r0 - 1]); continue; } } else { int d; if (bit(REP1 + st) == 0) d = r1; else { if (bit(REP2 + st) == 0) d = r2; else { d = r3; r3 = r2; } r2 = r1; } r1 = r0; r0 = d; } n = len(RLEN, ps); st = st < 7 ? 8 : 11; }
                if (r0 < 0 || r0 >= o.n) throw new IllegalStateException(); for (n += 2; n > 0; n--) o.put(o.b[o.n - r0 - 1]); }
        }
    }
    /** bzip2 the way NSIS stores it: no header, no checksums, one byte before each block. */
    private static final class Bz {
        final byte[] f; int p; final int e; int buf, cnt;
        int bits(int n) { int r = 0; while (n-- > 0) { if (cnt == 0) { if (p >= e) throw new IllegalStateException(); buf = f[p++] & 255; cnt = 8; } r = r << 1 | buf >> --cnt & 1; } return r; }
        Bz(byte[] f, int a, int e, Out o) {
            this.f = f; p = a; this.e = e; int[] tt = new int[900000];
            while (bits(8) == 0x31) { int org = bits(24), used = bits(16), ns = 0; byte[] seq = new byte[256]; for (int k = 0; k < 16; k++) if ((used >> 15 - k & 1) != 0) { int m = bits(16); for (int j = 0; j < 16; j++) if ((m >> 15 - j & 1) != 0) seq[ns++] = (byte) (k * 16 + j); }
                int al = ns + 2, ng = bits(3), nsel = bits(15); if (ns == 0 || ng < 2 || ng > 6 || nsel < 1) throw new IllegalStateException(); byte[] sel = new byte[nsel], mtf = {0, 1, 2, 3, 4, 5}; for (int k = 0; k < nsel; k++) { int j = 0; while (bits(1) != 0) if (++j >= ng) throw new IllegalStateException(); byte t = mtf[j]; System.arraycopy(mtf, 0, mtf, 1, j); sel[k] = mtf[0] = t; }
                int[][] lim = new int[ng][22], base = new int[ng][22], perm = new int[ng][258]; for (int t = 0; t < ng; t++) { int[] len = new int[al], c = new int[22]; int cur = bits(5); for (int k = 0; k < al; k++) { while (bits(1) != 0) cur += bits(1) == 0 ? 1 : -1; if (cur < 1 || cur > 20) throw new IllegalStateException(); len[k] = cur; c[cur]++; } int q = 0; for (int l = 1; l <= 20; l++) for (int k = 0; k < al; k++) if (len[k] == l) perm[t][q++] = k; int v = 0, idx = 0; for (int l = 1; l <= 20; l++) { base[t][l] = idx - v; v += c[l]; idx += c[l]; lim[t][l] = v; v <<= 1; } }
                int n = 0, gp = 0, gn = 0, run = 0, w = 1; int[] uc = new int[257]; while (true) { if (gn == 0) { gn = 50; gp++; } gn--; if (gp > nsel) throw new IllegalStateException(); int t = sel[gp - 1], l = 1, v = bits(1); while (v >= lim[t][l]) { if (++l > 20) throw new IllegalStateException(); v = v << 1 | bits(1); } int s = perm[t][v + base[t][l]];
                    if (s < 2) { if (w > 1 << 20) throw new IllegalStateException(); run += w << s; w <<= 1; continue; } if (run > 0) { int c = seq[0] & 255; uc[c] += run; while (run-- > 0) tt[n++] = c; run = 0; w = 1; } if (s == al - 1) break; byte c = seq[s - 1]; System.arraycopy(seq, 0, seq, 1, s - 1); seq[0] = c; tt[n++] = c & 255; uc[c & 255]++; }
                if (org >= n) throw new IllegalStateException(); int sum = 0; for (int k = 0; k < 256; k++) { int x = uc[k]; uc[k] = sum; sum += x; } for (int k = 0; k < n; k++) tt[uc[tt[k] & 255]++] |= k << 8; int q = tt[org] >>> 8, same = 0, last = -1; for (int k = 0; k < n; k++) { q = tt[q]; int c = q & 255; q >>>= 8; if (same == 4) { while (c-- > 0) o.put(last); same = 0; last = -1; continue; } same = c == last ? same + 1 : 1; last = c; o.put(c); } }
        }
    }
}
