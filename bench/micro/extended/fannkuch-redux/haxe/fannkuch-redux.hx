// AI-authored translation (agent-generated) of the single-threaded
// fannkuch-redux algorithm (count-down rotation driver; same as
// bench/algorithm/fannkuch-redux/1.rs of Programming-Language-Benchmarks).
// Built as App.hx.  Usage: app N
class App {
	static function main() {
		var args = Sys.args();
		var n = args.length > 0 ? Std.parseInt(args[0]) : 7;
		var perm1 = new Array<Int>();
		var count = new Array<Int>();
		var perm = new Array<Int>();
		for (i in 0...n) {
			perm1.push(i);
			count.push(0);
			perm.push(0);
		}
		var maxflips = 0;
		var checksum = 0;
		var permcount = 0;
		var r = n;
		while (true) {
			while (r != 1) {
				count[r - 1] = r;
				r--;
			}
			for (i in 0...n)
				perm[i] = perm1[i];
			var flips = 0;
			var k = perm[0];
			while (k != 0) {
				var i = 0;
				var j = k;
				while (i < j) {
					var t = perm[i];
					perm[i] = perm[j];
					perm[j] = t;
					i++;
					j--;
				}
				flips++;
				k = perm[0];
			}
			if (flips > maxflips)
				maxflips = flips;
			checksum += permcount % 2 == 0 ? flips : -flips;
			var done = false;
			while (true) {
				if (r == n) {
					done = true;
					break;
				}
				var p0 = perm1[0];
				for (i in 0...r)
					perm1[i] = perm1[i + 1];
				perm1[r] = p0;
				count[r]--;
				if (count[r] > 0)
					break;
				r++;
			}
			if (done)
				break;
			permcount++;
		}
		Sys.println(checksum + "\nPfannkuchen(" + n + ") = " + maxflips);
	}
}
