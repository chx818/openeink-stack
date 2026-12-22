"""Transactional, durable display state and rendered image snapshots."""

from contextlib import contextmanager
from pathlib import Path
import json
import sqlite3


def encode(value):
    return json.dumps(value, ensure_ascii=False, sort_keys=True, allow_nan=False, separators=(",", ":"))


class Storage:
    @staticmethod
    def ensure_display(db, display_id):
        db.execute("INSERT OR IGNORE INTO display VALUES (?, ?)", (display_id, encode({
            "applied_version": 0, "applied_hash": "", "battery_pct": None, "battery_mv": None,
            "last_seen": None, "partial_count_since_full": 0, "last_full_refresh_at": None,
            "last_render_id": None, "applied_local": False,
        })))

    def __init__(self, path, displays):
        self.path = Path(path)
        self.path.parent.mkdir(parents=True, exist_ok=True)
        with self.transaction(write=True) as db:
            db.execute("CREATE TABLE IF NOT EXISTS display (id TEXT PRIMARY KEY, state TEXT NOT NULL)")
            db.execute("""CREATE TABLE IF NOT EXISTS frame (
                display_id TEXT NOT NULL, version INTEGER NOT NULL, state TEXT NOT NULL,
                image BLOB, PRIMARY KEY (display_id, version))""")
            db.execute("""CREATE TABLE IF NOT EXISTS idempotency (
                display_id TEXT NOT NULL, key TEXT NOT NULL, expires REAL NOT NULL, response TEXT NOT NULL,
                PRIMARY KEY (display_id, key))""")
            db.execute("""CREATE TABLE IF NOT EXISTS dayplan (
                site TEXT NOT NULL, day TEXT NOT NULL, body TEXT NOT NULL, PRIMARY KEY (site, day))""")
            db.execute("""CREATE TABLE IF NOT EXISTS weather (
                site TEXT PRIMARY KEY, body TEXT NOT NULL)""")
            db.execute("""CREATE TABLE IF NOT EXISTS muse_weather (
                site TEXT NOT NULL, day TEXT NOT NULL, body TEXT NOT NULL,
                PRIMARY KEY (site, day))""")
            db.execute("""CREATE TABLE IF NOT EXISTS gateway_display (
                id TEXT PRIMARY KEY, body TEXT NOT NULL)""")
            db.execute("""CREATE TABLE IF NOT EXISTS gateway_health (
                gateway TEXT PRIMARY KEY, seen REAL NOT NULL, body TEXT NOT NULL)""")
            db.execute("""CREATE TABLE IF NOT EXISTS gateway_wake (
                gateway TEXT PRIMARY KEY, until REAL NOT NULL)""")
            db.execute("""CREATE TABLE IF NOT EXISTS shared_layout (
                seq INTEGER PRIMARY KEY, id TEXT NOT NULL, revision INTEGER NOT NULL,
                width INTEGER NOT NULL, author TEXT NOT NULL, body TEXT NOT NULL,
                sha TEXT NOT NULL, UNIQUE(id,revision))""")
            db.execute("CREATE TABLE IF NOT EXISTS template_definition (id TEXT PRIMARY KEY, body TEXT NOT NULL)")
            db.execute("CREATE TABLE IF NOT EXISTS display_template (id TEXT PRIMARY KEY, body TEXT NOT NULL)")
            db.execute("CREATE TABLE IF NOT EXISTS clock_state (id TEXT PRIMARY KEY, body TEXT NOT NULL)")
            db.execute("""CREATE TABLE IF NOT EXISTS weather_gateway (
                gateway TEXT PRIMARY KEY, seen INTEGER NOT NULL, report TEXT NOT NULL,
                revision INTEGER NOT NULL, settings TEXT)""")
            db.execute("""CREATE TABLE IF NOT EXISTS weather_control (
                gateway TEXT PRIMARY KEY, version INTEGER NOT NULL DEFAULT 0,
                plan TEXT, ticket INTEGER NOT NULL DEFAULT 0)""")
            db.execute("CREATE TABLE IF NOT EXISTS field_group (id TEXT PRIMARY KEY)")
            db.execute("""CREATE TABLE IF NOT EXISTS text_field (
                id TEXT PRIMARY KEY, purpose TEXT NOT NULL, group_id TEXT, max_chars INTEGER NOT NULL,
                value TEXT NOT NULL, version INTEGER NOT NULL, writable INTEGER NOT NULL)""")
            db.execute("""CREATE TABLE IF NOT EXISTS field_overlay (
                id TEXT PRIMARY KEY, value TEXT NOT NULL, expires INTEGER NOT NULL)""")
            db.execute("""CREATE TABLE IF NOT EXISTS local_snapshot (
                gateway TEXT, display TEXT, width INTEGER NOT NULL, generation INTEGER NOT NULL,
                crc INTEGER NOT NULL, confirmed INTEGER NOT NULL, pixels BLOB NOT NULL,
                PRIMARY KEY(gateway, display))""")
            db.execute("""CREATE TABLE IF NOT EXISTS field_target (
                gateway TEXT, display TEXT, width INTEGER, slots TEXT NOT NULL,
                pending INTEGER NOT NULL, confirmed INTEGER, PRIMARY KEY(gateway,display))""")
            for display_id in displays:
                self.ensure_display(db, display_id)

    @staticmethod
    def gateway_displays(db):
        return {ident: json.loads(body) for ident, body in db.execute("SELECT id, body FROM gateway_display")}

    @contextmanager
    def transaction(self, *, write=False):
        db = sqlite3.connect(self.path, timeout=10, isolation_level=None)
        try:
            db.execute("PRAGMA journal_mode=WAL")
            db.execute("BEGIN IMMEDIATE" if write else "BEGIN")
            yield db
            db.commit()
        except BaseException:
            db.rollback()
            raise
        finally:
            db.close()

    @staticmethod
    def display(db, display_id):
        return json.loads(db.execute("SELECT state FROM display WHERE id=?", (display_id,)).fetchone()[0])

    @staticmethod
    def latest(db, display_id, *, image=False):
        cols = "state, image" if image else "state"
        row = db.execute(f"SELECT {cols} FROM frame WHERE display_id=? ORDER BY version DESC LIMIT 1",
                         (display_id,)).fetchone()
        if image:
            return (json.loads(row[0]), row[1]) if row else (None, None)
        return json.loads(row[0]) if row else None

    @staticmethod
    def frame(db, display_id, version):
        row = db.execute("SELECT state FROM frame WHERE display_id=? AND version=?", (display_id, version)).fetchone()
        return json.loads(row[0]) if row else None

    @staticmethod
    def plan(db, site, day):
        row = db.execute("SELECT body FROM dayplan WHERE site=? AND day=?", (site, day)).fetchone()
        return json.loads(row[0]) if row else None

    @staticmethod
    def weather(db, site):
        row = db.execute("SELECT body FROM weather WHERE site=?", (site,)).fetchone()
        return json.loads(row[0]) if row else {}

    @staticmethod
    def muse_weather(db, site, day):
        row = db.execute("SELECT body FROM muse_weather WHERE site=? AND day=?", (site, day)).fetchone()
        return json.loads(row[0]) if row else {}
