"""Reference implementation of Wii U Cloud Sync protocol v1.

Provides deterministic save packaging/unpackaging between local Wii U / Cemu
directories and the normalized `save.zip` + `metadata.json` cloud format, plus
sync-state conflict detection across 3 user-assigned slots.
"""

from __future__ import annotations

import hashlib
import json
import re
import shutil
import zipfile
from dataclasses import dataclass
from datetime import datetime, timezone
from pathlib import Path, PurePosixPath
from typing import Literal

SCHEMA_VERSION = 1
VALID_SLOTS = (1, 2, 3)
TITLE_ID_RE = re.compile(r"^[0-9A-F]{16}$")
PERSISTENT_ID_RE = re.compile(r"^[0-9A-Fa-f]{8}$")
VALID_DEVICE_TYPES = ("wiiu_plugin", "wiiu_app", "windows_cemu", "android_cemu")

SyncDecision = Literal["up_to_date", "clean_upload", "clean_download", "conflict"]


@dataclass(frozen=True)
class PackedSave:
    """Result of packing a local save directory into protocol v1 artifacts."""

    zip_bytes: bytes
    metadata: dict
    sha256: str


def normalize_title_id(title_id: str) -> str:
    """Validate and normalize a 16-character uppercase Wii U Title ID."""
    cleaned = title_id.strip().upper()
    if not TITLE_ID_RE.match(cleaned):
        raise ValueError(f"Invalid Wii U Title ID: {title_id!r} (expected 16 hex chars)")
    return cleaned


def normalize_persistent_id(persistent_id: str) -> str:
    """Validate and normalize an 8-character hex PersistentId (e.g., 80000001)."""
    cleaned = persistent_id.strip().lower()
    if not PERSISTENT_ID_RE.match(cleaned):
        raise ValueError(f"Invalid PersistentId: {persistent_id!r} (expected 8 hex chars)")
    return cleaned


def validate_slot(slot: int) -> int:
    """Validate that a cloud save slot is within 1..3."""
    if slot not in VALID_SLOTS:
        raise ValueError(f"Invalid slot {slot!r}; expected one of {VALID_SLOTS}")
    return slot


def resolve_title_save_root(mlc_root: Path, title_id: str) -> Path:
    """Return `<mlc_root>/usr/save/<TitleID_High>/<TitleID_Low>`."""
    tid = normalize_title_id(title_id)
    return mlc_root / "usr" / "save" / tid[:8] / tid[8:]


def _iter_sorted_files(directory: Path) -> list[Path]:
    """Return all files under `directory` sorted deterministically by relative POSIX path."""
    if not directory.is_dir():
        return []
    files = [p for p in directory.rglob("*") if p.is_file()]
    files.sort(key=lambda p: p.relative_to(directory).as_posix())
    return files


def _write_dir_to_zip(zf: zipfile.ZipFile, source_dir: Path, zip_prefix: str) -> bool:
    """Write every file in `source_dir` under `zip_prefix` with fixed timestamps for determinism."""
    files = _iter_sorted_files(source_dir)
    for file_path in files:
        rel = file_path.relative_to(source_dir).as_posix()
        info = zipfile.ZipInfo(filename=f"{zip_prefix}/{rel}", date_time=(2020, 1, 1, 0, 0, 0))
        info.compress_type = zipfile.ZIP_DEFLATED
        zf.writestr(info, file_path.read_bytes())
    return len(files) > 0


def compute_local_save_sha256(
    mlc_root: Path,
    title_id: str,
    persistent_id: str,
) -> str | None:
    """Compute the deterministic SHA-256 of the local save payload, or None if missing."""
    zip_bytes, _, _ = _build_save_zip_bytes(mlc_root, title_id, persistent_id)
    if zip_bytes is None:
        return None
    return hashlib.sha256(zip_bytes).hexdigest()


def _build_save_zip_bytes(
    mlc_root: Path,
    title_id: str,
    persistent_id: str,
) -> tuple[bytes | None, bool, bool]:
    """Build deterministic `save.zip` bytes from a local Wii U / Cemu `mlc01` tree."""
    import io

    save_root = resolve_title_save_root(mlc_root, title_id)
    pid = normalize_persistent_id(persistent_id)
    user_dir = save_root / "user" / pid
    if not user_dir.is_dir() or not any(p.is_file() for p in user_dir.rglob("*")):
        return None, False, False

    buf = io.BytesIO()
    with zipfile.ZipFile(buf, mode="w", compression=zipfile.ZIP_DEFLATED) as zf:
        _write_dir_to_zip(zf, user_dir, "user_data")
        has_common = _write_dir_to_zip(zf, save_root / "common", "common")
        has_meta = _write_dir_to_zip(zf, save_root / "meta", "meta")

    return buf.getvalue(), has_common, has_meta


