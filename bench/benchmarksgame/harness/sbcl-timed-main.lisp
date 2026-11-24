;;;; AI-authored timing driver; benchmark output remains on *standard-output*.
(let ((fasl (sb-ext:posix-getenv "BENCH_FASL"))
      (arg (sb-ext:posix-getenv "BENCH_ARGUMENT")))
  (when fasl (load fasl))
  (unless (>= internal-time-units-per-second 1000000)
    (error "Internal real-time clock has less than microsecond resolution: ~D"
           internal-time-units-per-second))
  (let ((start (get-internal-real-time)))
    (if arg (funcall (find-symbol "GAME-MAIN" :cl-user) (parse-integer arg))
        (funcall (find-symbol "GAME-MAIN" :cl-user)))
    (finish-output *standard-output*)
    (format *error-output* "~&kernel_s=~,9F~%"
            (/ (- (get-internal-real-time) start)
               (float internal-time-units-per-second 1d0)))))
