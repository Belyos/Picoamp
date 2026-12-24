/* javac -d /tmp/tt app/java/io/github/belyos/picoamp/Tree.java test/TreeTest.java && java -cp /tmp/tt io.github.belyos.picoamp.TreeTest outdir preset.avs ...
   Every preset must come back byte for byte, also when all its effects are decoded and encoded again. Writes changed versions to outdir. */
package io.github.belyos.picoamp;
import java.nio.file.*; import java.util.*;
public class TreeTest {
    static int bad; static void ck(boolean ok, String s) { if (!ok) { bad++; System.out.println("FAIL " + s); } }
    public static void main(String[] a) throws Exception {
        Tree.learn(new String(Files.readAllBytes(Paths.get("app/assets/avs.txt")), "UTF-8")); int n = 0, nodes = 0, re = 0;
        for (int k = 1; k < a.length; k++) { byte[] b = Files.readAllBytes(Paths.get(a[k])); String f = Paths.get(a[k]).getFileName().toString(); Tree t = Tree.read(b); ck(t != null, f); if (t == null) continue; n++; ck(Arrays.equals(b, t.bytes()), "round trip " + f);
            for (Tree.Node x : t.rows()) { nodes++; Tree.Def d = Tree.def(x); if (d == null) continue; byte[] o = x.list() ? x.head : x.data; Object[] v = Tree.get(x, d); Tree.set(x, d, v); byte[] w = x.list() ? x.head : x.data; if (Arrays.equals(o, w)) re++; ck(Arrays.deepEquals(v, Tree.get(x, d)), "values " + f + " " + d.name); }
            Files.write(Paths.get(a[0], f), t.bytes()); byte[] on = t.bytes(); for (Tree.Node x : t.rows()) { boolean was = Tree.on(x); Tree.on(x, !was); ck(Tree.on(x) != was, "switch " + f + " " + Tree.name(x)); Tree u = Tree.read(t.bytes()); ck(u.rows().size() == t.rows().size(), "off node " + f); Tree.on(x, was); } ck(Arrays.equals(on, t.bytes()), "switch back " + f); }
        Tree t = new Tree(); int made = 0; for (Tree.Def d : Tree.defs()) if (d.group != '-') { Tree.Node x = Tree.make(d); x.up = t.root; t.root.kids.add(x); made++; Tree one = new Tree(); Tree.Node s = Tree.make(Tree.key("36")), y = Tree.make(d); s.up = y.up = one.root; one.root.kids.add(s); one.root.kids.add(y); Files.write(Paths.get(a[0], "new_" + d.name.replace(' ', '_') + ".avs"), one.bytes()); }
        Tree u = Tree.read(t.bytes()); ck(u.rows().size() == made, "all effects"); ck(Arrays.equals(u.bytes(), t.bytes()), "all effects again");
        Random r = new Random(5); for (int q = 0; q < 20000; q++) { ArrayList<Tree.Node> l = t.rows(); Tree.Node x = l.get(r.nextInt(l.size())), y = l.get(r.nextInt(l.size())); switch (r.nextInt(6)) { case 0: if (l.size() < 80) { Tree.Node c = Tree.copy(x); Tree.place(c, y, false); } break; case 1: if (l.size() > 20) Tree.remove(x); break; case 2: Tree.on(x, r.nextBoolean()); break; default: Tree.place(x, y, y.list() && r.nextBoolean()); }
            if (q % 50 == 0) { byte[] b = t.bytes(); Tree z = Tree.read(b); ck(Arrays.equals(b, z.bytes()) && z.rows().size() == t.rows().size(), "shuffle " + q); } for (Tree.Node k : t.rows()) ck(k.up.kids.contains(k), "parent"); }
        System.out.println(n + " presets, " + nodes + " effects, " + re + " identical after decoding, " + made + " new ones, " + bad + " failures"); System.exit(bad == 0 ? 0 : 1); }
}
