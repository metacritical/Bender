// AI-authored translation of the official JuliaLang C port; not an official JuliaLang benchmark port.
//
// Source: JuliaLang/Microbenchmarks c/perf.c. Same 8 rows, same sizes, min of NITER=5 runs.
// Differences (all deliberate, see README.md):
//  - No dSFMT/randmtzig in Haxe: a small xorshift128 RNG and a Marsaglia polar normal
//    generator replace them, so RNG-dependent values differ from the C port.
//  - No BLAS: matrix_multiply and matrix_statistics are plain scalar triple loops over
//    haxe.ds.Vector<Float> (hl.NativeArray<Float> on HL), exactly like Bender's
//    scalar-loop matrix_statistics. matrix_multiply here is NOT BLAS.
//  - mandelbrot uses explicit real/imag scalars (no complex type in Haxe).
import haxe.ds.Vector;

class Rng {
	var x:Int = 123456789;
	var y:Int = 362436069;
	var z:Int = 521288629;
	var w:Int = 88675123;
	var spare:Float = 0.0;
	var hasSpare:Bool = false;

	public function new(seed:Int) {
		w ^= seed;
	}

	public inline function u32():Int {
		var t = x ^ (x << 11);
		x = y;
		y = z;
		z = w;
		w = (w ^ (w >>> 19)) ^ (t ^ (t >>> 8));
		return w;
	}

	// uniform in [0,1) with 53 random bits
	public inline function uniform():Float {
		var a = u32() >>> 5;
		var b = u32() >>> 6;
		return (a * 67108864.0 + b) / 9007199254740992.0;
	}

	public function randn():Float {
		if (hasSpare) {
			hasSpare = false;
			return spare;
		}
		var u = 0.0, v = 0.0, s = 1.0;
		while (s >= 1.0 || s == 0.0) {
			u = 2.0 * uniform() - 1.0;
			v = 2.0 * uniform() - 1.0;
			s = u * u + v * v;
		}
		var m = Math.sqrt(-2.0 * Math.log(s) / s);
		spare = v * m;
		hasSpare = true;
		return u * m;
	}
}

class Perf {
	static inline var NITER = 5;
	static var sink:Float = 0.0; // stands in for C's volatile sum
	static var fibarg:Int = 20; // non-constant arg (C uses a volatile)
	static var fibsink:Int = 0;

	static inline function now():Float {
		return haxe.Timer.stamp();
	}

	static function fib(n:Int):Int {
		return n < 2 ? n : fib(n - 1) + fib(n - 2);
	}

	static function parseInt(s:String, base:Int):Int {
		var n = 0;
		for (i in 0...s.length) {
			var c = s.charCodeAt(i);
			var d = 0;
			if (c >= 48 && c <= 57) d = c - 48;
			else if (c >= 65 && c <= 90) d = c - 65 + 10;
			else if (c >= 97 && c <= 122) d = c - 97 + 10;
			else throw "bad digit";
			if (base <= d) throw "bad digit";
			n = n * base + d;
		}
		return n;
	}

	static function hex(n:Int):String {
		var s = StringTools.hex(n, 8).toLowerCase();
		var i = 0;
		while (i < s.length - 1 && s.charCodeAt(i) == 48) i++;
		return s.substr(i);
	}

	static function mandel(cr:Float, ci:Float):Int {
		var zr = cr, zi = ci;
		var n = 0;
		while (n < 80) {
			if (zr * zr + zi * zi > 4.0) return n;
			var t = zr * zr - zi * zi + cr;
			zi = 2.0 * zr * zi + ci;
			zr = t;
			n++;
		}
		return 80;
	}

	static function mandelperf():Int {
		var total = 0;
		for (i in 0...21) {
			for (j in 0...26) {
				total += mandel((j - 20) / 10.0, (i - 10) / 10.0);
			}
		}
		return total;
	}

	static function quicksort(a:Vector<Float>, lo:Int, hi:Int):Void {
		var i = lo;
		var j = hi;
		while (i < hi) {
			var pivot = a[(lo + hi) >> 1];
			while (i <= j) {
				while (a[i] < pivot) i = i + 1;
				while (a[j] > pivot) j = j - 1;
				if (i <= j) {
					var t = a[i];
					a[i] = a[j];
					a[j] = t;
					i = i + 1;
					j = j - 1;
				}
			}
			if (lo < j) quicksort(a, lo, j);
			lo = i;
			j = hi;
		}
	}

