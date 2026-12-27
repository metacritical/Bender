#!/bin/sh
# AI-authored Phase 8.5J gate. From a checkout with a native-executor build
# and host C compiler: make -j4 all && sh test/wpo-compile-partition.sh
set -eu

bender=${BENDER:-$PWD/build/bender}
test -x "$bender" || { echo "wpo-compile-partition: $bender is not built" >&2; exit 1; }
root=$(mktemp -d "${TMPDIR:-/tmp}/wpo-compile-partition.XXXXXXXX")
trap 'rm -rf "$root"' EXIT
mkdir "$root/staging"
printf '%s\n' 'static int owned_state;' > "$root/unsupported.c"

export BENDER_TOOLS="$PWD/tools"
export LC_ALL=C BENDER_NO_PROFILE=1 BENDER_JIT=off BENDER_NATIVE_EXECUTORS=1
unset BENDER_NATIVE_FORCE_DEOPT
fixture=test/fixtures/wpo-vector.ben
"$bender" --no-jit "$fixture" > "$root/vm.out"
test -s "$root/vm.out"
"$bender" --aot "$fixture" --native --native-telemetry --no-auto-pgo --no-jit \
    -o "$root/image" > "$root/build.log" 2>&1 || { cat "$root/build.log" >&2; exit 1; }

cat > "$root/check.ben" <<'EOF'
(def m (require (string (os/getenv "BENDER_TOOLS") "/aot-compile-partition.ben")))
(def analyze ((m 'analyze) :value))
(def partition ((m 'partition) :value))
(def [_ native-c staging unsupported] (dyn :args))
(def original (string (slurp native-c)))
(def other (string (slurp unsupported)))

(def report (analyze native-c 2))
(assert (= :analysis-only (report :status)))
(assert (> (report :executor-spans) 1))
(assert (>= (report :registered-executors) (report :executor-spans)))
(assert (= (report :stats-executors) (report :registered-executors)))
(assert (= (length original) (report :source-bytes) (sum (report :bucket-bytes))))
(assert (= (report :source-bytes) (+ (report :unmeasured-bytes) (report :executor-span-bytes))))
(assert (< 0 (report :largest-executor-span-bytes) (report :executor-span-bytes)))
(def ids (array/concat @[] #@(report :bucket-executor-ids)))
(assert (= (length ids) (length (distinct ids)) (report :executor-spans)))
(assert (= 2 (length (report :bucket-bytes))))
(assert (< (max #@(report :bucket-bytes)) (report :source-bytes)))
(assert (deep= report (analyze native-c 2)))
(assert (deep= @[(length original)] ((analyze native-c 1) :bucket-bytes)))

# Equal-cost spans in reverse ID order exercise stable tie-breaking. Both
# references from 8 to 3 count as one edge, and the 8-to-8 self-edge is local.
(defn sample-span [id references]
  (string "static BenderNativeStep nx_" id "(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {\n"
          references (string/repeat " " (- 512 (length references))) "\n}\n"
          "static const BenderNativeCode nx_" id "_code = {0};\n"))
(def census (string unsupported ".census"))
(spit census (string (sample-span 8 "(void)&nx_3_code; (void)&nx_3_code; (void)&nx_8_code;")
                     (sample-span 3 "(void)nf_code_8();")))
(def edges (analyze census 2))
(assert (deep= @[@[8] @[3]] (edges :bucket-executor-ids)))
(assert (= 1 (edges :body-descriptor-edges) (edges :body-light-accessor-edges)))
(assert (= 2 (edges :body-cross-bucket-edges)))

(def unknown (analyze unsupported 4))
(assert (= 0 (unknown :executor-spans) (unknown :registered-executors)))
(assert (deep= @[(length other)] (unknown :bucket-bytes)))
(assert (nil? (partition native-c staging 2)))
(assert (nil? (partition native-c staging 1)))
(assert (nil? (partition unsupported staging 4)))
(assert (empty? (os/dir staging)))
(assert (= original (string (slurp native-c))))
(assert (= other (string (slurp unsupported))))
EOF

native_c="$root/image-native/native.c"
"$bender" "$root/check.ben" "$native_c" "$root/staging" "$root/unsupported.c"
"$bender" tools/aot-compile-partition.ben "$native_c" 2 > "$root/first.jdn"
"$bender" tools/aot-compile-partition.ben "$native_c" 2 > "$root/second.jdn"
cmp "$root/first.jdn" "$root/second.jdn"

# The fallback input is the normal generated native.c. Require real executor
# work and boundaries back into the VM. FORCE_DEOPT declines the guarded paths
# it controls; ordinary frame executors can still do native work.
"$root/image" --work-profile "$root/native.json" > "$root/native.out"
grep -Eq '"native_ops":[1-9][0-9]*' "$root/native.json"
grep -Eq '"native_boundary_exits":[1-9][0-9]*' "$root/native.json"
cmp "$root/vm.out" "$root/native.out"
BENDER_NATIVE_FORCE_DEOPT=1 BENDER_NATIVE_NO_CONTINUATION=1 "$root/image" > "$root/deopt.out"
cmp "$root/vm.out" "$root/deopt.out"

echo "WPO compile partition: deterministic byte analysis, intact fallback C and VM/native/deopt parity"
