The `peg/` functions match parsing expression grammars (PEGs). A pattern is
written as a quasiquoted form, `~(* ...)`, where `*` is a sequence, `+` an
ordered choice, `some` one or more, `(<- x)` captures the text matched by `x`,
and strings and ranges match literal text. `peg/match` returns the captures of
a whole-string match, `peg/find` gives the position of the first match,
`peg/find-all` gives every position, and `peg/replace` and `peg/replace-all`
rewrite the matches. `peg/compile` turns a pattern into a reusable matcher.

Use PEGs for tokenizing and for pulling fields out of semi-structured text,
such as log lines and dates. For a fixed string, `string/find` and
`string/replace` are simpler and faster.

Here is a worked example that parses log lines of the form
`2026-12-13 ERROR disk full` into tables:

```bender
(def log-line
  (peg/compile
    ~{:date (<- (* (repeat 4 (range "09")) "-" (repeat 2 (range "09")) "-" (repeat 2 (range "09"))))
      :level (<- (some (range "AZ")))
      :msg (<- (some 1))
      :main (* :date " " :level " " :msg)}))

(defn parse-log [line]
  (let [[date level msg] (or (peg/match log-line line) [])]
    {:date date :level level :msg msg}))

(map parse-log ["2026-12-13 ERROR disk full" "2026-12-13 INFO started"])
```
