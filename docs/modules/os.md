The `os/` functions reach the operating system: the clock, the environment,
the file system, processes and the terminal. The examples in this reference
stay on the safe side, showing `os/time`, `os/clock`, `os/date`, `os/getenv`
and `os/arch`. Those are read-only and do not depend on the machine's files.
`os/time` returns seconds since the Unix epoch, and `os/clock` measures CPU
time, which is the right choice for timing a computation. `os/date` turns a
time into a table of fields, and `os/strftime` formats one.

Functions that create files, run commands or change the environment
(`os/execute`, `os/spawn`, `os/mkdir`, `os/setenv`) have side effects. Read
their docstrings before using them.

Here is a worked example that times a computation and formats the result as a
log line. It reports the CPU time, so the number differs from run to run:

```bender
(defn timed [label f]
  (let [start (os/clock)
        result (f)
        elapsed (- (os/clock) start)]
    {:label label :result result :seconds (math/floor (* elapsed 1000))}))

(timed "sum squares"
       (fn [] (reduce + 0 (map |(* $ $) (range 10000)))))
```
