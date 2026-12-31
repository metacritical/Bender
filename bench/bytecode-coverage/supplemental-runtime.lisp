;;; Compiled semantic counterparts for supplemental-runtime.ben. The shared
;;; contract is the sequence of results, not the cost or representation of a
;;; VM dispatch, lazy sequence, scratch constructor, type guard, or fiber.
;;; AI-authored by OpenAI GPT-6.2 Astra.
(defpackage :supplemental-runtime (:use :cl) (:export :run-panel))
(in-package :supplemental-runtime)

(defstruct packet fields bytes)

(defun rt-label-bytes (id)
  (check-type id number)
  (let ((label (format nil "id:~d" id)))
    (map '(vector (unsigned-byte 8)) #'char-code label)))

(defun rt-packet (id)
  (let ((tail (vector (+ id 2) (logand id 15)))
        (bytes (rt-label-bytes id)))
    (setf (aref bytes 0) (if (oddp id) 73 105))
    (make-packet :fields (concatenate 'vector (vector id) tail) :bytes bytes)))

(defun rt-packet-score (packet)
  (let ((fields (packet-fields packet))
        (bytes (packet-bytes packet)))
    (+ (* 3 (aref fields 0)) (* 5 (aref fields 1)) (aref fields 2)
       (loop for byte across bytes for j from 1 sum (* j byte)))))

(defun rt-records (n seed)
  (loop for i below n
        sum (rt-packet-score (rt-packet (logand (+ seed (* 7 i)) 4095)))))

;;; The workload only demands index zero of a lazy row. Use an actual deferred,
;;; memoized cell; it provides exactly this observable subset of a lazy sequence.
(defstruct lazy-head thunk value)

(defun rt-read-head (cell)
  (when (lazy-head-thunk cell)
    (setf (lazy-head-value cell) (funcall (lazy-head-thunk cell))
          (lazy-head-thunk cell) nil))
  (lazy-head-value cell))

(defun rt-lazy-one (x eager-p)
  (let* ((pulls 0)
         (row (if eager-p (vector x (+ x 2))
                  (make-lazy-head :thunk (lambda () (incf pulls) (+ x 3)))))
         (first (if (lazy-head-p row) (rt-read-head row) (aref row 1))))
    (+ first (if (lazy-head-p row) (rt-read-head row) (aref row 0)) (* 7 pulls))))

(defun rt-lazy-routes (n seed)
  (loop for i below n sum (rt-lazy-one (logand (+ seed (* 7 i)) 4095) (evenp i))))

(defun rt-scratch (n state)
  (let ((pair (make-array 2)))
    (dotimes (i n state)
      (setf (aref pair 0) state (aref pair 1) i)
      (setf state (logand (+ (* (aref pair 0) 17) (aref pair 1) 3) 4095)))))

;;; Both dispatch rows use the very same compiled semantic control. There is
;;; deliberately no purported Common Lisp equivalent of a Bender VM noop tick.
(defun rt-dispatch-recurrence (n state)
  (dotimes (i n state)
    (setf state (logand (+ (* state 13) i) 4095))))

;;; Model the observed request protocol, not general Bender fibers. Each pending
;;; request owns one continuation; rejection/cancellation discard it and return
;;; an error payload. Relaying a result retains a suspended child across calls.
(define-condition request-refused (error)
  ((payload :initarg :payload :reader refusal-payload)))

(defstruct (request (:constructor new-request (continuation)))
  continuation (status :new))

(defun rt-drive (request value &optional cancel-p)
  (handler-case
      (multiple-value-bind (payload continuation)
          (if cancel-p
              (error 'request-refused :payload value)
              (funcall (request-continuation request) value))
        (setf (request-continuation request) continuation
              (request-status request) (if continuation :pending :dead))
        payload)
    (request-refused (condition)
      (setf (request-continuation request) nil (request-status request) :error)
      (refusal-payload condition))))

(defun rt-worker (x)
  (when (minusp x) (error 'request-refused :payload (- x)))
  (values (+ x 5) (lambda (ack) (+ (* 3 x) ack))))

(defun rt-relay (x)
  (let* ((worker (new-request #'rt-worker))
         (progress (rt-drive worker x)))
    (when (eq :error (request-status worker))
      (error 'request-refused :payload progress))
    (values (1+ progress)
            (lambda (ack) (+ 11 (rt-drive worker ack))))))

(defun rt-exchange (kind x)
  (ecase kind
    (0 (let* ((relay (new-request #'rt-relay))
              (progress (rt-drive relay x))
              (final (rt-drive relay (+ x 2))))
         (+ progress (* 3 final) (if (eq :dead (request-status relay)) 1 0))))
    (1 (let* ((worker (new-request #'rt-worker))
              (progress (rt-drive worker x))
              (refusal (rt-drive worker (+ x 9) t)))
         (+ progress (* 3 refusal) (if (eq :error (request-status worker)) 2 0))))
    (2 (let* ((relay (new-request #'rt-relay))
              (refusal (rt-drive relay (- x))))
         (+ (* 5 refusal) (if (eq :error (request-status relay)) 3 0))))))

(defun rt-fibers (n seed)
  (loop for i below n
        sum (rt-exchange (mod i 3) (1+ (logand (+ seed (* 7 i)) 4095)))))

(defparameter *panel*
  '(("records" rt-records) ("lazy-routes" rt-lazy-routes) ("scratch" rt-scratch)
    ("dispatch-control" rt-dispatch-recurrence) ("dispatch-noop" rt-dispatch-recurrence)
    ("fibers" rt-fibers)))

(defun run-panel (&optional (mode "time") (n 1024) (seed 17))
  (check-type n (integer 1 1000000))
  (check-type seed (integer 0 4095))
  (cond
    ((string= mode "list")
     (dolist (fn '(rt-records rt-packet rt-label-bytes rt-packet-score rt-lazy-routes
                   rt-lazy-one rt-read-head rt-scratch rt-dispatch-recurrence
                   rt-fibers rt-exchange rt-worker rt-relay rt-drive))
       (disassemble fn)))
    ((member mode '("time" "replay") :test #'string=)
     (loop for (name kernel) in *panel* do
       (cond
         ((string= mode "time")
          (funcall kernel (min n 64) seed)
          (sb-ext:gc :full t)
          (let* ((start (get-internal-real-time))
                 (result (funcall kernel n seed))
                 (seconds (/ (- (get-internal-real-time) start)
                             (float internal-time-units-per-second 1d0))))
            (format t "time~c~a~c~d~c~d~c~d~c~,9f~%"
                    #\Tab name #\Tab n #\Tab seed #\Tab result #\Tab seconds)))
         (t (format t "replay~c~a~c~d~c~d~c~d~%"
                    #\Tab name #\Tab n #\Tab seed #\Tab (funcall kernel n seed))))))
    (t (error "Expected list, time, or replay; got ~s" mode))))
