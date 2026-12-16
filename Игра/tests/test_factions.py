#!/usr/bin/env python3
"""Faction memberships, offline provisioning, permissions and sqlite persistence.

No actual GTA player clients are simulated here; only database contracts and
the presence of server-side safeguards are covered.
"""
from __future__ import annotations

import importlib.util
from pathlib import Path
import sqlite3
import tempfile

ROOT = Path(__file__).resolve().parents[1]
source = (ROOT / "include" / "veltor_factions.inc").read_text(encoding="utf-8")
gamemode = (ROOT / "gamemodes" / "veltor.pwn").read_text(encoding="utf-8")
module_file = ROOT / "tools" / "faction_admin.py"
spec = importlib.util.spec_from_file_location("veltor_faction_admin", module_file)
assert spec is not None and spec.loader is not None
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)

for required in (
    "CREATE TABLE IF NOT EXISTS factions",
    "CREATE TABLE IF NOT EXISTS faction_members",
    "CREATE TABLE IF NOT EXISTS faction_events",
    "INSERT OR IGNORE INTO factions(id,name) VALUES(1,'LSPD')",
    "INSERT OR IGNORE INTO factions(id,name) VALUES(2,'EMS')",
    "CHECK(rank BETWEEN 1 AND 5)",
    "player TEXT PRIMARY KEY COLLATE NOCASE",
    "gFactionDuty[playerid]", "FactionAtHQ(playerid,factionid)",
    "FactionAtGarage(playerid,factionid)", "FactionCarCount(factionid)",
    "FACTION_MAX_CARS", "FACTION_CAR_COOLDOWN",
    "FactionVehicleOwner(vehicleid)",
    "RemovePlayerFromVehicle(playerid)",
    "gFaction[playerid]!=gFaction[owner]",
    "IsMuted(playerid)", "gLastChat[playerid]",
    "FactionReturnVehicle(playerid)",
):
    assert required in source, f"Missing faction protection: {required}"
assert '#include "veltor_factions.inc"' in gamemode
assert "if (HandleFactionCommand(playerid, cmdtext)) return 1;" in gamemode
assert "FactionCheckVehicleEntry(playerid,newstate)" in gamemode
assert "FactionVehicleDeath(vehicleid)" in gamemode
assert "FactionReturnVehicle(playerid);" in gamemode
assert "FactionLoadMember(playerid)" in gamemode
assert "FactionInitDB()" in gamemode
assert "/fsetrank" not in source and "/fjoin" not in source

with tempfile.TemporaryDirectory() as directory:
    dbfile = Path(directory) / "server.sqlite3"
    with sqlite3.connect(dbfile) as db:
        db.execute("CREATE TABLE accounts(name TEXT PRIMARY KEY COLLATE NOCASE)")
        for username in ("Officer_One", "Medic_Two", "Civilian_Three"):
            db.execute("INSERT INTO accounts(name) VALUES(?)", (username,))
        db.execute(
            "CREATE TABLE factions (id INTEGER PRIMARY KEY CHECK(id IN (1,2)), "
            "name TEXT NOT NULL UNIQUE)"
        )
        db.execute(
            "CREATE TABLE faction_members (player TEXT PRIMARY KEY COLLATE NOCASE, "
            "faction_id INTEGER NOT NULL CHECK(faction_id IN (1,2)), "
            "rank INTEGER NOT NULL CHECK(rank BETWEEN 1 AND 5), "
            "joined_at INTEGER NOT NULL)"
        )
        db.execute(
            "CREATE TABLE faction_events (id INTEGER PRIMARY KEY AUTOINCREMENT, "
            "actor TEXT NOT NULL, subject TEXT NOT NULL, faction_id INTEGER NOT NULL, "
            "action TEXT NOT NULL, rank INTEGER NOT NULL, occurred_at INTEGER NOT NULL)"
        )
        db.execute("INSERT OR IGNORE INTO factions VALUES(1,'LSPD')")
        db.execute("INSERT OR IGNORE INTO factions VALUES(2,'EMS')")
        db.execute("INSERT OR IGNORE INTO factions VALUES(1,'LSPD')")
        assert db.execute("SELECT COUNT(*) FROM factions").fetchone() == (2,)
        db.commit()

    assert module.execute_change(dbfile, "assign", "officer_one", 1, 5) == "Officer_One"
    assert module.execute_change(dbfile, "assign", "Medic_Two", 2, 2) == "Medic_Two"
    assert module.execute_change(dbfile, "rank", "OFFICER_ONE", rank=4) == "Officer_One"
    assert module.execute_change(dbfile, "revoke", "Medic_Two") == "Medic_Two"
    with sqlite3.connect(dbfile) as db:
        assert db.execute(
            "SELECT faction_id,rank FROM faction_members WHERE player='officer_one'"
        ).fetchone() == (1, 4)
        assert db.execute(
            "SELECT COUNT(*) FROM faction_members WHERE player='Medic_Two'"
        ).fetchone() == (0,)
        assert db.execute("SELECT action FROM faction_events ORDER BY id").fetchall() == [
            ("assign",), ("assign",), ("rank",), ("revoke",)
        ]

    # Every invalid request must fail without changing membership or writing audit.
    for action, nickname, faction, rank in (
        ("assign", "Nonexistent", 1, 1),
        ("assign", "Civilian_Three", 99, 1),
        ("assign", "Civilian_Three", 1, 6),
        ("rank", "Civilian_Three", None, 1),
        ("revoke", "Civilian_Three", None, None),
        ("assign", "' OR 1=1--", 1, 1),
        ("assign", "Civilian Three", 1, 1),
    ):
        try:
            module.execute_change(dbfile, action, nickname, faction, rank)
        except ValueError:
            pass
        else:
            raise AssertionError(f"Invalid change succeeded: {action}, {nickname}")
    with sqlite3.connect(dbfile) as db:
        assert db.execute("SELECT COUNT(*) FROM faction_events").fetchone() == (4,)
        assert db.execute("SELECT COUNT(*) FROM faction_members").fetchone() == (1,)

    # If audit insert fails, the membership change must not commit.
    with sqlite3.connect(dbfile) as db:
        db.execute("DROP TABLE faction_events")
    try:
        module.execute_change(dbfile, "assign", "Civilian_Three", 2, 1)
    except sqlite3.Error:
        pass
    else:
        raise AssertionError("Missing audit table did not block assignment")
    with sqlite3.connect(dbfile) as db:
        assert db.execute(
            "SELECT COUNT(*) FROM faction_members WHERE player='Civilian_Three'"
        ).fetchone() == (0,)
        assert db.execute("PRAGMA integrity_check").fetchone() == ("ok",)

print("PASS: faction ranks, membership and two fixed faction rows persist")
print("PASS: offline CLI rejects invalid and nonexistent accounts")
print("PASS: faction assignments and audit records commit atomically")
print("PASS: faction duties, vehicle permission checks and caps are present")
print("PASS: organization/administrative privileges are not inherited")
