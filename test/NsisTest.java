/* javac -d /tmp/nt app/java/io/github/belyos/picoamp/Nsis.java test/NsisTest.java && java -cp /tmp/nt io.github.belyos.picoamp.NsisTest dir installer.exe ...
   dir holds the presets that every installer must contain; "-" only lists. Then feeds broken installers. */
package io.github.belyos.picoamp;
import java.io.File; import java.nio.file.*; import java.util.*;
public class NsisTest {
    public static void main(String[] a) throws Exception {
        int bad = 0; Random r = new Random(3); for (int k = 1; k < a.length; k++) { byte[] f = Files.readAllBytes(Paths.get(a[k])); long t = System.nanoTime(); LinkedHashMap<String, byte[]> m = Nsis.presets(f); long ms = (System.nanoTime() - t) / 1000000; int ok = 0;
            if (a[0].equals("-")) { for (Map.Entry<String, byte[]> x : m.entrySet()) System.out.println("  " + x.getKey() + "  " + x.getValue().length); ok = m.size(); }
            else { File[] want = new File(a[0]).listFiles(); for (File w : want) { byte[] g = m.get(w.getName()); if (g != null && Arrays.equals(g, Files.readAllBytes(w.toPath()))) ok++; else System.out.println("  missing or different: " + w.getName()); } if (ok != want.length || m.size() != ok) bad++; }
            System.out.println(new File(a[k]).getName() + ": " + m.size() + " presets, " + ok + " right, " + ms + " ms");
            for (int q = 0; q < 150; q++) { byte[] g = f.clone(); int n = 1 + r.nextInt(20), s = Math.max(0, f.length - 300000 + r.nextInt(1000)); for (int j = 0; j < n; j++) g[r.nextInt(4) == 0 ? r.nextInt(g.length) : s + r.nextInt(g.length - s)] = (byte) r.nextInt(256); Nsis.presets(r.nextInt(5) == 0 ? Arrays.copyOf(g, r.nextInt(g.length)) : g); } }
        System.exit(bad == 0 ? 0 : 1); }
}
