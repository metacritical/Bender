The `table/` functions work on mutable tables (`@{...}`), which are Bender's
general-purpose maps. A table can have a prototype: a second table that answers
lookups the table itself does not have. `table/setproto` attaches one,
`table/getproto` reads it back, and `table/rawget` looks only at the table
itself, skipping the prototype.

Tables are mutable. `put`, `update` and `update-in` change them in place, while
the Clojure-style `assoc`, `adjust` and `adjust-in` return a new table and
leave the original alone. Use the mutating forms for counters and caches; use
the others when the same table is shared.

Here is a worked example that counts events per user in a table, then reads
the totals back:

```bender
(defn tally [counts event]
  (put counts (event :user) (inc (get counts (event :user) 0)))
  counts)

(def counts @{})
(doseq [event [{:user "ada" :kind :login}
               {:user "bob" :kind :login}
               {:user "ada" :kind :purchase}]]
  (tally counts event))
(select-keys counts ["ada"])
```
