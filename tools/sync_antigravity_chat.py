#!/usr/bin/env python3
"""
Antigravity Chat & Repo Sync Tool (Mac M1 <-> Windows over Tailscale)
---------------------------------------------------------------------
Pure Python 3.9+ standard library. Zero third-party dependencies.
Zero hardcoded secrets (pairing token is generated per machine in
~/.cache/agy-chat-sync/config.json).

Features:
- Transactionally consistent SQLite WAL snapshots via sqlite3.backup().
- Refuses to overwrite local DBs while Antigravity is running (HTTP 409).
- Delta sync for brain/<cid>/ using SHA-256 manifests (fast 1-2s updates).
- Safe single-row upsert into conversation_summaries.db preserving all
  other conversations on each machine.
- Automatic OS path translation for app_data_dir and workspace_uris.
- Rotating backups in ~/.cache/agy-chat-sync/backups/ before any overwrite.
- Automatic best-effort `git pull --ff-only` after applying a sync.
- Built-in end-to-end automated verification: `--selftest`.
"""

import argparse
import base64
import hashlib
import hmac
import http.server
import io
import json
import os
import pathlib
import platform
import re
import secrets
import shutil
import socket
import sqlite3
import subprocess
import sys
import tarfile
import tempfile
import threading
import time
import urllib.error
import urllib.parse
import urllib.request
from typing import Any, Dict, List, Optional, Tuple

DEFAULT_CID = "3d942aa8-f911-44dc-97f8-0565f55bcf0c"
DEFAULT_PORT = 8766
SYNC_HEADER = "X-Sync-Token"
CONFIG_DIR = pathlib.Path.home() / ".cache" / "agy-chat-sync"
CONFIG_PATH = CONFIG_DIR / "config.json"
BACKUP_DIR = CONFIG_DIR / "backups"
DEFAULT_AGY_DIR = pathlib.Path.home() / ".gemini" / "antigravity"
DEFAULT_REPO_DIR = pathlib.Path(__file__).resolve().parent.parent

KNOWN_REPO_URIS = (
    "file:///D:/2026/gemini/fruity-wavetable-suite",
    "file:///d:/2026/gemini/fruity-wavetable-suite",
    "file:///Users/kels/fruity-wavetable-suite",
)

IGNORED_BRAIN_NAMES = {".DS_Store", "Thumbs.db", "desktop.ini"}
IGNORED_BRAIN_SUFFIXES = (".tmp", ".lock")
MAX_BACKUPS = 5


def is_windows() -> bool:
    return sys.platform.startswith("win")


def is_macos() -> bool:
    return sys.platform == "darwin"


