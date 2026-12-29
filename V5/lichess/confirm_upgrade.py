"""Guard lichess-bot's irreversible -u flag. Normal starts never use this flag."""
import os

import requests


def confirm_upgrade() -> None:
    response = requests.get(
        "https://lichess.org/api/account",
        headers={"Authorization": "Bearer " + os.environ["LICHESS_BOT_TOKEN"]},
        timeout=15,
    )
    response.raise_for_status()
    account = response.json()
    if account.get("title") == "BOT":
        raise SystemExit("Already a bot. Use 'bot run'.")
    if account.get("count", {}).get("all") != 0:
        raise SystemExit("Upgrade requires a dedicated account with zero games.")
    name = account["username"]
    print(f"Upgrading {name} permanently disables human play on this account.")
    if input("Type the exact bot username to convert it and start playing: ") != name:
        raise SystemExit("Cancelled. No changes made.")


if __name__ == "__main__":
    confirm_upgrade()
