// AI-authored implementation (agent-generated): driver for the OpenSimplex benchmark.
// For each pass p (seed = p) sums noise over a 1024x1024 grid at (x/64, y/64); prints the
// total with 6 decimals.  Usage: app PASSES
class Main {
	static function main() {
		var args = Sys.args();
		var passes = args.length > 0 ? Std.parseInt(args[0]) : 1;
		var total:Float = 0;
		for (pass in 0...passes) {
			var n = new OpenSimplexNoise(pass);
			for (y in 0...1024) {
				var fy = y / 64.0;
				for (x in 0...1024) total += n.eval(x / 64.0, fy);
			}
		}
		Sys.println(fixed6(total));
	}

	// "%.6f" formatting
	static function fixed6(v:Float):String {
		var neg = v < 0;
		var scaled = Math.ffloor(Math.abs(v) * 1e6 + 0.5);
		var ip = Math.ffloor(scaled / 1e6);
		var fp = Std.string(Std.int(scaled - ip * 1e6));
		while (fp.length < 6) fp = "0" + fp;
		return (neg ? "-" : "") + Std.string(ip) + "." + fp;
	}
}
