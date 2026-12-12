A fiber is a coroutine: a function that can stop in the middle with `yield`,
hand a value to its caller, and continue later. `fiber/new` wraps a function
in a fiber without running it. `resume` runs the fiber until its next `yield`
or its end, and `fiber/status` tells you where it stands: `:new`, `:pending`
(yielded and waiting), `:dead` (finished) or `:error`. `fiber/can-resume?` asks
whether another `resume` makes sense.

Fibers are the mechanism under the event loop, and they are useful on their
own for generators: a producer yields one value at a time and the consumer
pulls as many as it needs.

Here is a worked example of a generator that yields the running totals of an
order, one item per resume:

```bender
(defn running-totals [prices]
  (fiber/new
    (fn []
      (reduce (fn [total price]
                (let [next (+ total price)]
                  (yield next)
                  next))
              0 prices)
      :done)))

(def totals (running-totals [250 1200 99]))
[(resume totals) (resume totals) (fiber/status totals)]
```
