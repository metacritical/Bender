The `math/` functions wrap the C math library: trigonometry, logarithms,
powers, rounding and the constants `math/pi`, `math/e`, `math/inf` and
`math/nan`. Results are floats unless the function is integer-valued, so
`(math/sqrt 144)` prints as `12`. Compare floats with a tolerance rather than
`=`, and remember that `math/nan` is not equal to itself. `math/random`,
`math/rng` and `math/seedrandom` cover random numbers, and the `math/rng-*`
functions give repeatable sequences from a seed.

Here is a worked example that computes the distance between two points and
rounds it for a report:

```bender
(defn distance [[x1 y1] [x2 y2]]
  (math/hypot (- x2 x1) (- y2 y1)))

(defn round-to [places x]
  (let [scale (math/pow 10 places)]
    (/ (math/round (* x scale)) scale)))

(def stops [[0 0] [3 4] [6 8]])
(->> (map distance stops (drop 1 stops))
     (map |(round-to 2 $))
     (reduce + 0))
```
