"""Exercise the installed bridge and real V5 engine without contacting Lichess."""
from collections import Counter, defaultdict
import sys
import unittest
from unittest.mock import Mock, patch

from confirm_upgrade import confirm_upgrade
from lib import engine_wrapper, matchmaking, model
from lib.blocklist import OnlineBlocklist
from lib.config import load_config
from lib.lichess_bot import bot_to_move, setup_board
from lib.timer import Timer, msec, seconds

config = load_config(sys.argv.pop(1))


class BotCheck(unittest.TestCase):
    @patch("confirm_upgrade.requests.get")
    def test_upgrade_guard(self, get):
        with patch("builtins.input") as prompt, patch("builtins.print"):
            for profile in ({"title": "BOT"}, {"count": {"all": 1}}, {}):
                get.return_value.json.return_value = profile
                with self.assertRaises(SystemExit):
                    confirm_upgrade()
            prompt.assert_not_called()
            get.return_value.json.return_value = {"username": "AceTest", "count": {"all": 0}}
            prompt.return_value = "wrong"
            with self.assertRaises(SystemExit):
                confirm_upgrade()
            prompt.return_value = "AceTest"
            confirm_upgrade()

    def test_challenges(self):
        profile = {"username": "ACE"}
        self.assertEqual(config.challenge.concurrency, 1)
        for variant, speed, rated, expected in [
            ("standard", "blitz", False, True),
            ("standard", "rapid", False, True),
            ("standard", "blitz", True, True),
            ("standard", "rapid", True, True),
            ("standard", "bullet", True, False),
            ("chess960", "rapid", True, False),
            ("standard", "bullet", False, False),
            ("chess960", "rapid", False, False),
        ]:
            with self.subTest(variant=variant, speed=speed, rated=rated):
                challenge = model.Challenge({
                    "id": "testgame", "challenger": {"name": "Guest"}, "rated": rated,
                    "variant": {"key": variant}, "speed": speed, "color": "white",
                    "perf": {"name": speed},
                    "timeControl": {"limit": {"blitz": 180, "rapid": 600, "bullet": 60}[speed],
                                    "increment": 0},
                }, profile)
                accepted, reason = challenge.is_supported(
                    config.challenge, defaultdict(list), Counter(), OnlineBlocklist([]), profile)
                self.assertEqual(accepted, expected, reason)

    def test_rated_matchmaking(self):
        self.assertTrue(config.matchmaking.allow_matchmaking)
        self.assertFalse(config.matchmaking.allow_during_games)
        api = Mock(spec_set=["get_online_bots", "get_public_data", "challenge"])
        api.get_online_bots.return_value = [
            {"username": "Peer", "perfs": {"blitz": {"games": 100, "rating": 2500}}}
        ]
        api.get_public_data.return_value = {}
        api.challenge.return_value = {"id": "testgame"}
        profile = {"username": "ACE", "perfs": {"blitz": {"rating": 2600}}}
        matchmaker = matchmaking.Matchmaking(api, config, profile)
        matchmaker.create_challenge(*matchmaker.choose_opponent())
        api.challenge.assert_called_once_with("Peer", {
            "rated": True, "variant": "standard", "clock.limit": 180, "clock.increment": 2,
        })

    def play(self, color, moves):
        game = model.Game({
            "id": "testgame", "createdAt": 0, "variant": {"name": "Standard"},
            "white": {"name": "White"}, "black": {"name": "Black"},
            "clock": {"initial": 180000, "increment": 0},
            "state": {"moves": moves, "wtime": 3000, "btime": 3000,
                      "winc": 0, "binc": 0, "status": "started"},
        }, color, config.url, seconds(30))
        board = setup_board(game)
        self.assertTrue(bot_to_move(game, board))
        api = Mock(spec_set=["make_move"])
        with engine_wrapper.create_engine(config, game) as engine:
            self.assertEqual(engine.name(), "ACE - A Chess Engine")
            engine.play_move(board, game, api, Timer(), msec(config.move_overhead),
                             config.engine.ponder, False, seconds(0), config.engine, seconds(0))
        api.make_move.assert_called_once()
        game_id, result = api.make_move.call_args.args
        self.assertEqual(game_id, game.id)
        self.assertIn(result.move, board.legal_moves)
        self.assertGreater(result.info["depth"], 0)
        board.push(result.move)
        return board

    def test_white_replayed_opening(self):
        self.play("White", "e2e4 e7e5")

    def test_black_checkmate(self):
        self.assertTrue(self.play("Black", "f2f3 e7e5 g2g4").is_checkmate())


if __name__ == "__main__":
    unittest.main(verbosity=2)
