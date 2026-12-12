The `array/` functions work on mutable arrays (`@[...]`). They are the right
choice when a sequence grows one item at a time: `array/push` and `array/pop`
act on the end, `array/insert` and `array/remove` act anywhere, and
`array/slice` and `array/concat` build new arrays. Most of them change their
first argument in place, so keep a reference to the array you mean to change.

Compare with the Clojure-style `conj`, `mapv` and `filterv`, which return new
tuples and leave their inputs alone. Use arrays for accumulation inside a
loop, and convert with `vec` or `into` when you want an immutable result.

Here is a worked example that keeps the last few log lines in a bounded
window:

```bender
(defn remember [window line limit]
  (array/push window line)
  (when (> (length window) limit)
    (array/remove window 0))
  window)

(def window @[])
(doseq [line ["boot" "load config" "listen :8080" "ready" "serving"]]
  (remember window line 3))
(vec window)
```
