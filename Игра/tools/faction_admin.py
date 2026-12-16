#!/usr/bin/env python3
"""Offline LSPD/EMS membership administration for VELTOR ROLEPLAY.

Run only while the game server is stopped. This is deliberately NOT a game command.
"""
from __future__ import annotations

import argparse
from pathlib import Path
import re
import sqlite3
import sys
import time

ROOT = Path(__file__).resolve().parents[1]
DEFAULT_DB = ROOT / "server" / "scriptfiles" / "veltor.db"
NAME_PATTERN = re.compile(r"[A-Za-z0-9_]{3,24}\Z")
FACTIONS = {1: "LSPD", 2: "EMS"}


def validate_name(name: str) -> None:
    if not NAME_PATTERN.fullmatch(name):
        raise ValueError("Ник должен содержать 3–24 символа: A-Z, 0-9, _.")


def execute_change(db_path: Path, action: str, name: str,
                   faction_id: int | None = None, rank: int | None = None) -> str:
    validate_name(name)
    if action not in ("assign", "rank", "revoke"):
        raise ValueError("Неизвестная операция.")
    if action == "assign":
        if faction_id not in FACTIONS or rank not in range(1, 6):
            raise ValueError("Укажите --faction 1|2 и --rank 1..5.")
    elif action == "rank":
        if rank not in range(1, 6):
            raise ValueError("Для смены ранга укажите --rank 1..5.")
    if db_path.is_symlink() or not db_path.is_file():
        raise ValueError("База не найдена или является символической ссылкой.")
    resolved = db_path.resolve(strict=True)
    # mode=rw prevents creation of an empty database by mistake.
    with sqlite3.connect(resolved.as_uri() + "?mode=rw", uri=True, timeout=3) as db:
        db.execute("PRAGMA busy_timeout=3000")
        db.execute("BEGIN IMMEDIATE")
        account = db.execute(
            "SELECT name FROM accounts WHERE name=? COLLATE NOCASE LIMIT 1",
            (name,),
        ).fetchone()
        if not account:
            raise ValueError("Сначала зарегистрируйте аккаунт в игре.")
        canonical_name = account[0]
        existing = db.execute(
            "SELECT faction_id,rank FROM faction_members WHERE player=? COLLATE NOCASE",
            (canonical_name,),
        ).fetchone()
        event_faction = 0
        event_rank = 0
        if action == "assign":
            db.execute(
                """INSERT INTO faction_members(player,faction_id,rank,joined_at)
                   VALUES(?,?,?,?)
                   ON CONFLICT(player) DO UPDATE SET
                   faction_id=excluded.faction_id,rank=excluded.rank""",
                (canonical_name, faction_id, rank, int(time.time())),
            )
            event_faction = faction_id
            event_rank = rank
        elif action == "rank":
            if existing is None:
                raise ValueError("Игрок не состоит в RP-фракции.")
            db.execute(
                "UPDATE faction_members SET rank=? WHERE player=? COLLATE NOCASE",
                (rank, canonical_name),
            )
            event_faction = existing[0]
            event_rank = rank
        else:
            if existing is None:
                raise ValueError("Игрок не состоит в RP-фракции.")
            db.execute(
                "DELETE FROM faction_members WHERE player=? COLLATE NOCASE",
                (canonical_name,),
            )
            event_faction = existing[0]
        db.execute(
            """INSERT INTO faction_events(actor,subject,faction_id,action,rank,occurred_at)
               VALUES('offline-owner',?,?,?,?,?)""",
            (canonical_name, event_faction, action, event_rank, int(time.time())),
        )
        db.commit()
    return canonical_name


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(
        description="Назначение сотрудников RP-фракций (только при остановленном сервере)"
    )
    parser.add_argument("action", choices=["assign", "rank", "revoke"])
    parser.add_argument("nickname", help="Зарегистрированный ник игрока")
    parser.add_argument("--faction", type=int, choices=[1, 2],
                        help="1=LSPD, 2=EMS (для assign)")
    parser.add_argument("--rank", type=int, choices=range(1, 6), metavar="1..5",
                        help="Ранг от 1 до 5 (для assign или rank)")
    parser.add_argument("--db", type=Path, default=DEFAULT_DB,
                        help="Путь к базе veltor.db")
    args = parser.parse_args(argv)
    try:
        canonical = execute_change(
            args.db, args.action, args.nickname, args.faction, args.rank
        )
    except (ValueError, OSError, sqlite3.Error) as error:
        print(f"Ошибка: {error}", file=sys.stderr)
        return 1
    print(f"Сотрудник {canonical}: операция {args.action} сохранена.")
    print("Чтобы изменения вступили в силу, запустите сервер и войдите снова.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
