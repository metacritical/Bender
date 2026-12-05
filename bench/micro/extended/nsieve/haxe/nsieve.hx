// AI-authored translation (agent-generated) of bench/algorithm/nsieve/1.c
// (Programming-Language-Benchmarks): sieve of Eratosthenes over
// 10000<<n, 10000<<(n-1), 10000<<(n-2) one-byte flags.
// Built as App.hx.  Usage: app N
import haxe.io.Bytes;

class App {
	static function nsieve(m:Int) {
		var flags = Bytes.alloc(m);
		flags.fill(0, m, 1);
		var count = 0;
		for (i in 2...m) {
			if (flags.get(i) != 0) {
				count++;
				var j = i << 1;
				while (j < m) {
					flags.set(j, 0);
					j += i;
				}
			}
		}
		Sys.println("Primes up to " + StringTools.lpad(Std.string(m), " ", 8) + " " + StringTools.lpad(Std.string(count), " ", 8));
	}

	static function main() {
		var args = Sys.args();
		var n = args.length > 0 ? Std.parseInt(args[0]) : 4;
		for (i in 0...3)
			nsieve(10000 << (n - i));
	}
}
