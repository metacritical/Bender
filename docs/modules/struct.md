The `struct/` functions work on structs (`{:k v}`), Bender's immutable maps. A
struct never changes after it is built, so it is safe to share between
functions and fibers. Like tables, a struct can have a prototype, which
`struct/with-proto` attaches and `struct/getproto` reads back. The Clojure-style
`assoc` and `dissoc` return new structs, so a struct is the usual choice for
configuration and for values that describe one thing, such as a user or an
order line.

Use `struct/to-table` when you need a mutable copy of a struct.

Here is a worked example that derives production settings from defaults.
Because structs are immutable, each step returns a new value and `defaults`
stays as it was:

```bender
(def defaults {:port 80 :debug false :retries 3})

(def production (assoc defaults :port 443 :debug nil))
(def tuned (assoc production :retries 5))

[(get defaults :port) (get tuned :port) (get tuned :debug) (get tuned :retries)]
```
