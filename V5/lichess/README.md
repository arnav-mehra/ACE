# ACE V5 on Lichess

This AI-assisted integration runs the native V5 release through a pinned
[lichess-bot](https://github.com/lichess-bot-devs/lichess-bot/tree/7992cf74482974c86be6873cb18326286cc77cea)
checkout. ACE uses its default Q16 network and chooses every move locally.
The bridge manages challenges, clocks, game streams and reconnects.

## Build and test

On macOS or Linux, install Git, a C++20 build toolchain with Make, and
[uv](https://docs.astral.sh/uv/). From the ACE repository root, run

```sh
V5/lichess/bot setup
```

Setup creates a Python 3.13 environment, installs CMake if needed, builds
the engine, downloads the bridge and runs offline checks. Everything it
installs stays under the ignored `V5/build/lichess/` directory or the uv cache.
Repeat setup after changing V5. Use `V5/lichess/bot check` to test an existing build
without a Lichess account.

## Connect a dedicated account

1. [Register a separate account](https://lichess.org/signup) for the bot.
   Leave it at zero games. Lichess checks the account's game history, so
   replacing a token cannot make a played account eligible.
2. While signed into that account, [create a token](https://lichess.org/account/oauth/token/create?scopes%5B%5D=bot%3Aplay&description=ACE-V5)
   with only the `bot:play` permission. Keep it in a password manager. You
   can [revoke unused tokens](https://lichess.org/account/oauth/token) on their original accounts.
3. For a new account, run `V5/lichess/bot upgrade` once. Enter the token at
   the hidden prompt, verify the displayed account and type the exact username
   to confirm. [Conversion is permanent](https://lichess.org/api#operation/botAccountUpgrade).
   The bridge starts playing immediately after conversion.
4. For an existing BOT account or any restart, run `V5/lichess/bot run`.
   This command never upgrades accounts. Both commands also accept
   `LICHESS_BOT_TOKEN` from the environment. Keep credentials out of the
   repository and command line.

Keep the host awake and the process running while accepting games. Send a
casual standard 3+2 challenge from a different account to try it. Wait for
active games to finish before stopping the process with Ctrl+C.

## Playing policy

[config.yml](config.yml) allows one standard game at a time. ACE accepts
casual and rated blitz or rapid challenges from humans and bots with
3–15 minutes per side and increments of 0–10 seconds.

After 15 idle minutes, ACE seeks rated 3+2 blitz games against online bots
within 500 points of its Lichess blitz rating. It avoids challenging bots
that declined for a day within the same session. Set `allow_matchmaking`
to `false` and restart to accept incoming challenges only.

The bridge reserves one second for overhead
and gives ACE up to ten seconds for its first move. V5 then manages its own
clock using [adaptive time management](../tuning/README.md#adaptive-time-management).
Pondering, books, cloud analysis and tablebases are off.
There are no automatic greetings. The bridge can reply to built-in chat commands.
