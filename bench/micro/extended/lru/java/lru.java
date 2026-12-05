// AI-authored (agent-generated) Java translation of the LRU benchmark (workload of PLB's bench/algorithm/lru
// programs; see lru/c/lru.c).  Idiomatic Java: an access-ordered LinkedHashMap is the LRU structure
// (get and put move the entry to the most-recent end; the eldest entry is evicted at capacity).
// Usage: app SIZE N   (prints hits then misses)
import java.util.LinkedHashMap;
import java.util.Map;

final class app {
    static final class Lru extends LinkedHashMap<Integer, Integer> {
        private final int size;
        Lru(int size) { super(size * 2, 0.75f, true); this.size = size; }
        @Override protected boolean removeEldestEntry(Map.Entry<Integer, Integer> eldest) { return size() > size; }
    }

    static long lcg(long s) { return (1103515245L * s + 12345L) & 0x7fffffffL; }

    public static void main(String[] args) {
        int size = args.length > 0 ? Integer.parseInt(args[0]) : 100;
        int n = args.length > 1 ? Integer.parseInt(args[1]) : 1000;
        long mod = size * 10L;
        long s0 = 0, s1 = 1;
        long hit = 0, missed = 0;
        Lru lru = new Lru(size);
        for (int i = 0; i < n; i++) {
            s0 = lcg(s0);
            int n0 = (int) (s0 % mod);
            lru.put(n0, n0);
            s1 = lcg(s1);
            int n1 = (int) (s1 % mod);
            if (lru.get(n1) != null) hit++; else missed++;
        }
        System.out.println(hit);
        System.out.println(missed);
    }
}
