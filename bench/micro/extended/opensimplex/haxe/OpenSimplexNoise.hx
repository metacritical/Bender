// AI-authored implementation (agent-generated) of 2D OpenSimplex noise in Haxe.
// Algorithm: OpenSimplex noise by Kurt Spencer, released into the public domain
// (https://gist.github.com/KdotJPG/b1270127455a94ac5d19).  Written for this suite from the
// published algorithm; no third-party source file is copied.
import haxe.Int64;

class OpenSimplexNoise {
	static inline var STRETCH = -0.211324865405187;
	static inline var SQUISH = 0.366025403784439;
	static inline var NORM = 47.0;
	static var GRAD:Array<Int> = [5, 2, 2, 5, -5, 2, -2, 5, 5, -2, 2, -5, -5, -2, -2, -5];

	var perm:Array<Int>;

	public function new(seed:Int) {
		var src = [for (i in 0...256) i];
		perm = [for (i in 0...256) 0];
		var mul = Int64.make(0x5851F42D, 0x4C957F2D); // 6364136223846793005
		var inc = Int64.make(0x14057B7E, 0xF767814F); // 1442695040888963407
		var s:Int64 = Int64.ofInt(seed);
		for (k in 0...3) s = s * mul + inc;
		var i = 255;
		while (i >= 0) {
			s = s * mul + inc;
			var r = Int64.toInt(Int64.mod(s + 31, Int64.ofInt(i + 1)));
			if (r < 0) r += i + 1;
			perm[i] = src[r];
			src[r] = src[i];
			i--;
		}
	}

	static inline function floorI(v:Float):Int {
		var i = Std.int(v);
		return v < i ? i - 1 : i;
	}

	inline function contrib(xi:Int, yi:Int, dx:Float, dy:Float):Float {
		var a = 2.0 - dx * dx - dy * dy;
		if (a <= 0) return 0.0;
		var g = perm[(perm[xi & 255] + yi) & 255] & 14;
		a *= a;
		return a * a * (GRAD[g] * dx + GRAD[g + 1] * dy);
	}

	public function eval(x:Float, y:Float):Float {
		var so = (x + y) * STRETCH;
		var xs = x + so, ys = y + so;
		var xb = floorI(xs), yb = floorI(ys);
		var sq = (xb + yb) * SQUISH;
		var dx0 = x - (xb + sq), dy0 = y - (yb + sq);
		var fx = xs - xb, fy = ys - yb, sum = fx + fy;
		var v = 0.0;
		v += contrib(xb + 1, yb, dx0 - 1 - SQUISH, dy0 - 0 - SQUISH);
		v += contrib(xb, yb + 1, dx0 - 0 - SQUISH, dy0 - 1 - SQUISH);
		var ex:Int, ey:Int;
		var edx:Float, edy:Float;
		if (sum <= 1) {
			var z = 1 - sum;
			if (z > fx || z > fy) {
				if (fx > fy) { ex = xb + 1; ey = yb - 1; edx = dx0 - 1; edy = dy0 + 1; }
				else { ex = xb - 1; ey = yb + 1; edx = dx0 + 1; edy = dy0 - 1; }
			} else {
				ex = xb + 1; ey = yb + 1;
				edx = dx0 - 1 - 2 * SQUISH; edy = dy0 - 1 - 2 * SQUISH;
			}
		} else {
			var z = 2 - sum;
			if (z < fx || z < fy) {
				if (fx > fy) { ex = xb + 2; ey = yb; edx = dx0 - 2 - 2 * SQUISH; edy = dy0 - 2 * SQUISH; }
				else { ex = xb; ey = yb + 2; edx = dx0 - 2 * SQUISH; edy = dy0 - 2 - 2 * SQUISH; }
			} else {
				ex = xb; ey = yb; edx = dx0; edy = dy0;
			}
			xb += 1; yb += 1;
			dx0 = dx0 - 1 - 2 * SQUISH;
			dy0 = dy0 - 1 - 2 * SQUISH;
		}
		v += contrib(xb, yb, dx0, dy0);
		v += contrib(ex, ey, edx, edy);
		return v / NORM;
	}
}
