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

    def test_engine_name(self):
        self.send("uci")
        self.assertIn("id name ACE - A Chess Engine", self.until("uciok"))

    def test_go_preserves_position(self):
        self.send("position startpos moves e2e4")
        self.send("go depth 2")
        first = self.until("bestmove ")[-1]
        self.send("go depth 2")
        self.assertEqual(self.until("bestmove ")[-1], first)

    def test_stop_does_not_repeat_a_completed_move(self):
        self.send("go depth 1")
        self.until("bestmove ")
        self.send("stop")
        self.send("isready")
        self.assertEqual(self.until("readyok"), ["readyok"])

    def test_ready_and_stop_during_search(self):
        self.send("go infinite")
        self.until("info depth 2 ")
        self.send("isready")
        lines = self.until("readyok", timeout=1)
        self.assertFalse(any(line.startswith("bestmove") for line in lines))
        self.send("stop")
        self.assertNotEqual(self.until("bestmove ", timeout=1)[-1], "bestmove 0000")
        self.send("go depth 2")
        lines = self.until("bestmove ")
        self.assertTrue(any(line.startswith("info depth 2 ") for line in lines))

    def test_infinite_waits_after_mate(self):
        self.send("position fen 7k/8/Q5K1/8/8/8/8/8 w - - 0 1")
        self.send("go infinite")
        self.until("info depth 1 score mate 1")
        self.send("isready")
        self.assertEqual(self.until("readyok"), ["readyok"])
        self.send("stop")
        self.assertIn(self.until("bestmove ")[-1], ("bestmove a6a8", "bestmove a6c8"))

    def test_stop_before_depth_one(self):
        self.send("position fen k7/8/q4Q2/8/K7/8/8/1r6 w - - 0 1")
        self.send("go infinite")
        self.send("stop")
        self.assertEqual(self.until("bestmove ", timeout=1)[-1], "bestmove f6a6")

    def test_mate_limit(self):
        self.send("go mate 2 depth 5")
        lines = self.until("bestmove ")
        self.assertEqual([line.split()[2] for line in lines[:-1]], ["1", "2", "3"])
        self.send("position fen 7k/8/5K2/8/8/8/8/3Q4 w - - 0 1")
        self.send("go mate 2")
        self.assertIn("score mate 2", self.until("bestmove ")[-2])

    def test_node_limit(self):
        self.send("go depth 5 nodes 60")
        lines = self.until("bestmove ")
        self.assertEqual([line.split()[2] for line in lines[:-2]], ["1"])
        self.assertEqual(lines[-2], "info nodes 60")
        self.assertEqual(lines[-1].split()[1], lines[0].split()[-1])

    def test_node_count_restarts_and_includes_quiescence(self):
        self.send("go nodes 1")
        self.assertEqual(self.until("bestmove ")[-2], "info nodes 1")
        self.send("go depth 1 nodes 50000")
        nodes = int(self.until("bestmove ")[-2].split()[2])
        self.assertGreater(nodes, 21)
        self.assertLess(nodes, 50000)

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


    def test_only_mate_after_quiet_king_move(self):
        self.send("position fen 1Q6/8/8/1b6/3K4/8/8/1k6 w - - 0 1")
        self.send("go depth 5")
        self.until("bestmove ")
        self.send("go mate 3")
        lines = self.until("bestmove ")
        self.assertEqual(lines[-1], "bestmove d4c3")
        self.assertIn("score mate 3", lines[-2])

    def test_searchmoves(self):
        for command in ("depth 2 searchmoves e2e4", "searchmoves e2e4 movetime 0",
                        "searchmoves e2e5 e2e4 depth 1"):
            self.send("go " + command)
            self.assertEqual(self.until("bestmove ")[-1], "bestmove e2e4")
        self.send("go searchmoves e2e5 depth 2")
        self.assertEqual(self.until("bestmove ")[-1], "bestmove 0000")
        self.send("position fen 7k/8/8/8/8/8/8/KB6 w - - 0 1")
        self.send("go depth 1 searchmoves b1a2")
        self.assertEqual(self.until("bestmove ")[-1], "bestmove b1a2")

    def test_invalid_move_rolls_back_position(self):
        self.send("position startpos moves f2f3 e7e5 g2g4 d8h4")
        self.send("position startpos moves e2e4 e7e4")
        self.until("info string invalid move")
        self.send("go depth 1")
        self.assertEqual(self.until("bestmove ")[-1], "bestmove 0000")

    def test_command_boundaries(self):
        for command in ("position", "print", "position startpos unknownmoves e2e4"):
            self.send(command)
            self.send("isready")
            lines = self.until("readyok")
            if command != "print":
                self.assertIn("info string invalid position", lines)
        self.send("position startpos moves e2e4")
        self.send("print turn")
        self.send("isready")
        self.assertEqual(self.until("readyok"), ["0", "readyok"])

    def test_debug_output_preserves_decimal_scores(self):
        self.send("position startpos moves e2e4")
        self.send("go depth 2")
        reference = self.until("bestmove ")[-2]
        self.send("print ctx")
        self.send("go depth 2")
        self.assertEqual(self.until("bestmove ")[-2], reference)

    def test_bad_limits(self):
        self.send("go depth 6 btime 100000000000 wtime 0")
        self.assertEqual(len(self.until("bestmove ")), 1)
        for invalid in ("nodes -1", "wtime -5", "movetime 2x", "depth", "depth 9999999999999"):
            self.send("go " + invalid)
            lines = self.until("bestmove ")
            self.assertTrue(lines[0].startswith("info string invalid go limit"))
            self.assertEqual(lines[-1], "bestmove 0000")

if __name__ == "__main__":
    unittest.main()