	static function pisum():Float {
		for (j in 0...500) {
			var s = 0.0;
			for (k in 1...10001) {
				s += 1.0 / (k * k);
			}
			sink = s;
		}
		return sink;
	}

	// c = a*b, n x n row-major, scalar loops (NOT BLAS)
	static function matmul(c:Vector<Float>, a:Vector<Float>, b:Vector<Float>, n:Int):Void {
		for (i in 0...n * n) c[i] = 0.0;
		for (i in 0...n) {
			for (k in 0...n) {
				var aik = a[i * n + k];
				for (j in 0...n) {
					c[i * n + j] += aik * b[k * n + j];
				}
			}
		}
	}

	// g = a^T a, a is m x n row-major, g is n x n
	static function gram(g:Vector<Float>, a:Vector<Float>, m:Int, n:Int):Void {
		for (i in 0...n) {
			for (j in 0...n) {
				var s = 0.0;
				for (k in 0...m) s += a[k * n + i] * a[k * n + j];
				g[i * n + j] = s;
			}
		}
	}

	static function trace4(g:Vector<Float>, n:Int):Float {
		var g2 = new Vector<Float>(n * n);
		var g4 = new Vector<Float>(n * n);
		matmul(g2, g, g, n);
		matmul(g4, g2, g2, n);
		var tr = 0.0;
		for (i in 0...n) tr += g4[i * n + i];
		return tr;
	}

	static function fillRandn(a:Vector<Float>, rng:Rng):Void {
		for (i in 0...a.length) a[i] = rng.randn();
	}

	static function randmatstat(t:Int):Float {
		var rng = new Rng(1234);
		var v = new Vector<Float>(t);
		var w = new Vector<Float>(t);
		var a = new Vector<Float>(25);
		var b = new Vector<Float>(25);
		var c = new Vector<Float>(25);
		var d = new Vector<Float>(25);
		var P = new Vector<Float>(100);
		var Q = new Vector<Float>(100);
		var G1 = new Vector<Float>(400);
		var G2 = new Vector<Float>(100);
		for (it in 0...t) {
			fillRandn(a, rng);
			fillRandn(b, rng);
			fillRandn(c, rng);
			fillRandn(d, rng);
			for (i in 0...5) {
				for (j in 0...5) {
					var k = i * 5 + j;
					P[i * 20 + j] = a[k];
					P[i * 20 + j + 5] = b[k];
					P[i * 20 + j + 10] = c[k];
					P[i * 20 + j + 15] = d[k];
					Q[i * 10 + j] = a[k];
					Q[i * 10 + j + 5] = b[k];
					Q[(i + 5) * 10 + j] = c[k];
					Q[(i + 5) * 10 + j + 5] = d[k];
				}
			}
			gram(G1, P, 5, 20);
			v[it] = trace4(G1, 20);
			gram(G2, Q, 10, 10);
			w[it] = trace4(G2, 10);
		}
		var v1 = 0.0, v2 = 0.0, w1 = 0.0, w2 = 0.0;
		for (i in 0...t) {
			v1 += v[i];
			v2 += v[i] * v[i];
			w1 += w[i];
			w2 += w[i] * w[i];
		}
		var s1 = Math.sqrt((t * (t * v2 - v1 * v1)) / ((t - 1) * v1 * v1));
		var s2 = Math.sqrt((t * (t * w2 - w1 * w1)) / ((t - 1) * w1 * w1));
		// both must be in (0.5,1.0) per the C assert; return s1, caller checks s2 via global
		lastS2 = s2;
		return s1;
	}
	static var lastS2:Float = 0.0;

	static function randmatmul(n:Int):Float {
		var rng = new Rng(1776);
		var a = new Vector<Float>(n * n);
		var b = new Vector<Float>(n * n);
		var c = new Vector<Float>(n * n);
		for (i in 0...n * n) a[i] = rng.uniform();
		for (i in 0...n * n) b[i] = rng.uniform();
		matmul(c, a, b, n);
		return c[0];
	}

