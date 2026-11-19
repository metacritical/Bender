;;; AI-authored same-process code-identity witness; output to separate file.
(with-open-file (s (sb-ext:posix-getenv "MANDEL_DISASSEMBLY") :direction :output :if-exists :supersede :if-does-not-exist :create)
  (let ((*standard-output* s)) (disassemble 'game-main)))
(game-main 1600)
