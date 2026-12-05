// AI-authored (agent-generated) Haxe translation of the coro-prime-sieve benchmark (PLB's Python/Lua/Go
// versions: a daisy chain of generators/filters, one per prime found).  Haxe 4.3.7 has no coroutines or
// channels, so each stage is a pull generator object (Haxe's Iterator idiom: `next()` pulls from the source
// stage) - the same dataflow as the Lua coroutine / Python generator versions.   Usage: App N  (prints N primes)
class Gen {
	public function new() {}
	public function next():Int return 0;
}

class Counter extends Gen {
	var cur = 2;
	override public function next():Int return cur++;
}

class Filter extends Gen {
	final src:Gen;
	final prime:Int;
	public function new(src:Gen, prime:Int) {
		super();
		this.src = src;
		this.prime = prime;
	}
	override public function next():Int {
		while (true) {
			final i = src.next();
			if (i % prime != 0)
				return i;
		}
	}
}

class App {
	static function main() {
		final args = Sys.args();
		final n = args.length > 0 ? Std.parseInt(args[0]) : 1000;
		var ch:Gen = new Counter();
		final out = new StringBuf();
		for (_ in 0...n) {
			final prime = ch.next();
			out.add(prime);
			out.add("\n");
			ch = new Filter(ch, prime);
		}
		Sys.print(out.toString());
	}
}
