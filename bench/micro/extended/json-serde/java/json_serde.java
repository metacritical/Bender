// AI-authored (agent-generated) Java implementation of the json-serde benchmark (workload of PLB's
// bench/algorithm/json-serde programs; same structure as the Bender and C ports).  Own small RFC 8259
// parser and compact serializer (no JSON library).  Objects keep insertion order (parallel key/value
// lists); null is a sentinel.  Numbers print as integers when integral and < 1e15, else the shortest of
// %.15g/%.16g/%.17g that round-trips (Java has no %g that behaves like C's, so the digits come from
// BigDecimal rounding to 15/16/17 significant digits).  KNOWN NON-EQUIVALENCE: reference programs print md5
// of the serialisations; this program prints the two serialisations (one per line) and the harness md5s them.
// Usage: app NAME N   (reads NAME.json from the cwd)
import java.math.BigDecimal;
import java.math.MathContext;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Paths;
import java.util.ArrayList;

final class app {
    static final Object NULL = new Object();

    static final class Obj {
        final ArrayList<String> keys = new ArrayList<>();
        final ArrayList<Object> vals = new ArrayList<>();
    }

    static final class Parser {
        final String s;
        int i = 0;
        Parser(String s) { this.s = s; }

        void ws() {
            while (i < s.length()) {
                char c = s.charAt(i);
                if (c == ' ' || c == '\n' || c == '\r' || c == '\t') i++; else break;
            }
        }

        String string() {
            int start = ++i;
            while (s.charAt(i) != '"' && s.charAt(i) != '\\') i++;
            if (s.charAt(i) == '"') return s.substring(start, i++);
            StringBuilder b = new StringBuilder(s.substring(start, i));
            while (true) {
                char c = s.charAt(i++);
                if (c == '"') return b.toString();
                if (c != '\\') { b.append(c); continue; }
                char e = s.charAt(i++);
                switch (e) {
                    case 'n': b.append('\n'); break;
                    case 't': b.append('\t'); break;
                    case 'r': b.append('\r'); break;
                    case 'b': b.append('\b'); break;
                    case 'f': b.append('\f'); break;
                    case 'u': b.append((char) Integer.parseInt(s.substring(i, i + 4), 16)); i += 4; break;
                    default: b.append(e);
                }
            }
        }

        Object value() {
            ws();
            char c = s.charAt(i);
            if (c == '{') {
                Obj o = new Obj();
                i++; ws();
                if (s.charAt(i) == '}') { i++; return o; }
                while (true) {
                    ws();
                    o.keys.add(string());
                    ws(); i++;                       // ':'
                    o.vals.add(value());
                    ws();
                    if (s.charAt(i++) != ',') return o;
                }
            } else if (c == '[') {
                ArrayList<Object> a = new ArrayList<>();
                i++; ws();
                if (s.charAt(i) == ']') { i++; return a; }
                while (true) {
                    a.add(value());
                    ws();
                    if (s.charAt(i++) != ',') return a;
                }
            } else if (c == '"') {
                return string();
            } else if (c == 't') { i += 4; return Boolean.TRUE; }
            else if (c == 'f') { i += 5; return Boolean.FALSE; }
            else if (c == 'n') { i += 4; return NULL; }
            int start = i;
            while (i < s.length()) {
                char d = s.charAt(i);
                if ((d >= '0' && d <= '9') || d == '-' || d == '+' || d == '.' || d == 'e' || d == 'E') i++; else break;
            }
            return Double.parseDouble(s.substring(start, i));
        }
    }

    static void putString(StringBuilder b, String s) {
        b.append('"');
        for (int i = 0; i < s.length(); i++) {
            char c = s.charAt(i);
            if (c == '"') b.append("\\\"");
            else if (c == '\\') b.append("\\\\");
            else if (c == '\n') b.append("\\n");
            else if (c == '\t') b.append("\\t");
            else if (c == '\r') b.append("\\r");
            else if (c < 32) b.append(String.format("\\u%04x", (int) c));
            else b.append(c);
        }
        b.append('"');
    }

    /** %.{prec}g formatting of x (|x| in the plain-notation range used by this data set). */
    static String g(double x, int prec) {
        BigDecimal d = new BigDecimal(x).round(new MathContext(prec));
        String t = d.stripTrailingZeros().toPlainString();
        return t;
    }

    static void putNumber(StringBuilder b, double x) {
        if (x == Math.floor(x) && Math.abs(x) < 1e15) { b.append((long) x); return; }
        String r = g(x, 15);
        if (Double.parseDouble(r) != x) r = g(x, 16);
        if (Double.parseDouble(r) != x) r = g(x, 17);
        b.append(r);
    }

    @SuppressWarnings("unchecked")
    static void ser(StringBuilder b, Object v) {
        if (v instanceof Double) putNumber(b, (Double) v);
        else if (v instanceof String) putString(b, (String) v);
        else if (v == Boolean.TRUE) b.append("true");
        else if (v == Boolean.FALSE) b.append("false");
        else if (v == NULL) b.append("null");
        else if (v instanceof Obj) {
            Obj o = (Obj) v;
            b.append('{');
            for (int i = 0; i < o.keys.size(); i++) {
                if (i > 0) b.append(',');
                putString(b, o.keys.get(i));
                b.append(':');
                ser(b, o.vals.get(i));
            }
            b.append('}');
        } else {
            ArrayList<Object> a = (ArrayList<Object>) v;
            b.append('[');
            for (int i = 0; i < a.size(); i++) {
                if (i > 0) b.append(',');
                ser(b, a.get(i));
            }
            b.append(']');
        }
    }

    public static void main(String[] args) throws Exception {
        String name = args.length > 0 ? args[0] : "sample";
        int n = args.length > 1 ? Integer.parseInt(args[1]) : 10;
        String text = new String(Files.readAllBytes(Paths.get(name + ".json")), StandardCharsets.UTF_8);
        java.io.PrintStream out = new java.io.PrintStream(new java.io.FileOutputStream(java.io.FileDescriptor.out), false, "UTF-8");
        StringBuilder b = new StringBuilder();
        ser(b, new Parser(text).value());
        b.append('\n');
        out.print(b);
        ArrayList<Object> list = new ArrayList<>();
        for (int i = 0; i < n; i++) list.add(new Parser(text).value());
        b.setLength(0);
        ser(b, list);
        b.append('\n');
        out.print(b);
        out.flush();
    }
}
