"""Unit tests for the Wii U Cloud Sync v1 reference packager."""

from __future__ import annotations

import io
import json
import sys
import tempfile
import unittest
import zipfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from packager import (  # noqa: E402
    cloud_slot_paths,
    compute_local_save_sha256,
    decide_sync_action,
    format_metadata_json,
    pack_save,
    resolve_title_save_root,
    unpack_save,
)

BOTW_TITLE_ID = "00050000101C9400"


class PackagerTests(unittest.TestCase):
    def _create_sample_save(
        self,
        mlc_root: Path,
        title_id: str,
        persistent_id: str,
        progress_value: bytes = b"progress-v1",
        with_common: bool = False,
    ) -> Path:
        save_root = resolve_title_save_root(mlc_root, title_id)
        user_dir = save_root / "user" / persistent_id
        (user_dir / "0").mkdir(parents=True, exist_ok=True)
        (user_dir / "0" / "game_data.sav").write_bytes(progress_value)
        (save_root / "meta").mkdir(parents=True, exist_ok=True)
        (save_root / "meta" / "saveinfo.xml").write_text("<saveinfo/>", encoding="utf-8")
        if with_common:
            (save_root / "common").mkdir(parents=True, exist_ok=True)
            (save_root / "common" / "album.bin").write_bytes(b"shared-album")
        return save_root

    def test_pack_and_unpack_across_different_persistent_ids(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            tmp_path = Path(tmp)
            wiiu_mlc = tmp_path / "wiiu_mlc"
            cemu_mlc = tmp_path / "cemu_mlc"
            backups = tmp_path / "backups"

            self._create_sample_save(
                wiiu_mlc,
                BOTW_TITLE_ID,
                "80000002",
                progress_value=b"zelda-master-sword",
                with_common=True,
            )
            # Cemu already has an older save under 80000001 that should be backed up.
            self._create_sample_save(
                cemu_mlc,
                BOTW_TITLE_ID,
                "80000001",
                progress_value=b"old-cemu-save",
            )

            packed = pack_save(
                mlc_root=wiiu_mlc,
                title_id=BOTW_TITLE_ID,
                persistent_id="80000002",
                slot=2,
                console_user_name="Ana",
                device_type="wiiu_plugin",
                device_name="Wii U",
                game_name="Zelda BOTW",
                previous_revision=3,
            )

            self.assertEqual(packed.metadata["slot"], 2)
            self.assertEqual(packed.metadata["account"]["console_user_name"], "Ana")
            self.assertEqual(packed.metadata["revision"], 4)
            self.assertTrue(packed.metadata["payload"]["has_common"])
            self.assertTrue(packed.metadata["payload"]["has_meta"])

            parsed_json = json.loads(format_metadata_json(packed.metadata))
            backup_dir = unpack_save(
                zip_bytes=packed.zip_bytes,
                metadata=parsed_json,
                target_mlc_root=cemu_mlc,
                target_persistent_id="80000001",
                backup_root=backups,
            )

            restored_file = (
                resolve_title_save_root(cemu_mlc, BOTW_TITLE_ID)
                / "user"
                / "80000001"
                / "0"
                / "game_data.sav"
            )
            self.assertEqual(restored_file.read_bytes(), b"zelda-master-sword")
            self.assertEqual(
                (resolve_title_save_root(cemu_mlc, BOTW_TITLE_ID) / "common" / "album.bin").read_bytes(),
                b"shared-album",
            )
            self.assertIsNotNone(backup_dir)
            self.assertEqual(
                (backup_dir / "user_data" / "0" / "game_data.sav").read_bytes(),
                b"old-cemu-save",
            )

            # Deterministic SHA-256 matches on target after unpacking.
            cemu_sha = compute_local_save_sha256(cemu_mlc, BOTW_TITLE_ID, "80000001")
            self.assertEqual(cemu_sha, packed.sha256)

    def test_rejects_corrupted_payload_without_modifying_target(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            tmp_path = Path(tmp)
            wiiu_mlc = tmp_path / "wiiu_mlc"
            cemu_mlc = tmp_path / "cemu_mlc"

            self._create_sample_save(wiiu_mlc, BOTW_TITLE_ID, "80000001", b"clean")
            self._create_sample_save(cemu_mlc, BOTW_TITLE_ID, "80000001", b"must-stay-intact")

            packed = pack_save(
                mlc_root=wiiu_mlc,
                title_id=BOTW_TITLE_ID,
                persistent_id="80000001",
                slot=1,
                console_user_name="Guillermo",
                device_type="wiiu_app",
                device_name="Wii U",
            )
            corrupted_zip = packed.zip_bytes + b"tamper"

            with self.assertRaises(ValueError):
                unpack_save(corrupted_zip, packed.metadata, cemu_mlc, "80000001")

            target_file = (
                resolve_title_save_root(cemu_mlc, BOTW_TITLE_ID)
                / "user"
                / "80000001"
                / "0"
                / "game_data.sav"
            )
            self.assertEqual(target_file.read_bytes(), b"must-stay-intact")

    def test_rejects_zip_slip_entries(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            tmp_path = Path(tmp)
            buf = io.BytesIO()
            with zipfile.ZipFile(buf, "w", compression=zipfile.ZIP_DEFLATED) as zf:
                zf.writestr("user_data/../../evil.txt", b"pwn")
            zip_bytes = buf.getvalue()

            import hashlib

            metadata = {
                "schema_version": 1,
                "title_id": BOTW_TITLE_ID,
                "slot": 1,
                "payload": {"sha256": hashlib.sha256(zip_bytes).hexdigest()},
            }
            with self.assertRaises(ValueError):
                unpack_save(zip_bytes, metadata, tmp_path, "80000001")

    def test_sync_conflict_matrix(self) -> None:
        self.assertEqual(decide_sync_action("a", "a", "a"), "up_to_date")
        self.assertEqual(decide_sync_action("b", "a", "a"), "clean_upload")
        self.assertEqual(decide_sync_action("a", "b", "a"), "clean_download")
        self.assertEqual(decide_sync_action("b", "c", "a"), "conflict")
        self.assertEqual(decide_sync_action("a", "b", None), "conflict")
        self.assertEqual(decide_sync_action("a", None, None), "clean_upload")
        self.assertEqual(decide_sync_action(None, "b", None), "clean_download")

    def test_cloud_slot_paths_and_validation(self) -> None:
        zip_path, meta_path = cloud_slot_paths("00050000101c9400", 3)
        self.assertEqual(zip_path, "WiiUCloudSync/v1/00050000101C9400/slot_3/save.zip")
        self.assertEqual(meta_path, "WiiUCloudSync/v1/00050000101C9400/slot_3/metadata.json")
        with self.assertRaises(ValueError):
            cloud_slot_paths("00050000101C9400", 4)
        with self.assertRaises(ValueError):
            cloud_slot_paths("INVALID", 1)


if __name__ == "__main__":
    unittest.main()
