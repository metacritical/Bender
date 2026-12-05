// AI-authored implementation (agent-generated) of SHA-256 (FIPS 180-4) in Haxe, written for
// this suite from the published standard; not haxe.crypto.Sha256 and no third-party file is copied.
// Workload (defined by this suite): for ROUNDS rounds, for each line of data.txt append
// hex(sha256(line)) to allHash; then print hex(sha256(all lines concatenated)) and
// hex(sha256(allHash)).   Built as App.hx.  Usage: app ROUNDS   (reads data.txt from the cwd)
import haxe.io.Bytes;
import sys.io.File;

class App {
	static var K:Array<Int> = [
		0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
		0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
		0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
		0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
		0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
		0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
		0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
		0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2
	];
	static var HEX = "0123456789abcdef";

	static inline function ror(x:Int, n:Int):Int return (x >>> n) | (x << (32 - n));

	static function digest(msg:Bytes):String {
		var n = msg.length;
		var total = ((n + 8) >> 6 << 6) + 64; // padded length, multiple of 64
		var buf = Bytes.alloc(total);
		buf.blit(0, msg, 0, n);
		buf.set(n, 0x80);
		var bits = n * 8;
		buf.set(total - 4, (bits >>> 24) & 0xff);
		buf.set(total - 3, (bits >>> 16) & 0xff);
		buf.set(total - 2, (bits >>> 8) & 0xff);
		buf.set(total - 1, bits & 0xff);
		var h0 = 0x6a09e667, h1 = 0xbb67ae85, h2 = 0x3c6ef372, h3 = 0xa54ff53a;
		var h4 = 0x510e527f, h5 = 0x9b05688c, h6 = 0x1f83d9ab, h7 = 0x5be0cd19;
		var w = new Array<Int>();
		for (i in 0...64) w.push(0);
		var off = 0;
		while (off < total) {
			for (i in 0...16) {
				var j = off + 4 * i;
				w[i] = (buf.get(j) << 24) | (buf.get(j + 1) << 16) | (buf.get(j + 2) << 8) | buf.get(j + 3);
			}
			for (i in 16...64) {
				var x = w[i - 15], y = w[i - 2];
				var s0 = ror(x, 7) ^ ror(x, 18) ^ (x >>> 3);
				var s1 = ror(y, 17) ^ ror(y, 19) ^ (y >>> 10);
				w[i] = w[i - 16] + s0 + w[i - 7] + s1;
			}
			var a = h0, b = h1, c = h2, d = h3, e = h4, f = h5, g = h6, h = h7;
			for (i in 0...64) {
				var t1 = h + (ror(e, 6) ^ ror(e, 11) ^ ror(e, 25)) + ((e & f) ^ (~e & g)) + K[i] + w[i];
				var t2 = (ror(a, 2) ^ ror(a, 13) ^ ror(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
				h = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
			}
			h0 += a; h1 += b; h2 += c; h3 += d; h4 += e; h5 += f; h6 += g; h7 += h;
			off += 64;
		}
		var sb = new StringBuf();
		for (v in [h0, h1, h2, h3, h4, h5, h6, h7])
			for (k in 0...8) sb.addChar(HEX.charCodeAt((v >>> (28 - 4 * k)) & 15));
		return sb.toString();
	}

	static function main() {
		var args = Sys.args();
		var rounds = args.length > 0 ? Std.parseInt(args[0]) : 2;
		var lines = File.getContent("data.txt").split("\n").filter(function(l) return l.length > 0);
		var all = new StringBuf();
		for (r in 0...rounds)
			for (text in lines) all.add(digest(Bytes.ofString(text)));
		Sys.println(digest(Bytes.ofString(lines.join(""))));
		Sys.println(digest(Bytes.ofString(all.toString())));
	}
}
