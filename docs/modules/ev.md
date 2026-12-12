The `ev/` functions are the event loop: tasks that run concurrently and
cooperate through channels. `ev/go` starts a task, `ev/sleep` pauses the
current task while the others keep running, and `ev/chan` makes a bounded
channel. `ev/give` sends a value and `ev/take` receives one, waiting when the
channel is empty or full. `ev/try-take` and `ev/try-give` never wait. Locks
(`ev/lock`, `ev/with-lock`) and deadlines (`ev/with-deadline`) cover the
remaining cases.

Tasks do not run in parallel by default; they switch when they wait. A task
that never waits holds the loop, so keep long computations short or move them
to a thread with `ev/thread`.

Here is a worked example of a small fan-out: three workers fetch their share
and send the results to one channel, and the collector reads them in arrival
order:

```bender
(defn fetch-size [url]
  (ev/sleep 0.01)
  (length url))

(def results (ev/chan 3))
(each url ["/users" "/orders" "/stock"]
  (ev/go (fn [] (ev/give results [url (fetch-size url)]))))

(sort-by first [(ev/take results) (ev/take results) (ev/take results)])
```
