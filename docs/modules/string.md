The `string/` functions work on byte strings. Strings are immutable: every
function returns a new string, and the input is never changed. Splitting,
trimming and replacing are the everyday tools; `string/format` builds padded
report lines; `string/has-prefix?` and `string/has-suffix?` test the start and
end of a value. Bender strings are bytes, so `length` counts bytes, and the
`ascii-` functions only change ASCII letters. For mutable text, see the
buffer module.

Here is a worked example that parses a CSV line and formats a report row:

```bender
(defn parse-row [line]
  (let [[name age city] (string/split "," (string/trim line))]
    {:name name :age (scan-number age) :city city}))

(defn report-line [{:name name :age age :city city}]
  (string/format "%-8s %3d  %s" (string/ascii-upper name) age city))

(string/join
  (->> ["ada,36,london" "grace,85,new york  "]
       (map parse-row)
       (map report-line))
  "\n")
```
