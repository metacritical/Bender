"""Exercise the real CLI with a POSIX PTY and subprocess pipes.
AI-authored by OpenAI GPT-6.3 Astra.
"""
import fcntl
import os
import pty
import re
import select
import struct
import subprocess
import sys
import tempfile
import termios
import time


def terminal(env, options=(), redirect=False):
    master, slave = pty.openpty()
    fcntl.ioctl(slave, termios.TIOCSWINSZ, struct.pack("HHHH", 24, 42, 0, 0))
    command = [sys.argv[1], "-q", *options, "-e",
               '(print "ready") (print "read:" (getline "edit>" @"" (curenv)))']
    try:
        with subprocess.Popen(command, stdin=slave, stdout=subprocess.PIPE if redirect else slave,
                              stderr=slave, env=env) as child:
            try:
                if redirect:
                    os.write(master, b"123\n")
                    data = child.communicate(timeout=10)[0]
                    assert b"read:123" in data and b"\x1b" not in data, data
                    assert child.returncode == 0
                    return data
                data = b""
                limit = time.monotonic() + 10
                sent = False
                while child.poll() is None or select.select([master], [], [], 0)[0]:
                    if time.monotonic() >= limit:
                        raise AssertionError(data[-300:])
                    if select.select([master], [], [], 0.1)[0]:
                        data += os.read(master, 65536)
                    if not sent and (b"edit>" in data or (env["TERM"] == "dumb" and b"ready" in data)):
                        # Exceed the viewport, edit the comment and verify the raw returned line.
                        os.write(master, b'(def x [:a -1.25 true "a\\"#b" `hi` #_ 42 #@xs]) # abcdefg' +
                                 (b"\x7fh" if env["TERM"] != "dumb" else b"") + b"\r")
                        sent = True
                assert child.returncode == 0 and b'read:(def x [:a -1.25 true "a\\"#b" `hi` #_ 42 #@xs]) # abcdef' in data, data[-350:]
                if env["TERM"] != "dumb":
                    assert b"abcdefh\r\n" in data, data[-250:]
                return data
            finally:
                if child.poll() is None:
                    child.kill()
    finally:
        os.close(slave)
        os.close(master)


with tempfile.TemporaryDirectory() as tmp:
    env = dict(os.environ, TERM="xterm-256color", BENDER_HISTFILE=tmp + "/history",
               BENDER_NO_PROFILE="1")
    env.pop("NO_COLOR", None)
    rendered = terminal(env)
    for color, token in [(35, b"def"), (36, b":a"), (33, b"-1.25"), (33, b"true"),
                         (32, b'"a\\"#b"'), (32, b"`hi`"), (34, b"#_"), (33, b"42"),
                         (34, b"#@"), (90, b"# abcdefh")]:
        assert b"\x1b[%dm%s\x1b[0m" % (color, token) in rendered, token
    for overrides, args in [({"NO_COLOR": "1"}, []), ({}, ["-n"]), ({"TERM": "dumb"}, [])]:
        assert not re.search(rb"\x1b\[\d+m", terminal({**env, **overrides}, args))
    terminal(env, redirect=True)
    for opts in [[], ["-N"]]:
        p = subprocess.run([sys.argv[1], "-q", *opts, "-r"], input=b"(+ 39 3)\n",
                           capture_output=True, env=env, timeout=10, check=True)
        assert b"42" in p.stdout + p.stderr and b"\x1b" not in p.stdout + p.stderr, p
    print("PASS interactive syntax, editing, clipping, plain terminals and redirected streams")
