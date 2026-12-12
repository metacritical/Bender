The `buffer/` functions work on mutable byte buffers (`@"..."`). A buffer is
the right tool for building text piece by piece: `buffer/push-string` and
`buffer/push-byte` append to the end, `buffer/popn` drops bytes from the end,
and `buffer/slice` copies a range out. Buffers grow as needed, so you never
size them by hand, though `buffer/new` takes an initial capacity as a hint.

Build a buffer when you would otherwise join many small strings, then call
`string` on it once at the end. Buffers are mutable, so do not share one
between parts of a program unless that is what you want.

Here is a worked example that writes a CSV report into one buffer:

```bender
(defn csv-row [buf fields]
  (buffer/push-string buf (string/join fields ","))
  (buffer/push-string buf "\n")
  buf)

(def report @"")
(csv-row report ["name" "score"])
(doseq [[name score] [["ada" 91] ["grace" 88]]]
  (csv-row report [name (string score)]))
(string report)
```
