"""Exercise the command loop through the same pipes a GUI uses."""

import queue
import subprocess
import sys
import threading
import time
import unittest

ENGINE = sys.argv.pop(1)


class UciTest(unittest.TestCase):
    def setUp(self):
        self.engine = subprocess.Popen(
            [ENGINE], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True
        )
        self.addCleanup(self.shutdown)
        self.output = queue.Queue()
        threading.Thread(target=self.read_lines, daemon=True).start()
        self.send("isready")
        self.until("readyok")

    def read_lines(self):
        for line in self.engine.stdout:
            self.output.put(line.strip())

    def shutdown(self):
        if self.engine.poll() is None:
            self.send("quit")
            try:
                self.engine.wait(timeout=2)
            except subprocess.TimeoutExpired:
                self.engine.kill()
                self.engine.wait()
                self.fail("engine did not quit")
        self.engine.stdin.close()
        self.engine.stdout.close()
        self.assertEqual(self.engine.returncode, 0)

    def send(self, command):
        print(command, file=self.engine.stdin, flush=True)

    def until(self, prefix, timeout=3):
        deadline = time.monotonic() + timeout
        lines = []
        while True:
            try:
                line = self.output.get(timeout=max(0, deadline - time.monotonic()))
            except queue.Empty:
                self.fail(f"waiting for {prefix}, received {lines}")
            lines.append(line)
            if line.startswith(prefix):
                return lines

    def test_go_preserves_position(self):
        self.send("position startpos moves e2e4")
        self.send("go depth 2")
        first = self.until("bestmove ")[-1]
        self.send("go depth 2")
        self.assertEqual(self.until("bestmove ")[-1], first)

    def test_fixed_time(self):
        self.send("position startpos")
        self.send("go movetime 30 depth 12")
        self.assertNotEqual(self.until("bestmove ", timeout=1)[-1], "bestmove 0000")

    def test_zero_time_returns_legal_fallback(self):
        self.send("position fen k7/8/q4Q2/8/K7/8/8/1r6 w - - 0 1")
        self.send("go movetime 0")
        self.assertEqual(self.until("bestmove "), ["bestmove f6a6"])

    def test_clock_caps_large_increment(self):
        self.send("position startpos moves e2e4")
        self.send("go depth 12 wtime 900000 btime 40 binc 60000 movestogo 1")
        self.assertNotEqual(self.until("bestmove ", timeout=1)[-1], "bestmove 0000")


if __name__ == "__main__":
    unittest.main()