	static function printfd(n:Int):Int {
		var path = Sys.getEnv("HAXE_MICRO_PRINT_FILE");
		if (path == null) path = "/dev/null";
		var f = sys.io.File.write(path, false);
		for (i in 0...n) f.writeString(i + " " + (i + 1) + "\n");
		f.close();
		return n;
	}

	static function printPerf(name:String, t:Float):Void {
		var us = Math.round(t * 1e9); // ms * 1e6
		var whole = Std.int(us / 1000000);
		var frac = Std.string(us - whole * 1000000);
		while (frac.length < 6) frac = "0" + frac;
		Sys.println("haxe," + name + "," + whole + "." + frac);
	}

	static function check(ok:Bool, what:String):Void {
		if (!ok) {
			Sys.println("CHECK FAILED: " + what);
			Sys.exit(1);
		}
	}

	static function main() {
		var t:Float, tmin:Float;

		check(fib(20) == 6765, "fib");
		tmin = Math.POSITIVE_INFINITY;
		for (i in 0...NITER) {
			t = now();
			for (j in 0...1000) fibsink += fib(fibarg + (fibsink >>> 31)); // data-dependent arg (always 20) defeats hoisting; C uses a volatile
			t = now() - t;
			if (t < tmin) tmin = t;
		}
		printPerf("recursion_fibonacci", tmin / 1000);

		tmin = Math.POSITIVE_INFINITY;
		var prng = new Rng(0);
		for (i in 0...NITER) {
			t = now();
			for (k in 0...100000) {
				var n = prng.u32();
				var s = hex(n);
				var m = parseInt(s, 16);
				if (m != n) check(false, "parse round trip");
			}
			t = now() - t;
			if (t < tmin) tmin = t;
		}
		printPerf("parse_integers", tmin / 100);

		var msum2 = 0;
		tmin = Math.POSITIVE_INFINITY;
		for (i in 0...NITER) {
			t = now();
			var s = mandelperf();
			t = now() - t;
			msum2 += s;
			if (t < tmin) tmin = t;
		}
		check(msum2 == 14791 * NITER, "mandelbrot sum " + msum2);
		printPerf("userfunc_mandelbrot", tmin);

		var qr = new Rng(0);
		{
			var d = new Vector<Float>(5000);
			for (k in 0...5000) d[k] = qr.uniform();
			quicksort(d, 0, 4999);
			for (k in 1...5000) check(d[k - 1] <= d[k], "sorted");
		}
		tmin = Math.POSITIVE_INFINITY;
		for (i in 0...NITER) {
			t = now();
			var d = new Vector<Float>(5000);
			for (k in 0...5000) d[k] = qr.uniform();
			quicksort(d, 0, 4999);
			t = now() - t;
			if (t < tmin) tmin = t;
		}
		printPerf("recursion_quicksort", tmin);

		var pi = 0.0;
		tmin = Math.POSITIVE_INFINITY;
		for (i in 0...NITER) {
			t = now();
			pi = pisum();
			t = now() - t;
			if (t < tmin) tmin = t;
		}
		check(Math.abs(pi - 1.644834071848065) < 1e-12, "pi " + pi);
		printPerf("iteration_pi_sum", tmin);

		var s1 = 0.0;
		tmin = Math.POSITIVE_INFINITY;
		for (i in 0...NITER) {
			t = now();
			s1 = randmatstat(1000);
			t = now() - t;
			if (t < tmin) tmin = t;
		}
		check(0.5 < s1 && s1 < 1.0 && 0.5 < lastS2 && lastS2 < 1.0, "randmatstat " + s1 + " " + lastS2);
		printPerf("matrix_statistics", tmin);

		tmin = Math.POSITIVE_INFINITY;
		for (i in 0...NITER) {
			t = now();
			var c0 = randmatmul(1000);
			check(0 <= c0, "matmul");
			t = now() - t;
			if (t < tmin) tmin = t;
		}
		printPerf("matrix_multiply", tmin);

		var pn = 0;
		tmin = Math.POSITIVE_INFINITY;
		for (i in 0...NITER) {
			t = now();
			pn = printfd(100000);
			t = now() - t;
			if (t < tmin) tmin = t;
		}
		check(pn == 100000, "print");
		printPerf("print_to_file", tmin);
	}
}