def sha256_file(path: pathlib.Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        while True:
            chunk = f.read(65536)
            if not chunk:
                break
            h.update(chunk)
    return h.hexdigest()


def load_config() -> Dict[str, Any]:
    if CONFIG_PATH.is_file():
        try:
            data = json.loads(CONFIG_PATH.read_text(encoding="utf-8"))
            if isinstance(data, dict):
                return data
        except Exception:
            pass
    return {}


def save_config(cfg: Dict[str, Any]) -> None:
    CONFIG_DIR.mkdir(parents=True, exist_ok=True)
    CONFIG_PATH.write_text(json.dumps(cfg, indent=2, sort_keys=True), encoding="utf-8")
    if not is_windows():
        try:
            os.chmod(CONFIG_PATH, 0o600)
        except OSError:
            pass


def ensure_local_token(cfg: Dict[str, Any]) -> str:
    tok = str(cfg.get("token", "")).strip()
    if len(tok) < 8:
        tok = secrets.token_hex(8)
        cfg["token"] = tok
        save_config(cfg)
    return tok


def find_tailscale_bin() -> Optional[str]:
    candidates: List[str] = []
    if is_macos():
        candidates.append("/Applications/Tailscale.app/Contents/MacOS/Tailscale")
    elif is_windows():
        candidates.append(r"C:\Program Files\Tailscale\tailscale.exe")
        candidates.append(r"C:\Program Files (x86)\Tailscale\tailscale.exe")
    w = shutil.which("tailscale")
    if w:
        candidates.append(w)
    for c in candidates:
        if c and pathlib.Path(c).is_file():
            return c
    return None


def detect_tailscale_ip() -> Optional[str]:
    ts_bin = find_tailscale_bin()
    if ts_bin:
        try:
            out = subprocess.check_output(
                [ts_bin, "ip", "-4"], stderr=subprocess.DEVNULL, timeout=5
            ).decode("utf-8", errors="ignore")
            for line in out.splitlines():
                ip = line.strip()
                if ip.startswith("100."):
                    return ip
        except Exception:
            pass

    # Fallback: parse network interface output
    try:
        if is_windows():
            out = subprocess.check_output(
                ["ipconfig"], stderr=subprocess.DEVNULL, timeout=5
            ).decode("utf-8", errors="ignore")
        else:
            out = subprocess.check_output(
                ["ifconfig"], stderr=subprocess.DEVNULL, timeout=5
            ).decode("utf-8", errors="ignore")
        m = re.search(r"\b(100\.(?:\d{1,3}\.){2}\d{1,3})\b", out)
        if m:
            return m.group(1)
    except Exception:
        pass
    return None


def detect_tailscale_peers() -> List[Dict[str, str]]:
    ts_bin = find_tailscale_bin()
    if not ts_bin:
        return []
    try:
        out = subprocess.check_output(
            [ts_bin, "status", "--json"], stderr=subprocess.DEVNULL, timeout=5
        ).decode("utf-8", errors="ignore")
        data = json.loads(out)
        peers = data.get("Peer", {}) or {}
        result: List[Dict[str, str]] = []
        for info in peers.values():
            ips = info.get("TailscaleIPs") or []
            v4 = next((ip for ip in ips if isinstance(ip, str) and ip.startswith("100.")), None)
            if v4:
                name = str(info.get("HostName") or info.get("DNSName") or v4)
                os_name = str(info.get("OS") or "")
                online = "online" if info.get("Online") else "offline"
                result.append({"ip": v4, "name": name, "os": os_name, "online": online})
        result.sort(key=lambda p: (0 if p["online"] == "online" else 1, p["name"].lower()))
        return result
    except Exception:
        return []


def is_antigravity_running() -> bool:
    try:
        if is_macos():
            r1 = subprocess.run(
                ["pgrep", "-x", "Antigravity"],
                stdout=subprocess.DEVNULL,
                stderr=subprocess.DEVNULL,
                timeout=5,
            )
            if r1.returncode == 0:
                return True
            r2 = subprocess.run(
                ["pgrep", "-f", "/Applications/Antigravity.app/"],
                stdout=subprocess.DEVNULL,
                stderr=subprocess.DEVNULL,
                timeout=5,
            )
            return r2.returncode == 0
        if is_windows():
            out = subprocess.check_output(
                ["tasklist", "/FI", "IMAGENAME eq Antigravity.exe", "/NH"],
                stderr=subprocess.DEVNULL,
                timeout=5,
            ).decode("utf-8", errors="ignore")
            return "antigravity.exe" in out.lower()
    except Exception:
        pass
    return False


def get_git_status_line(repo_dir: pathlib.Path) -> str:
    if not (repo_dir / ".git").exists():
        return "no git repo"
    try:
        branch = subprocess.check_output(
            ["git", "-C", str(repo_dir), "rev-parse", "--abbrev-ref", "HEAD"],
            stderr=subprocess.DEVNULL,
            timeout=5,
        ).decode("utf-8", errors="ignore").strip()
        commit = subprocess.check_output(
            ["git", "-C", str(repo_dir), "rev-parse", "--short", "HEAD"],
            stderr=subprocess.DEVNULL,
            timeout=5,
        ).decode("utf-8", errors="ignore").strip()
        return f"{branch} @ {commit}"
    except Exception:
        return "git no disponible"


def run_git_pull(repo_dir: pathlib.Path) -> str:
    if not (repo_dir / ".git").exists():
        return "sin repo git en " + str(repo_dir)
    try:
        p = subprocess.run(
            ["git", "-C", str(repo_dir), "pull", "--ff-only"],
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            timeout=30,
        )
        out = p.stdout.decode("utf-8", errors="replace").strip()
        prefix = "OK: " if p.returncode == 0 else f"AVISO (exit {p.returncode}): "
        return prefix + (out or "(sin cambios)")
    except Exception as exc:
        return f"AVISO: no se pudo ejecutar git pull ({exc})"


def list_local_conversations(agy_dir: pathlib.Path, limit: int = 20) -> List[Dict[str, Any]]:
    sum_db = agy_dir / "conversation_summaries.db"
    if not sum_db.is_file():
        return []
    try:
        with tempfile.TemporaryDirectory() as td:
            tmp_copy = pathlib.Path(td) / "sum.db"
            src = sqlite3.connect(f"file:{sum_db.as_posix()}?mode=ro", uri=True, timeout=5)
            dst = sqlite3.connect(str(tmp_copy))
            try:
                src.backup(dst)
            finally:
                src.close()
            rows = dst.execute(
                "SELECT conversation_id, title, step_count, last_modified_time "
                "FROM conversation_summaries "
                "ORDER BY last_modified_time DESC LIMIT ?",
                (limit,),
            ).fetchall()
            dst.close()
            return [
                {"cid": r[0], "title": r[1] or "(sin titulo)", "steps": r[2], "mtime": str(r[3])}
                for r in rows
            ]
    except Exception:
        return []


def compute_brain_manifest(agy_dir: pathlib.Path, cid: str) -> Dict[str, Dict[str, Any]]:
    brain_root = agy_dir / "brain" / cid
    manifest: Dict[str, Dict[str, Any]] = {}
    if not brain_root.is_dir():
        return manifest
    for p in sorted(brain_root.rglob("*")):
        if not p.is_file() or p.is_symlink():
            continue
        if p.name in IGNORED_BRAIN_NAMES or p.name.endswith(IGNORED_BRAIN_SUFFIXES):
            continue
        rel = p.relative_to(brain_root).as_posix()
        manifest[rel] = {"size": p.stat().st_size, "sha256": sha256_file(p)}
    return manifest


def json_encode_value(val: Any) -> Any:
    if isinstance(val, (bytes, bytearray, memoryview)):
        return {"__b64__": base64.b64encode(bytes(val)).decode("ascii")}
    return val


def json_decode_value(val: Any) -> Any:
    if isinstance(val, dict) and list(val.keys()) == ["__b64__"]:
        return base64.b64decode(val["__b64__"])
    return val


def verify_sqlite_integrity(db_path: pathlib.Path) -> None:
    conn = sqlite3.connect(str(db_path))
    try:
        res = conn.execute("PRAGMA integrity_check;").fetchone()
        if not res or res[0] != "ok":
            raise RuntimeError(f"SQLite integrity_check fallo en {db_path}: {res}")
    finally:
        conn.close()


def snapshot_sqlite_db(src_path: pathlib.Path, dst_path: pathlib.Path) -> None:
    if not src_path.is_file():
        raise FileNotFoundError(f"No se encontro la base de datos: {src_path}")
    src = sqlite3.connect(f"file:{src_path.as_posix()}?mode=ro", uri=True, timeout=15)
    dst = sqlite3.connect(str(dst_path))
    try:
        with dst:
            src.backup(dst)
        dst.execute("PRAGMA journal_mode=DELETE;")
        dst.commit()
    finally:
        src.close()
        dst.close()
    verify_sqlite_integrity(dst_path)


def validate_cid(cid: str) -> str:
    cid = cid.strip()
    if not re.fullmatch(r"[A-Za-z0-9_-]{8,128}", cid):
        raise ValueError(f"Conversation ID invalido: {cid!r}")
    return cid


def build_sync_bundle(
    agy_dir: pathlib.Path,
    cid: str,
    receiver_manifest: Optional[Dict[str, Dict[str, Any]]] = None,
) -> Tuple[bytes, Dict[str, Any]]:
    cid = validate_cid(cid)
    conv_db = agy_dir / "conversations" / f"{cid}.db"
    sum_db = agy_dir / "conversation_summaries.db"
    receiver_manifest = receiver_manifest or {}

    with tempfile.TemporaryDirectory() as td:
        td_path = pathlib.Path(td)

        # 1. Consistent WAL-merged snapshot of conversation DB
        snap_conv = td_path / f"{cid}.db"
        snapshot_sqlite_db(conv_db, snap_conv)

        # 2. Consistent snapshot of the single summary row
        summary_payload: Dict[str, Any] = {}
        if sum_db.is_file():
            snap_sum = td_path / "sum_tmp.db"
            snapshot_sqlite_db(sum_db, snap_sum)
            sconn = sqlite3.connect(str(snap_sum))
            try:
                cols = [r[1] for r in sconn.execute("PRAGMA table_info(conversation_summaries)").fetchall()]
                row = sconn.execute(
                    "SELECT * FROM conversation_summaries WHERE conversation_id = ?", (cid,)
                ).fetchone()
                schema_row = sconn.execute(
                    "SELECT sql FROM sqlite_master WHERE type='table' AND name='conversation_summaries'"
                ).fetchone()
                if row is not None:
                    summary_payload = {
                        "columns": cols,
                        "row": {c: json_encode_value(v) for c, v in zip(cols, row)},
                        "schema_sql": schema_row[0] if schema_row else None,
                    }
            finally:
                sconn.close()

        # 3. Delta manifest for brain/<cid>/
        local_manifest = compute_brain_manifest(agy_dir, cid)
        changed_files: List[str] = []
        for rel, meta in local_manifest.items():
            rmeta = receiver_manifest.get(rel)
            if not rmeta or rmeta.get("size") != meta["size"] or rmeta.get("sha256") != meta["sha256"]:
                changed_files.append(rel)

        # 4. Pack tar.gz in memory
        meta_obj = {
            "cid": cid,
            "sender_os": platform.system(),
            "sender_host": socket.gethostname(),
            "sender_agy_dir": str(agy_dir),
            "timestamp": time.time(),
            "conv_db_bytes": snap_conv.stat().st_size,
            "total_brain_files": len(local_manifest),
            "changed_brain_files": len(changed_files),
            "all_brain_files": list(local_manifest.keys()),
            "has_summary": bool(summary_payload),
            "step_count": summary_payload.get("row", {}).get("step_count", 0) if summary_payload else 0,
            "title": summary_payload.get("row", {}).get("title", "") if summary_payload else "",
        }

        buf = io.BytesIO()
        with tarfile.open(fileobj=buf, mode="w:gz", compresslevel=5) as tf:
            def add_bytes(arcname: str, data: bytes) -> None:
                ti = tarfile.TarInfo(name=arcname)
                ti.size = len(data)
                ti.mtime = int(time.time())
                ti.mode = 0o644
                tf.addfile(ti, io.BytesIO(data))

            add_bytes("bundle_meta.json", json.dumps(meta_obj, indent=2).encode("utf-8"))
            if summary_payload:
                add_bytes("summary_row.json", json.dumps(summary_payload).encode("utf-8"))

            tf.add(snap_conv, arcname=f"conversations/{cid}.db")

            for sub, fname in (("annotations", f"{cid}.pbtxt"), ("chapter_titles", f"{cid}.pb")):
                p = agy_dir / sub / fname
                if p.is_file():
                    tf.add(p, arcname=f"{sub}/{fname}")

            brain_root = agy_dir / "brain" / cid
            for rel in changed_files:
                src_file = brain_root / rel
                if src_file.is_file():
                    tf.add(src_file, arcname=f"brain/{cid}/{rel}")

        return buf.getvalue(), meta_obj


def rotate_backup(src_path: pathlib.Path, label: str, backup_dir: pathlib.Path) -> None:
    if not src_path.is_file():
        return
    backup_dir.mkdir(parents=True, exist_ok=True)
    ts = time.strftime("%Y%m%d_%H%M%S")
    dst = backup_dir / f"{label}_{ts}.db"
    try:
        snapshot_sqlite_db(src_path, dst)
    except Exception:
        shutil.copy2(src_path, dst)
    existing = sorted(backup_dir.glob(f"{label}_*.db"), key=lambda p: p.stat().st_mtime)
    for old in existing[:-MAX_BACKUPS]:
        try:
            old.unlink()
        except OSError:
            pass


def translate_workspace_uris(raw_val: Any, target_repo_dir: pathlib.Path) -> Any:
    if not isinstance(raw_val, str) or not raw_val:
        return raw_val
    target_uri = target_repo_dir.resolve().as_uri()
    out = raw_val
    for known in KNOWN_REPO_URIS:
        if known in out:
            out = out.replace(known, target_uri)
    # Case-insensitive replacement for Windows drive paths inside JSON/text URI lists
    out = re.sub(
        r"file:///[Dd]:/2026/gemini/fruity-wavetable-suite",
        target_uri,
        out,
    )
    return out


def safe_extract_tar(tar_bytes: bytes, dest_dir: pathlib.Path) -> None:
    dest_resolved = dest_dir.resolve()
    with tarfile.open(fileobj=io.BytesIO(tar_bytes), mode="r:gz") as tf:
        for member in tf.getmembers():
            if member.issym() or member.islnk():
                raise ValueError(f"Enlace simbolico no permitido en el paquete: {member.name}")
            if member.name.startswith("/") or member.name.startswith("\\"):
                raise ValueError(f"Ruta absoluta no permitida en el paquete: {member.name}")
            parts = pathlib.PurePosixPath(member.name).parts
            if ".." in parts:
                raise ValueError(f"Ruta relativa insegura en el paquete: {member.name}")
            out_path = (dest_resolved / pathlib.Path(*parts)).resolve()
            if not (out_path == dest_resolved or str(out_path).startswith(str(dest_resolved) + os.sep)):
                raise ValueError(f"Archivo fuera del destino: {member.name}")
            if member.isdir():
                out_path.mkdir(parents=True, exist_ok=True)
            elif member.isfile():
                out_path.parent.mkdir(parents=True, exist_ok=True)
                src_f = tf.extractfile(member)
                if src_f is None:
                    continue
                with src_f, out_path.open("wb") as dst_f:
                    shutil.copyfileobj(src_f, dst_f)


def upsert_summary_row(
    sum_db: pathlib.Path,
    summary_payload: Dict[str, Any],
    agy_dir: pathlib.Path,
    target_repo_dir: pathlib.Path,
) -> None:
    row_dict = summary_payload.get("row") or {}
    schema_sql = summary_payload.get("schema_sql")
    if not row_dict:
        return

    sum_db.parent.mkdir(parents=True, exist_ok=True)
    conn = sqlite3.connect(str(sum_db), timeout=15)
    try:
        exists = conn.execute(
            "SELECT 1 FROM sqlite_master WHERE type='table' AND name='conversation_summaries'"
        ).fetchone()
        if not exists:
            if not schema_sql:
                raise RuntimeError("conversation_summaries.db no tiene tabla y el paquete no incluye schema_sql")
            conn.execute(schema_sql)
            conn.commit()

        target_cols = [r[1] for r in conn.execute("PRAGMA table_info(conversation_summaries)").fetchall()]
        insert_cols: List[str] = []
        insert_vals: List[Any] = []
        for col in target_cols:
            if col not in row_dict:
                continue
            val = json_decode_value(row_dict[col])
            if col == "not_fully_idle":
                val = 0
            elif col == "app_data_dir" and val:
                val = str(agy_dir)
            elif col == "workspace_uris" and val:
                val = translate_workspace_uris(val, target_repo_dir)
            insert_cols.append(col)
            insert_vals.append(val)

        if "conversation_id" not in insert_cols:
            raise RuntimeError("Falta columna conversation_id en conversation_summaries")

        quoted = ", ".join(f"`{c}`" for c in insert_cols)
        placeholders = ", ".join("?" for _ in insert_cols)
        conn.execute(
            f"INSERT OR REPLACE INTO conversation_summaries ({quoted}) VALUES ({placeholders})",
            insert_vals,
        )
        conn.commit()
    finally:
        conn.close()
    verify_sqlite_integrity(sum_db)


def apply_sync_bundle(
    agy_dir: pathlib.Path,
    expected_cid: str,
    tar_bytes: bytes,
    target_repo_dir: pathlib.Path,
    backup_dir: pathlib.Path = BACKUP_DIR,
    allow_running: bool = False,
    do_git_pull: bool = True,
) -> Dict[str, Any]:
    expected_cid = validate_cid(expected_cid)
    if not allow_running and is_antigravity_running():
        raise RuntimeError(
            "Antigravity esta abierto en esta computadora. "
            "Cierralo completamente antes de aplicar el sync para no corromper SQLite."
        )

    with tempfile.TemporaryDirectory() as td:
        ex_dir = pathlib.Path(td)
        safe_extract_tar(tar_bytes, ex_dir)

        meta_path = ex_dir / "bundle_meta.json"
        if not meta_path.is_file():
            raise RuntimeError("Paquete invalido: falta bundle_meta.json")
        meta = json.loads(meta_path.read_text(encoding="utf-8"))
        cid = validate_cid(str(meta.get("cid", "")))
        if cid != expected_cid:
            raise RuntimeError(f"Conversation ID no coincide ({cid} != {expected_cid})")

        new_conv_db = ex_dir / "conversations" / f"{cid}.db"
        if not new_conv_db.is_file():
            raise RuntimeError("Paquete invalido: falta conversations/<cid>.db")
        verify_sqlite_integrity(new_conv_db)

        # Back up existing DBs before replacing
        dst_conv = agy_dir / "conversations" / f"{cid}.db"
        dst_sum = agy_dir / "conversation_summaries.db"
        rotate_backup(dst_conv, f"conv_{cid[:8]}", backup_dir)
        rotate_backup(dst_sum, "summaries", backup_dir)

        # Replace conversation DB cleanly (remove stale WAL/SHM)
        dst_conv.parent.mkdir(parents=True, exist_ok=True)
        for suffix in ("-wal", "-shm"):
            stale = dst_conv.with_name(dst_conv.name + suffix)
            if stale.exists():
                stale.unlink()
        tmp_dst = dst_conv.with_suffix(".db.incoming")
        shutil.copy2(new_conv_db, tmp_dst)
        os.replace(tmp_dst, dst_conv)
        verify_sqlite_integrity(dst_conv)

        # Copy annotations & chapter_titles
        for sub, fname in (("annotations", f"{cid}.pbtxt"), ("chapter_titles", f"{cid}.pb")):
            src_meta = ex_dir / sub / fname
            if src_meta.is_file():
                dst_meta = agy_dir / sub / fname
                dst_meta.parent.mkdir(parents=True, exist_ok=True)
                shutil.copy2(src_meta, dst_meta)

        # Copy changed brain files
        src_brain = ex_dir / "brain" / cid
        copied_brain = 0
        if src_brain.is_dir():
            dst_brain = agy_dir / "brain" / cid
            for sf in src_brain.rglob("*"):
                if not sf.is_file():
                    continue
                rel = sf.relative_to(src_brain)
                df = dst_brain / rel
                df.parent.mkdir(parents=True, exist_ok=True)
                shutil.copy2(sf, df)
                copied_brain += 1

        # Upsert single row in conversation_summaries.db
        sum_row_file = ex_dir / "summary_row.json"
        if sum_row_file.is_file():
            summary_payload = json.loads(sum_row_file.read_text(encoding="utf-8"))
            upsert_summary_row(dst_sum, summary_payload, agy_dir, target_repo_dir)

        git_msg = run_git_pull(target_repo_dir) if do_git_pull else "omitido"

        return {
            "ok": True,
            "cid": cid,
            "step_count": meta.get("step_count", 0),
            "title": meta.get("title", ""),
            "copied_brain_files": copied_brain,
            "total_brain_files": meta.get("total_brain_files", 0),
            "git_pull": git_msg,
        }


def make_sync_server(
    bind_host: str,
    bind_port: int,
    token: str,
    agy_dir: pathlib.Path,
    repo_dir: pathlib.Path,
    backup_dir: pathlib.Path = BACKUP_DIR,
    running_checker: Any = is_antigravity_running,
    do_git_pull: bool = True,
) -> http.server.ThreadingHTTPServer:
    class SyncHandler(http.server.BaseHTTPRequestHandler):
        def log_message(self, format: str, *args: Any) -> None:  # noqa: A002
            print(f"  [SYNC] {self.client_address[0]} - {format % args}")

        def _send_json(self, code: int, obj: Dict[str, Any]) -> None:
            raw = json.dumps(obj).encode("utf-8")
            self.send_response(code)
            self.send_header("Content-Type", "application/json")
            self.send_header("Content-Length", str(len(raw)))
            self.end_headers()
            self.wfile.write(raw)

        def _check_auth(self) -> bool:
            got = self.headers.get(SYNC_HEADER, "")
            if not hmac.compare_digest(got, token):
                self._send_json(403, {"ok": False, "error": "Token invalido"})
                return False
            return True

        def do_GET(self) -> None:  # noqa: N802
            if not self._check_auth():
                return
            parsed = urllib.parse.urlparse(self.path)
            qs = urllib.parse.parse_qs(parsed.query)
            if parsed.path == "/ping":
                self._send_json(
                    200,
                    {
                        "ok": True,
                        "hostname": socket.gethostname(),
                        "os": platform.system(),
                        "agy_running": bool(running_checker()),
                        "git": get_git_status_line(repo_dir),
                    },
                )
                return
            if parsed.path == "/manifest":
                try:
                    cid = validate_cid(qs.get("cid", [DEFAULT_CID])[0])
                    manifest = compute_brain_manifest(agy_dir, cid)
                    self._send_json(200, {"ok": True, "cid": cid, "manifest": manifest})
                except Exception as exc:
                    self._send_json(400, {"ok": False, "error": str(exc)})
                return
            if parsed.path == "/register-peer":
                try:
                    req = json.loads(body.decode("utf-8")) if body else {}
                    peer_ip = str(req.get("peer_ip", "")).strip()
                    peer_port = int(req.get("port", DEFAULT_PORT))
                    if not re.fullmatch(r"100\.(?:\d{1,3}\.){2}\d{1,3}", peer_ip):
                        self._send_json(400, {"ok": False, "error": f"IP Tailscale invalida: {peer_ip}"})
                        return
                    if not (1 <= peer_port <= 65535):
                        self._send_json(400, {"ok": False, "error": f"Puerto invalido: {peer_port}"})
                        return
                    if do_git_pull:
                        cfg_local = load_config()
                        cfg_local["peer_ip"] = peer_ip
                        cfg_local["port"] = peer_port
                        save_config(cfg_local)
                    local_ip = detect_tailscale_ip() or bind_host
                    print(f"  [PAIR] Peer registrado mutuamente: {peer_ip}:{peer_port}")
                    self._send_json(
                        200,
                        {
                            "ok": True,
                            "hostname": socket.gethostname(),
                            "os": platform.system(),
                            "local_ip": local_ip,
                            "peer_ip": peer_ip,
                            "port": peer_port,
                        },
                    )
                except Exception as exc:
                    self._send_json(400, {"ok": False, "error": str(exc)})
                return

            self._send_json(404, {"ok": False, "error": "Endpoint no encontrado"})

        def do_POST(self) -> None:  # noqa: N802
            if not self._check_auth():
                return
            parsed = urllib.parse.urlparse(self.path)
            qs = urllib.parse.parse_qs(parsed.query)
            length = int(self.headers.get("Content-Length", "0"))
            body = self.rfile.read(length) if length > 0 else b""

            if parsed.path == "/push":
                if running_checker():
                    self._send_json(
                        409,
                        {
                            "ok": False,
                            "error": (
                                "Antigravity esta abierto en el receptor. "
                                "Cierralo por completo antes de enviar el chat."
                            ),
                        },
                    )
                    return
                try:
                    cid = validate_cid(qs.get("cid", [DEFAULT_CID])[0])
                    result = apply_sync_bundle(
                        agy_dir=agy_dir,
                        expected_cid=cid,
                        tar_bytes=body,
                        target_repo_dir=repo_dir,
                        backup_dir=backup_dir,
                        allow_running=True,  # already checked above with running_checker
                        do_git_pull=do_git_pull,
                    )
                    print(
                        f"  [OK] Chat recibido: {result['cid'][:8]} "
                        f"({result['step_count']} pasos, {result['copied_brain_files']}/"
                        f"{result['total_brain_files']} archivos de brain actualizados)"
                    )
                    print(f"  [GIT] {result['git_pull']}")
                    self._send_json(200, result)
                except Exception as exc:
                    self._send_json(500, {"ok": False, "error": str(exc)})
                return

            if parsed.path == "/pull":
                try:
                    cid = validate_cid(qs.get("cid", [DEFAULT_CID])[0])
                    req = json.loads(body.decode("utf-8")) if body else {}
                    receiver_manifest = req.get("receiver_manifest") or {}
                    bundle, meta = build_sync_bundle(agy_dir, cid, receiver_manifest)
                    self.send_response(200)
                    self.send_header("Content-Type", "application/gzip")
                    self.send_header("Content-Length", str(len(bundle)))
                    self.send_header("X-Bundle-Meta", json.dumps(meta))
                    self.end_headers()
                    self.wfile.write(bundle)
                    print(
                        f"  [OK] Chat enviado por Pull: {cid[:8]} "
                        f"({len(bundle) / (1024 * 1024):.2f} MB, delta "
                        f"{meta['changed_brain_files']}/{meta['total_brain_files']} archivos)"
                    )
                except Exception as exc:
                    self._send_json(500, {"ok": False, "error": str(exc)})
                return

            if parsed.path == "/register-peer":
                try:
                    req = json.loads(body.decode("utf-8")) if body else {}
                    peer_ip = str(req.get("peer_ip", "")).strip()
                    peer_port = int(req.get("port", DEFAULT_PORT))
                    if not re.fullmatch(r"100\.(?:\d{1,3}\.){2}\d{1,3}", peer_ip):
                        self._send_json(400, {"ok": False, "error": f"IP Tailscale invalida: {peer_ip}"})
                        return
                    if not (1 <= peer_port <= 65535):
                        self._send_json(400, {"ok": False, "error": f"Puerto invalido: {peer_port}"})
                        return
                    if do_git_pull:
                        cfg_local = load_config()
                        cfg_local["peer_ip"] = peer_ip
                        cfg_local["port"] = peer_port
                        save_config(cfg_local)
                    local_ip = detect_tailscale_ip() or bind_host
                    print(f"  [PAIR] Peer registrado mutuamente: {peer_ip}:{peer_port}")
                    self._send_json(
                        200,
                        {
                            "ok": True,
                            "hostname": socket.gethostname(),
                            "os": platform.system(),
                            "local_ip": local_ip,
                            "peer_ip": peer_ip,
                            "port": peer_port,
                        },
                    )
                except Exception as exc:
                    self._send_json(400, {"ok": False, "error": str(exc)})
                return

            self._send_json(404, {"ok": False, "error": "Endpoint no encontrado"})

    return http.server.ThreadingHTTPServer((bind_host, bind_port), SyncHandler)


def http_json(url: str, token: str, method: str = "GET", payload: Optional[bytes] = None, timeout: int = 30) -> Tuple[int, Dict[str, Any]]:
    headers = {SYNC_HEADER: token}
    if payload is not None:
        headers["Content-Type"] = "application/json"
    req = urllib.request.Request(url, data=payload, headers=headers, method=method)
    try:
        with urllib.request.urlopen(req, timeout=timeout) as resp:
            return resp.status, json.loads(resp.read().decode("utf-8"))
    except urllib.error.HTTPError as err:
        raw = err.read().decode("utf-8", errors="replace")
        try:
            return err.code, json.loads(raw)
        except Exception:
            return err.code, {"ok": False, "error": raw}


def http_bytes(url: str, token: str, payload: bytes, content_type: str = "application/octet-stream", timeout: int = 180) -> Tuple[int, bytes, Dict[str, str]]:
    headers = {SYNC_HEADER: token, "Content-Type": content_type}
    req = urllib.request.Request(url, data=payload, headers=headers, method="POST")
    try:
        with urllib.request.urlopen(req, timeout=timeout) as resp:
            return resp.status, resp.read(), dict(resp.headers.items())
    except urllib.error.HTTPError as err:
        return err.code, err.read(), dict(err.headers.items())


def do_push_client(
    peer_ip: str,
    port: int,
    token: str,
    cid: str,
    agy_dir: pathlib.Path,
) -> int:
    base = f"http://{peer_ip}:{port}"
    print(f"Conectando con receptor {base}...")
    code, ping = http_json(f"{base}/ping", token, timeout=10)
    if code != 200 or not ping.get("ok"):
        print(f"[ERROR] No se pudo conectar (HTTP {code}): {ping.get('error', ping)}")
        return 1
    if ping.get("agy_running"):
        print(
            f"[ERROR] Antigravity esta ABIERTO en {ping.get('hostname')} ({ping.get('os')}).\n"
            "        Cierralo por completo en esa computadora y vuelve a intentarlo."
        )
        return 1

    print(f"Conectado a {ping.get('hostname')} ({ping.get('os')}) — pidiendo manifest delta...")
    code, man_res = http_json(f"{base}/manifest?cid={urllib.parse.quote(cid)}", token, timeout=30)
    receiver_manifest = man_res.get("manifest", {}) if code == 200 else {}

    print("Creando snapshot SQLite consistente y paquete delta...")
    bundle, meta = build_sync_bundle(agy_dir, cid, receiver_manifest)
    mb = len(bundle) / (1024.0 * 1024.0)
    print(
        f"Enviando {mb:.2f} MB ({meta['changed_brain_files']}/{meta['total_brain_files']} "
        f"archivos de brain cambiados, {meta['step_count']} pasos)..."
    )

    code, raw_resp, _ = http_bytes(
        f"{base}/push?cid={urllib.parse.quote(cid)}",
        token,
        bundle,
        content_type="application/gzip",
        timeout=300,
    )
    try:
        resp_obj = json.loads(raw_resp.decode("utf-8"))
    except Exception:
        resp_obj = {"ok": False, "error": raw_resp.decode("utf-8", errors="replace")}

    if code != 200 or not resp_obj.get("ok"):
        print(f"[ERROR] Fallo el Push (HTTP {code}): {resp_obj.get('error', resp_obj)}")
        return 1

    print("")
    print("[OK] Sincronizacion completada!")
    print(f"     Chat   : {cid[:8]} ({resp_obj.get('title') or 'sin titulo'})")
    print(f"     Pasos  : {resp_obj.get('step_count')}")
    print(f"     Delta  : {resp_obj.get('copied_brain_files')}/{resp_obj.get('total_brain_files')} archivos de brain")
    print(f"     Git    : {resp_obj.get('git_pull')}")
    return 0


def do_pull_client(
    peer_ip: str,
    port: int,
    token: str,
    cid: str,
    agy_dir: pathlib.Path,
    repo_dir: pathlib.Path,
) -> int:
    if is_antigravity_running():
        print(
            "[ERROR] Antigravity esta abierto en esta computadora.\n"
            "        Cierralo completamente antes de traer el chat."
        )
        return 1
    base = f"http://{peer_ip}:{port}"
    print(f"Conectando con emisor {base}...")
    code, ping = http_json(f"{base}/ping", token, timeout=10)
    if code != 200 or not ping.get("ok"):
        print(f"[ERROR] No se pudo conectar (HTTP {code}): {ping.get('error', ping)}")
        return 1

    local_manifest = compute_brain_manifest(agy_dir, cid)
    req_body = json.dumps({"receiver_manifest": local_manifest}).encode("utf-8")
    print(f"Descargando paquete delta desde {ping.get('hostname')} ({ping.get('os')})...")
    code, raw_bundle, _ = http_bytes(
        f"{base}/pull?cid={urllib.parse.quote(cid)}",
        token,
        req_body,
        content_type="application/json",
        timeout=300,
    )
    if code != 200:
        print(f"[ERROR] Fallo el Pull (HTTP {code}): {raw_bundle.decode('utf-8', errors='replace')}")
        return 1

    print(f"Aplicando {len(raw_bundle) / (1024.0 * 1024.0):.2f} MB localmente...")
    result = apply_sync_bundle(agy_dir, cid, raw_bundle, repo_dir, BACKUP_DIR)
    print("")
    print("[OK] Pull completado!")
    print(f"     Chat   : {cid[:8]} ({result.get('title') or 'sin titulo'})")
    print(f"     Pasos  : {result.get('step_count')}")
    print(f"     Delta  : {result.get('copied_brain_files')}/{result.get('total_brain_files')} archivos de brain")
    print(f"     Git    : {result.get('git_pull')}")
    return 0


def prompt_peer_and_token(cfg: Dict[str, Any], force: bool = False) -> Tuple[str, int, str]:
    peer_ip = str(cfg.get("peer_ip", "")).strip()
    port = int(cfg.get("port", DEFAULT_PORT))
    token = str(cfg.get("token", "")).strip()

    if force or not peer_ip:
        peers = detect_tailscale_peers()
        if peers:
            print("\nPeers detectados en Tailscale:")
            for i, p in enumerate(peers, 1):
                print(f"  [{i}] {p['name']} ({p['os']}) - {p['ip']} [{p['online']}]")
        prompt_str = f"IP Tailscale de la otra computadora [{peer_ip or 'ej. 100.x.y.z'}]: "
        ans = input(prompt_str).strip()
        if ans.isdigit() and peers and 1 <= int(ans) <= len(peers):
            peer_ip = peers[int(ans) - 1]["ip"]
        elif ans:
            peer_ip = ans

    if force or len(token) < 8:
        prompt_tok = f"Token de emparejamiento [{token or 'mostrado en el receptor'}]: "
        ans_t = input(prompt_tok).strip()
        if ans_t:
            token = ans_t

    cfg["peer_ip"] = peer_ip
    cfg["port"] = port
    cfg["token"] = token
    save_config(cfg)
    return peer_ip, port, token


def do_pair_client(peer_ip: str, token: str, port: int) -> int:
    peer_ip = peer_ip.strip()
    token = token.strip()
    if not re.fullmatch(r"100\.(?:\d{1,3}\.){2}\d{1,3}", peer_ip):
        print(f"[ERROR] IP Tailscale invalida: {peer_ip}")
        return 1
    if len(token) < 8:
        print("[ERROR] Token invalido (debe tener al menos 8 caracteres).")
        return 1

    cfg = load_config()
    cfg["peer_ip"] = peer_ip
    cfg["port"] = port
    cfg["token"] = token
    save_config(cfg)

    local_ip = detect_tailscale_ip() or ""
    if not local_ip:
        print("[AVISO] Configuracion guardada localmente, pero no se detecto IP Tailscale local para auto-registrar.")
        return 0

    payload = json.dumps({"peer_ip": local_ip, "port": port}).encode("utf-8")
    code, resp = http_json(f"http://{peer_ip}:{port}/register-peer", token, method="POST", payload=payload, timeout=15)
    if code != 200 or not resp.get("ok"):
        print(f"[ERROR] Fallo el emparejamiento mutuo con http://{peer_ip}:{port} (HTTP {code}): {resp.get('error', resp)}")
        return 1

    print(
        f"[OK] Emparejamiento mutuo completado: {local_ip}:{port} <-> "
        f"{peer_ip}:{port} ({resp.get('hostname')} / {resp.get('os')})"
    )
    return 0


def mac_launchagent_path() -> pathlib.Path:
    return pathlib.Path.home() / "Library" / "LaunchAgents" / "com.kels.agy-chat-sync.plist"


def win_startup_bat_path() -> pathlib.Path:
    appdata = os.environ.get("APPDATA", "")
    base = pathlib.Path(appdata) if appdata else (pathlib.Path.home() / "AppData" / "Roaming")
    return base / "Microsoft" / "Windows" / "Start Menu" / "Programs" / "Startup" / "AntigravityChatSync.bat"


def install_autostart(port: int) -> int:
    script_path = pathlib.Path(__file__).resolve()
    cfg = load_config()
    ensure_local_token(cfg)
    cfg.setdefault("port", port)
    save_config(cfg)
    CONFIG_DIR.mkdir(parents=True, exist_ok=True)
    log_path = CONFIG_DIR / "sync.log"

    if is_macos():
        import plistlib

        plist_path = mac_launchagent_path()
        plist_path.parent.mkdir(parents=True, exist_ok=True)
        plist_obj = {
            "Label": "com.kels.agy-chat-sync",
            "ProgramArguments": [
                sys.executable,
                str(script_path),
                "--serve",
                "--wait-network",
                "--port",
                str(port),
            ],
            "WorkingDirectory": str(script_path.parent.parent),
            "RunAtLoad": True,
            "KeepAlive": True,
            "StandardOutPath": str(log_path),
            "StandardErrorPath": str(log_path),
        }
        plist_path.write_bytes(plistlib.dumps(plist_obj))

        uid = str(os.getuid())
        subprocess.run(
            ["launchctl", "bootout", f"gui/{uid}", str(plist_path)],
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
        )
        r = subprocess.run(
            ["launchctl", "bootstrap", f"gui/{uid}", str(plist_path)],
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
        )
        if r.returncode != 0:
            r2 = subprocess.run(
                ["launchctl", "load", "-w", str(plist_path)],
                stdout=subprocess.PIPE,
                stderr=subprocess.PIPE,
            )
            if r2.returncode != 0:
                print(f"[ERROR] launchctl fallo: {r.stderr.decode('utf-8', 'replace')} {r2.stderr.decode('utf-8', 'replace')}")
                return 1
        print(f"[OK] LaunchAgent macOS instalado y activo: {plist_path}")
        print(f"     Log: {log_path}")
        return 0

    if is_windows():
        bat_path = win_startup_bat_path()
        bat_path.parent.mkdir(parents=True, exist_ok=True)
        py_exe = sys.executable
        lines = [
            "@echo off",
            f'start "Antigravity Chat Sync" /MIN "{py_exe}" "{script_path}" --serve --wait-network --port {port}',
            "",
        ]
        bat_path.write_text("\r\n".join(lines), encoding="ascii")
        # Start immediately in a normal minimized console window so the user can see/close it
        subprocess.Popen(
            ["cmd", "/c", "start", "Antigravity Chat Sync", "/MIN", py_exe, str(script_path), "--serve", "--wait-network", "--port", str(port)],
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
        )
        print(f"[OK] Inicio automatico Windows instalado: {bat_path}")
        print("     Se abrio el receptor minimizado en la barra de tareas.")
        return 0

    print("[ERROR] Autostart automatico solo esta implementado para macOS y Windows.")
    return 1


def uninstall_autostart() -> int:
    if is_macos():
        plist_path = mac_launchagent_path()
        if plist_path.exists():
            uid = str(os.getuid())
            subprocess.run(
                ["launchctl", "bootout", f"gui/{uid}", str(plist_path)],
                stdout=subprocess.DEVNULL,
                stderr=subprocess.DEVNULL,
            )
            subprocess.run(
                ["launchctl", "unload", "-w", str(plist_path)],
                stdout=subprocess.DEVNULL,
                stderr=subprocess.DEVNULL,
            )
            plist_path.unlink()
            print(f"[OK] LaunchAgent eliminado: {plist_path}")
        else:
            print("No habia LaunchAgent instalado.")
        return 0

    if is_windows():
        bat_path = win_startup_bat_path()
        if bat_path.exists():
            bat_path.unlink()
            print(f"[OK] Inicio automatico eliminado: {bat_path}")
        else:
            print("No habia acceso de inicio automatico instalado.")
        return 0

    print("[ERROR] Autostart automatico solo esta implementado para macOS y Windows.")
    return 1


def run_server_mode(
    host: Optional[str],
    port: int,
    agy_dir: pathlib.Path,
    repo_dir: pathlib.Path,
    wait_network: bool = False,
) -> int:
    cfg = load_config()
    token = ensure_local_token(cfg)
    bind_host = host or detect_tailscale_ip() or ""
    if not bind_host and wait_network:
        print("Esperando interfaz Tailscale (100.x.y.z)...", flush=True)
        deadline = time.time() + 120.0
        while not bind_host and time.time() < deadline:
            time.sleep(3.0)
            bind_host = detect_tailscale_ip() or ""
    if not bind_host:
        print("[ERROR] No se detecto IP de Tailscale (100.x.y.z).", flush=True)
        print("        Asegurate de que Tailscale este conectado o pasa --host 100.x.y.z.", flush=True)
        return 1

    print("", flush=True)
    print("============================================================", flush=True)
    print(" Antigravity Chat & Repo Sync - RECEPTOR TAILSCALE ACTIVO", flush=True)
    print("============================================================", flush=True)
    print(f" Sistema    : {platform.system()} ({socket.gethostname()})", flush=True)
    print(f" Escuchando : http://{bind_host}:{port}", flush=True)
    print(f" Token      : {token}", flush=True)
    print(f" Repo Git   : {repo_dir} ({get_git_status_line(repo_dir)})", flush=True)
    print(f" Antigravity: {'ABIERTO (cierralo antes de recibir!)' if is_antigravity_running() else 'CERRADO (listo para recibir)'}", flush=True)
    print("------------------------------------------------------------", flush=True)
    print(" Usa esa IP y Token en la otra computadora (una sola vez).", flush=True)
    print(" Pulsa Ctrl+C cuando termines.", flush=True)
    print("============================================================", flush=True)
    print("", flush=True)

    srv = make_sync_server(bind_host, port, token, agy_dir, repo_dir)
    try:
        srv.serve_forever()
    except KeyboardInterrupt:
        print("\nReceptor detenido.", flush=True)
    finally:
        srv.server_close()
    return 0


def run_interactive_menu(agy_dir: pathlib.Path, repo_dir: pathlib.Path) -> int:
    cfg = load_config()
    cid = str(cfg.get("cid", DEFAULT_CID))
    port = int(cfg.get("port", DEFAULT_PORT))

    while True:
        local_ip = detect_tailscale_ip() or "no detectada"
        convs = list_local_conversations(agy_dir, limit=10)
        cur_info = next((c for c in convs if c["cid"] == cid), None)
        cur_label = f"{cid[:8]} ({cur_info['steps']} pasos - {cur_info['title'][:38]})" if cur_info else cid[:8]

        print("")
        print("============================================================")
        print(" Antigravity Chat & Repo Sync (Mac M1 <-> Windows / Tailscale)")
        print("============================================================")
        print(f" Maquina    : {platform.system()} ({socket.gethostname()})")
        print(f" Tailscale  : {local_ip}  |  Peer guardado: {cfg.get('peer_ip') or 'sin configurar'}")
        print(f" Chat activo: {cur_label}")
        print(f" Repo Git   : {get_git_status_line(repo_dir)}")
        print(f" Antigravity: {'ABIERTO' if is_antigravity_running() else 'CERRADO'}")
        print("------------------------------------------------------------")
        print(" [1] RECIBIR en esta computadora (iniciar receptor Tailscale)")
        print(" [2] ENVIAR este chat a la otra computadora (Push)")
        print(" [3] TRAER este chat desde la otra computadora (Pull)")
        print(" [4] Cambiar IP / Token / Elegir otro chat")
        print(" [0] Salir")
        print("============================================================")
        choice = input("Selecciona opcion: ").strip()

        if choice == "1":
            run_server_mode(None, port, agy_dir, repo_dir)
        elif choice == "2":
            peer_ip, port, token = prompt_peer_and_token(cfg)
            if peer_ip and token:
                do_push_client(peer_ip, port, token, cid, agy_dir)
        elif choice == "3":
            peer_ip, port, token = prompt_peer_and_token(cfg)
            if peer_ip and token:
                do_pull_client(peer_ip, port, token, cid, agy_dir, repo_dir)
        elif choice == "4":
            print("\n [a] Cambiar IP / Token del peer")
            print(" [b] Elegir otro chat local")
            sub = input("Elige: ").strip().lower()
            if sub == "a":
                prompt_peer_and_token(cfg, force=True)
            elif sub == "b":
                if not convs:
                    print("No se encontraron chats en conversation_summaries.db.")
                else:
                    for i, c in enumerate(convs, 1):
                        print(f"  [{i}] {c['cid'][:8]} ({c['steps']} pasos) - {c['title'][:50]}")
                    pick = input("Numero o UUID completo: ").strip()
                    if pick.isdigit() and 1 <= int(pick) <= len(convs):
                        cid = convs[int(pick) - 1]["cid"]
                    elif pick:
                        cid = validate_cid(pick)
                    cfg["cid"] = cid
                    save_config(cfg)
        elif choice == "0":
            return 0


def run_selftest() -> int:
    print("=== Running sync_antigravity_chat.py --selftest ===")
    cid = DEFAULT_CID
    other_mac_cid = "aaaaaaaa-1111-2222-3333-444444444444"
    other_win_cid = "bbbbbbbb-1111-2222-3333-444444444444"
    test_token = "selftest_token_99"

    def init_mock_agy(
        base: pathlib.Path,
        app_dir_val: str,
        ws_uri: str,
        rows: List[Tuple[str, str, int, bytes]],
    ) -> None:
        (base / "conversations").mkdir(parents=True, exist_ok=True)
        (base / "annotations").mkdir(parents=True, exist_ok=True)
        (base / "chapter_titles").mkdir(parents=True, exist_ok=True)
        (base / "brain" / cid / ".system_generated" / "logs").mkdir(parents=True, exist_ok=True)

        sum_db = base / "conversation_summaries.db"
        sc = sqlite3.connect(str(sum_db))
        sc.execute(
            """
            CREATE TABLE conversation_summaries (
                conversation_id TEXT PRIMARY KEY,
                title TEXT NOT NULL DEFAULT "",
                step_count INTEGER NOT NULL DEFAULT 0,
                last_modified_time TEXT NOT NULL DEFAULT "",
                workspace_uris TEXT NOT NULL DEFAULT "",
                not_fully_idle INTEGER NOT NULL DEFAULT 0,
                app_data_dir TEXT NOT NULL DEFAULT "",
                raw_summary BLOB
            )
            """
        )
        for rcid, title, steps, raw_blob in rows:
            sc.execute(
                "INSERT INTO conversation_summaries VALUES (?, ?, ?, ?, ?, ?, ?, ?)",
                (rcid, title, steps, "2026-12-22T20:00:00Z", ws_uri, 1, app_dir_val, raw_blob),
            )
        sc.commit()
        sc.close()

    with tempfile.TemporaryDirectory() as td:
        root = pathlib.Path(td)
        win_agy = root / "win_agy"
        mac_agy = root / "mac_agy"
        mac_repo = root / "Users" / "kels" / "fruity-wavetable-suite"
        win_repo = root / "D_repo" / "fruity-wavetable-suite"
        mac_repo.mkdir(parents=True)
        win_repo.mkdir(parents=True)
        backups = root / "backups"

        win_ws = '["file:///D:/2026/gemini/fruity-wavetable-suite"]'
        mac_ws = f'["{mac_repo.resolve().as_uri()}"]'
        blob_v1 = b"\x08\x01\x12\x05hello"

        init_mock_agy(
            win_agy,
            r"C:\Users\kels\.gemini\antigravity",
            win_ws,
            [(cid, "FL Suite Chat", 42, blob_v1), (other_win_cid, "Win Only", 5, b"\x01")],
        )
        init_mock_agy(
            mac_agy,
            "/Users/kels/.gemini/antigravity",
            mac_ws,
            [(other_mac_cid, "Mac Only", 7, b"\x02")],
        )

        # Create WAL-mode conversation DB on Windows mock
        cdb = sqlite3.connect(str(win_agy / "conversations" / f"{cid}.db"))
        cdb.execute("PRAGMA journal_mode=WAL;")
        cdb.execute("CREATE TABLE msgs (id INTEGER PRIMARY KEY, body TEXT);")
        cdb.execute("INSERT INTO msgs (body) VALUES ('hello from windows');")
        cdb.commit()
        cdb.close()

        (win_agy / "annotations" / f"{cid}.pbtxt").write_text("title: 'FL Suite'\n", encoding="utf-8")
        (win_agy / "chapter_titles" / f"{cid}.pb").write_bytes(b"\x10\x20\x30")
        (win_agy / "brain" / cid / "notes.md").write_text("v1 notes", encoding="utf-8")
        (win_agy / "brain" / cid / ".system_generated" / "logs" / "transcript.jsonl").write_text(
            '{"step":1}\n', encoding="utf-8"
        )

        # Server state toggle for HTTP 409 test
        state = {"running": True}
        srv = make_sync_server(
            "127.0.0.1",
            0,
            test_token,
            mac_agy,
            mac_repo,
            backup_dir=backups,
            running_checker=lambda: state["running"],
            do_git_pull=False,
        )
        port = srv.server_address[1]
        t = threading.Thread(target=srv.serve_forever, daemon=True)
        t.start()

        try:
            base_url = f"http://127.0.0.1:{port}"

            # 1. Bad token -> 403
            code, _ = http_json(f"{base_url}/ping", "wrong_token")
            assert code == 403, f"Expected 403 for bad token, got {code}"
            print("  [PASS] Bad token rejected with HTTP 403")

            # 2. Running guard -> 409
            bundle1, meta1 = build_sync_bundle(win_agy, cid, {})
            assert meta1["changed_brain_files"] == 2
            code, _, _ = http_bytes(f"{base_url}/push?cid={cid}", test_token, bundle1, "application/gzip")
            assert code == 409, f"Expected 409 when Antigravity running, got {code}"
            print("  [PASS] Running Antigravity guard rejected push with HTTP 409")

            # 3. First full Push (win -> mac)
            state["running"] = False
            code, raw_resp, _ = http_bytes(f"{base_url}/push?cid={cid}", test_token, bundle1, "application/gzip")
            assert code == 200, f"Expected 200 on first push, got {code}: {raw_resp}"
            r1 = json.loads(raw_resp.decode("utf-8"))
            assert r1["copied_brain_files"] == 2

            # Verify Mac DB integrity, preserved unrelated chat, blob & path translation
            mc = sqlite3.connect(str(mac_agy / "conversation_summaries.db"))
            assert mc.execute("PRAGMA integrity_check;").fetchone()[0] == "ok"
            all_ids = {r[0] for r in mc.execute("SELECT conversation_id FROM conversation_summaries").fetchall()}
            assert cid in all_ids and other_mac_cid in all_ids, f"Unexpected ids: {all_ids}"
            row = mc.execute(
                "SELECT app_data_dir, workspace_uris, not_fully_idle, raw_summary, step_count "
                "FROM conversation_summaries WHERE conversation_id = ?",
                (cid,),
            ).fetchone()
            mc.close()
            assert row[0] == str(mac_agy), f"Expected translated app_data_dir, got {row[0]}"
            assert mac_repo.resolve().as_uri() in row[1], f"Expected translated workspace_uris, got {row[1]}"
            assert row[2] == 0, "Expected not_fully_idle == 0"
            assert row[3] == blob_v1, "BLOB raw_summary mismatch"
            assert row[4] == 42
            print("  [PASS] First push: WAL snapshot, path translation, BLOB & unrelated Mac chat preserved")

            # 4. Second delta Push (modify ONLY 1 brain file)
            (win_agy / "brain" / cid / ".system_generated" / "logs" / "transcript.jsonl").write_text(
                '{"step":1}\n{"step":2}\n', encoding="utf-8"
            )
            code, man_res = http_json(f"{base_url}/manifest?cid={cid}", test_token)
            assert code == 200
            bundle2, meta2 = build_sync_bundle(win_agy, cid, man_res["manifest"])
            assert meta2["changed_brain_files"] == 1, f"Expected delta=1, got {meta2['changed_brain_files']}"
            code, raw_resp2, _ = http_bytes(f"{base_url}/push?cid={cid}", test_token, bundle2, "application/gzip")
            assert code == 200
            r2 = json.loads(raw_resp2.decode("utf-8"))
            assert r2["copied_brain_files"] == 1
            print("  [PASS] Delta push transferred ONLY 1 changed brain file")

            # 5. Reverse Pull (mac -> win) + path translation back
            mc2 = sqlite3.connect(str(mac_agy / "conversations" / f"{cid}.db"))
            mc2.execute("INSERT INTO msgs (body) VALUES ('reply from mac');")
            mc2.commit()
            mc2.close()

            win_manifest = compute_brain_manifest(win_agy, cid)
            code, pull_bytes, _ = http_bytes(
                f"{base_url}/pull?cid={cid}",
                test_token,
                json.dumps({"receiver_manifest": win_manifest}).encode("utf-8"),
                "application/json",
            )
            assert code == 200
            r3 = apply_sync_bundle(
                win_agy, cid, pull_bytes, win_repo, backup_dir=backups, allow_running=True, do_git_pull=False
            )
            assert r3["copied_brain_files"] == 0, f"Expected 0 changed brain files on pull, got {r3['copied_brain_files']}"

            wc = sqlite3.connect(str(win_agy / "conversations" / f"{cid}.db"))
            msgs = [r[0] for r in wc.execute("SELECT body FROM msgs ORDER BY id").fetchall()]
            wc.close()
            assert msgs == ["hello from windows", "reply from mac"], f"Unexpected msgs: {msgs}"

            ws = sqlite3.connect(str(win_agy / "conversation_summaries.db"))
            w_ids = {r[0] for r in ws.execute("SELECT conversation_id FROM conversation_summaries").fetchall()}
            w_app = ws.execute(
                "SELECT app_data_dir FROM conversation_summaries WHERE conversation_id = ?", (cid,)
            ).fetchone()[0]
            ws.close()
            assert cid in w_ids and other_win_cid in w_ids
            assert w_app == str(win_agy)
            print("  [PASS] Reverse pull round-trip preserved both messages and unrelated Win chat")

            # 6. Mutual peer registration validation (/register-peer)
            bad_code, _ = http_json(
                f"{base_url}/register-peer",
                test_token,
                method="POST",
                payload=json.dumps({"peer_ip": "192.168.1.5", "port": 8766}).encode("utf-8"),
            )
            assert bad_code == 400, f"Expected 400 for non-Tailscale IP, got {bad_code}"
            ok_code, ok_resp = http_json(
                f"{base_url}/register-peer",
                test_token,
                method="POST",
                payload=json.dumps({"peer_ip": "100.64.0.42", "port": 8766}).encode("utf-8"),
            )
            assert ok_code == 200 and ok_resp.get("ok") and ok_resp.get("peer_ip") == "100.64.0.42"
            print("  [PASS] /register-peer accepts Tailscale 100.x IP and rejects non-Tailscale IP")
        finally:
            srv.shutdown()
            srv.server_close()

    print("[SELFTEST PASSED 100%]")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="Antigravity Chat & Repo Sync over Tailscale")
    parser.add_argument("--serve", action="store_true", help="Start receiver server bound to Tailscale IP")
    parser.add_argument("--wait-network", action="store_true", help="Wait up to 120s for Tailscale interface on --serve")
    parser.add_argument("--pair", nargs=2, metavar=("PEER_IP", "TOKEN"), help="Save peer IP/token and mutually register with peer")
    parser.add_argument("--install-autostart", action="store_true", help="Install user-session autostart (LaunchAgent / Startup folder)")
    parser.add_argument("--uninstall-autostart", action="store_true", help="Remove user-session autostart")
    parser.add_argument("--push", action="store_true", help="Push local chat to peer receiver")
    parser.add_argument("--pull", action="store_true", help="Pull remote chat from peer server")
    parser.add_argument("--selftest", action="store_true", help="Run automated local verification")
    parser.add_argument("--host", default=None, help="Bind host for --serve (defaults to Tailscale IP)")
    parser.add_argument("--peer", default=None, help="Peer Tailscale IP for --push/--pull")
    parser.add_argument("--port", type=int, default=DEFAULT_PORT, help=f"TCP port (default {DEFAULT_PORT})")
    parser.add_argument("--token", default=None, help="Pairing token")
    parser.add_argument("--cid", default=DEFAULT_CID, help=f"Conversation ID (default {DEFAULT_CID})")
    args = parser.parse_args()

    if args.selftest:
        return run_selftest()

    if args.uninstall_autostart:
        return uninstall_autostart()

    if args.pair:
        rc = do_pair_client(args.pair[0], args.pair[1], args.port)
        if rc != 0:
            return rc
        if args.install_autostart:
            return install_autostart(args.port)
        return 0

    if args.install_autostart:
        return install_autostart(args.port)

    if args.serve:
        return run_server_mode(args.host, args.port, DEFAULT_AGY_DIR, DEFAULT_REPO_DIR, wait_network=args.wait_network)

    if args.push or args.pull:
        cfg = load_config()
        peer_ip = args.peer or str(cfg.get("peer_ip", "")).strip()
        token = args.token or str(cfg.get("token", "")).strip()
        if not peer_ip or len(token) < 8:
            peer_ip, _, token = prompt_peer_and_token(cfg, force=not (peer_ip and token))
        else:
            cfg["peer_ip"] = peer_ip
            cfg["port"] = args.port
            cfg["token"] = token
            save_config(cfg)
        if args.push:
            return do_push_client(peer_ip, args.port, token, args.cid, DEFAULT_AGY_DIR)
        return do_pull_client(peer_ip, args.port, token, args.cid, DEFAULT_AGY_DIR, DEFAULT_REPO_DIR)

    return run_interactive_menu(DEFAULT_AGY_DIR, DEFAULT_REPO_DIR)


if __name__ == "__main__":
    sys.exit(main())