def pack_save(
    mlc_root: Path,
    title_id: str,
    persistent_id: str,
    slot: int,
    console_user_name: str,
    device_type: str,
    device_name: str,
    game_name: str = "",
    previous_revision: int = 0,
    updated_at: str | None = None,
) -> PackedSave:
    """Package a local save folder into `save.zip` bytes and protocol v1 `metadata.json`."""
    tid = normalize_title_id(title_id)
    pid = normalize_persistent_id(persistent_id)
    validate_slot(slot)
    if device_type not in VALID_DEVICE_TYPES:
        raise ValueError(f"Unsupported device_type {device_type!r}")
    if not console_user_name.strip():
        raise ValueError("console_user_name must not be empty")

    zip_bytes, has_common, has_meta = _build_save_zip_bytes(mlc_root, tid, pid)
    if zip_bytes is None:
        raise FileNotFoundError(
            f"No user save files found for title {tid} and PersistentId {pid} under {mlc_root}"
        )

    sha256 = hashlib.sha256(zip_bytes).hexdigest()
    timestamp = updated_at or datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")

    metadata = {
        "schema_version": SCHEMA_VERSION,
        "title_id": tid,
        "game_name": game_name,
        "slot": slot,
        "account": {
            "console_user_name": console_user_name.strip(),
            "source_persistent_id": pid,
        },
        "payload": {
            "filename": "save.zip",
            "sha256": sha256,
            "size_bytes": len(zip_bytes),
            "has_common": has_common,
            "has_meta": has_meta,
        },
        "origin": {
            "device_type": device_type,
            "device_name": device_name.strip() or device_type,
        },
        "updated_at": timestamp,
        "revision": max(1, previous_revision + 1),
    }
    return PackedSave(zip_bytes=zip_bytes, metadata=metadata, sha256=sha256)


def _validate_zip_member_path(member_name: str) -> tuple[str, PurePosixPath]:
    """Validate zip entry against zip-slip and map root segment (`user_data`, `common`, `meta`)."""
    pure = PurePosixPath(member_name)
    if pure.is_absolute() or ".." in pure.parts or "\\" in member_name:
        raise ValueError(f"Unsafe zip entry path: {member_name!r}")
    if len(pure.parts) < 2 or pure.parts[0] not in ("user_data", "common", "meta"):
        raise ValueError(f"Unexpected archive root in zip entry: {member_name!r}")
    return pure.parts[0], PurePosixPath(*pure.parts[1:])


def unpack_save(
    zip_bytes: bytes,
    metadata: dict,
    target_mlc_root: Path,
    target_persistent_id: str,
    backup_root: Path | None = None,
) -> Path | None:
    """Verify SHA-256 and extract `save.zip` into `target_mlc_root`, backing up existing files first."""
    import io

    if metadata.get("schema_version") != SCHEMA_VERSION:
        raise ValueError(f"Unsupported schema_version: {metadata.get('schema_version')!r}")

    tid = normalize_title_id(metadata["title_id"])
    target_pid = normalize_persistent_id(target_persistent_id)
    validate_slot(int(metadata["slot"]))

    expected_sha = metadata["payload"]["sha256"].lower()
    actual_sha = hashlib.sha256(zip_bytes).hexdigest()
    if actual_sha != expected_sha:
        raise ValueError(
            f"SHA-256 mismatch for {tid} slot {metadata['slot']}: "
            f"expected {expected_sha}, got {actual_sha}"
        )

    save_root = resolve_title_save_root(target_mlc_root, tid)
    target_user_dir = save_root / "user" / target_pid

    # Validate all entries in memory before touching the filesystem.
    extracted_files: list[tuple[Path, bytes]] = []
    with zipfile.ZipFile(io.BytesIO(zip_bytes), mode="r") as zf:
        for info in zf.infolist():
            if info.is_dir():
                continue
            section, rel = _validate_zip_member_path(info.filename)
            dest_base = target_user_dir if section == "user_data" else save_root / section
            extracted_files.append((dest_base / Path(*rel.parts), zf.read(info.filename)))

    if not any(path.is_relative_to(target_user_dir) for path, _ in extracted_files):
        raise ValueError("Archive contains no user_data files")

    backup_created: Path | None = None
    if backup_root is not None and save_root.exists():
        stamp = datetime.now(timezone.utc).strftime("%Y%m%dT%H%M%SZ")
        backup_created = backup_root / tid / f"{target_pid}_{stamp}"
        backup_created.mkdir(parents=True, exist_ok=True)
        for existing_name, existing_src in (
            ("user_data", target_user_dir),
            ("common", save_root / "common"),
            ("meta", save_root / "meta"),
        ):
            if existing_src.exists():
                shutil.copytree(existing_src, backup_created / existing_name)

    if target_user_dir.exists():
        shutil.rmtree(target_user_dir)

    for dest_path, content in extracted_files:
        dest_path.parent.mkdir(parents=True, exist_ok=True)
        dest_path.write_bytes(content)

    return backup_created


def decide_sync_action(
    local_sha256: str | None,
    remote_sha256: str | None,
    last_synced_sha256: str | None,
) -> SyncDecision:
    """Classify sync state between local save, cloud slot, and last synced baseline."""
    if local_sha256 is None and remote_sha256 is None:
        return "up_to_date"
    if local_sha256 == remote_sha256:
        return "up_to_date"
    if remote_sha256 is None:
        return "clean_upload"
    if local_sha256 is None:
        return "clean_download"

    if last_synced_sha256 is None:
        return "conflict"

    local_changed = local_sha256 != last_synced_sha256
    remote_changed = remote_sha256 != last_synced_sha256

    if local_changed and remote_changed:
        return "conflict"
    if local_changed:
        return "clean_upload"
    if remote_changed:
        return "clean_download"
    return "up_to_date"


def cloud_slot_paths(title_id: str, slot: int) -> tuple[str, str]:
    """Return canonical cloud relative paths `(zip_path, metadata_path)` for a slot."""
    tid = normalize_title_id(title_id)
    s = validate_slot(slot)
    base = f"WiiUCloudSync/v{SCHEMA_VERSION}/{tid}/slot_{s}"
    return f"{base}/save.zip", f"{base}/metadata.json"


def format_metadata_json(metadata: dict) -> str:
    """Serialize `metadata.json` consistently."""
    return json.dumps(metadata, indent=2, ensure_ascii=False) + "\n"
