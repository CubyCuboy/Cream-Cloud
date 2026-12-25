"""Synthetic publisher checks. No production key, token, network or packages."""
import copy
import hashlib
import json
from pathlib import Path
import tempfile
import unittest

from cryptography.hazmat.primitives import serialization
from cryptography.hazmat.primitives.asymmetric import rsa, padding
from cryptography.hazmat.primitives import hashes

import publish_update_catalog as pub


def asset(tag, name, size=128, digest="a"*64):
    return {"name": name, "size": size, "digest": "sha256:" + digest,
            "browser_download_url": pub.ASSETS + tag + "/" + name, "state": "uploaded"}


def release(tag, files, *, draft=False, prerelease=False):
    return {"tag_name": tag, "draft": draft, "prerelease": prerelease,
            "body": "Versión pública – más información",
            "published_at": "2026-01-01T00:00:00Z", "assets": files}


def wiiu(version, **flags):
    tag = "wiiu-v" + version
    return release(tag, [asset(tag, "Cream-Cloud-WiiU-" + version + ".wuhb")], **flags)


def companion(target, version, build, *, tag=pub.PREVIEW):
    extension = "apk" if target == "android" else "msi"
    return {"tag": tag, "version": version, "build": build, "label": version + " Fix 1",
            "file": f"CreamCloud-{target}-{version}.{extension}", "notes": "Prueba de café\nSigue",
            "sha256": "a"*64, "bytes": 128}


def legacy_text(current, historic):
    def lines(prefix, item):
        fields = {k:v for k,v in item.items() if k != "tag"}
        return [prefix + k + "=" + str(v).replace("\\","\\\\").replace(" ","\\ ").replace("\n","\\n") for k,v in fields.items()]
    return ("\n".join(["schema=1", *lines("android.",current), "android.history.count=1",
                       *lines("android.history.1.",historic)])+"\n").encode("utf-8")


class PublisherTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        # New test-only key per invocation. Private bytes remain in tempfile.
        cls.private = rsa.generate_private_key(public_exponent=65537,key_size=3072)
        der = cls.private.public_key().public_bytes(serialization.Encoding.DER,
                                                     serialization.PublicFormat.SubjectPublicKeyInfo)
        cls.public = {"alg":"RS256","keyId":hashlib.sha256(der).hexdigest(),
                      "publicKeySpkiBase64":pub.b64(der)}

    def setUp(self):
        self.current = companion("android", "1.0.8", 8)
        self.historic = companion("android", "1.0.7", 7)
        self.legacy = legacy_text(self.current,self.historic)
        self.snapshot = {"repository":pub.REPO,"releases":[
            wiiu("0.9.9-fix3"), wiiu("0.10.0"), wiiu("0.10.0-fix4"),
            wiiu("9.0.0", draft=True), wiiu("9.0.1",prerelease=True),
            release("wiiu-v0.9.1", [asset("wiiu-v0.9.1", "old.zip")]),
            release(pub.PREVIEW, [
                asset(pub.PREVIEW, self.current["file"]), asset(pub.PREVIEW,self.historic["file"]),
                asset(pub.PREVIEW, "creamcloud-updates.properties",len(self.legacy),
                      hashlib.sha256(self.legacy).hexdigest())], prerelease=True)]}
        self.legacy_parsed = pub.parse_properties(self.legacy)
        self.future = {"android":[], "windows":[]}

    def channels(self, previous=None):
        return pub.catalog_from_sources(self.snapshot,self.legacy_parsed,self.future,previous)

    def payload(self, sequence=1, previous=None):
        return {"schema":1, "sequence":sequence, "publishedAt":1767225600,
                "channels":self.channels(previous)}

    def test_catalog_contents_order_and_determinism(self):
        payload = self.payload()
        self.assertEqual([x["tag_name"] for x in payload["channels"]["wiiu"]],
                         ["wiiu-v0.10.0-fix4","wiiu-v0.10.0","wiiu-v0.9.9-fix3"])
        self.assertEqual([x["build"] for x in payload["channels"]["android"]],[7,8])
        self.assertEqual(payload["channels"]["android"][0]["notes"],self.historic["notes"])
        sign = pub.sign_payload(payload,self.public,self.private)
        self.assertEqual(sign,pub.sign_payload(payload,self.public,self.private))
        self.assertEqual(payload,pub.verify_envelope(sign,self.public))

    def test_tamper_header_signature_and_payload(self):
        obj = json.loads(pub.sign_payload(self.payload(),self.public,self.private))
        for name,value in (("keyId","0"*64),("alg","none"),("schema",True), ("signature",pub.b64(bytes(384)))):
            with self.subTest(name=name), self.assertRaises(ValueError):
                pub.verify_envelope(pub.canonical({**obj,name:value}),self.public)
        changed = self.payload(2)
        with self.assertRaises(ValueError):
            pub.verify_envelope(pub.canonical({**obj,"payload":pub.b64(pub.canonical(changed))}),self.public)
        with self.assertRaises(ValueError):
            pub.verify_envelope(pub.canonical({**obj,"signature":obj["signature"]+"="}),self.public)

    def test_payload_schema_order_sizes_and_duplicates(self):
        invalid = []
        for edit in [
            lambda x:x["channels"]["android"].reverse(),
            lambda x:x["channels"]["wiiu"].reverse(),
            lambda x:x["channels"]["wiiu"][0]["assets"][0].update(size=192*1024*1024+1),
            lambda x:x["channels"]["android"][0].update(bytes=1073741825),
            lambda x:x["channels"]["android"][0].update(file="../foo.apk"),
            lambda x:x["channels"]["android"][1].update(build=7),
            lambda x:x["channels"]["android"][0].update(tag="wrong-repo"),
            lambda x:x["channels"]["wiiu"][0].update(draft=True),
            lambda x:x["channels"]["wiiu"][0]["assets"][0].update(browser_download_url="https://evil.test"),
            lambda x:x.update(sequence=2147483648),
            lambda x:x["channels"].update(debug=[]),
            lambda x:x["channels"]["wiiu"].append(x["channels"]["wiiu"][0]),
            lambda x:x["channels"]["android"][0].update(notes="-----BEGIN PRIVATE KEY-----"),
        ]:
            obj = self.payload()
            edit(obj)
            invalid.append(obj)
        for obj in invalid:
            with self.assertRaises(ValueError):
                pub.sign_payload(obj,self.public,self.private)

    def test_stable_explicit_future_companion_tag(self):
        tag = "android-windows-v1.1.0"
        entry = companion("windows","1.1.0",1001000,tag=tag)
        self.future["windows"].append(entry)
        rel = release(tag,[asset(tag,entry["file"])])
        self.snapshot["releases"].append(rel)
        self.assertEqual(self.channels()["windows"],[entry])
        for key,value in [("prerelease",True),("draft",True),("published_at",None)]:
            with self.subTest(key=key), self.assertRaises(ValueError):
                self.snapshot["releases"][-1] = {**rel,key:value}
                self.channels()
        self.snapshot["releases"][-1] = rel
        entry["build"]=1001001
        with self.assertRaises(ValueError):
            self.channels()

    def add_bridge(self, target, entry, **stable_changes):
        """Two public releases must independently verify their asset copies."""
        preview = next(r for r in self.snapshot["releases"] if r["tag_name"] == pub.PREVIEW)
        if not any(a["name"] == entry["file"] for a in preview["assets"]):
            preview["assets"].append(asset(pub.PREVIEW, entry["file"], entry["bytes"], entry["sha256"]))
        if entry not in self.legacy_parsed[target]:
            self.legacy_parsed[target].append(entry)
        stable = {**entry, **stable_changes}
        stable["tag"] = "android-windows-v" + stable["version"]
        self.future[target].append(stable)
        rel = next((r for r in self.snapshot["releases"] if r["tag_name"] == stable["tag"]), None)
        if rel is None:
            rel = release(stable["tag"], [])
            self.snapshot["releases"].append(rel)
        rel["assets"].append(asset(stable["tag"],stable["file"],stable["bytes"],stable["sha256"]))
        return stable

    def test_exact_bridge_prefers_stable_only_for_new_builds(self):
        previous_raw = pub.sign_payload(self.payload(),self.public,self.private)
        previous = pub.verify_envelope(previous_raw,self.public)
        old_stable = self.add_bridge("android",self.current)
        new_android = companion("android","1.1.0",12)
        new_windows = companion("windows","1.1.0",1001000)
        stable_a = self.add_bridge("android",new_android)
        stable_w = self.add_bridge("windows",new_windows)
        self.assertEqual(self.channels()["android"],[self.historic,old_stable,stable_a])
        seq2=pub.verify_envelope(pub.sign_payload(self.payload(2,previous),self.public,self.private),self.public)
        self.assertEqual(seq2["channels"]["android"],[self.historic,self.current,stable_a])
        self.assertEqual(seq2["channels"]["windows"],[stable_w])
        # No stable descriptor in the next run: preserve the previous signed
        # stable source while the legacy manifest still names its exact mirror.
        self.future={"android":[],"windows":[]}
        seq3=pub.verify_envelope(pub.sign_payload(self.payload(3,seq2),self.public,self.private),self.public)
        self.assertEqual(seq3["channels"],seq2["channels"])
        self.assertGreater(seq3["sequence"],seq2["sequence"])

    def test_bridge_exact_fields_or_reject_even_when_both_assets_verify(self):
        for field,value in [("version","1.0.9"),("file","alternate.apk"),("bytes",129),
                            ("sha256","b"*64),("label","Changed"),("notes","Different notes"),
                            ("build",9)]:
            self.setUp()
            stable=self.add_bridge("android",self.current,**{field:value})
            pub.verify_companion_asset(stable,pub.indexed_releases(self.snapshot))
            with self.subTest(field=field), self.assertRaises(ValueError):
                self.channels()

    def test_same_tag_conflict_and_duplicate_input(self):
        previous=self.payload()
        self.legacy_parsed["android"][0]={**self.current,"notes":"Changed"}
        with self.assertRaises(ValueError):
            self.channels(previous)
        self.setUp()
        self.legacy_parsed["android"].append(self.current)
        with self.assertRaises(ValueError):
            self.channels()
        self.setUp()
        stable=self.add_bridge("android",self.current)
        self.future["android"].append(stable)
        with self.assertRaises(ValueError):
            self.channels()
        self.setUp()
        self.future["android"].append(self.current)
        with self.assertRaisesRegex(ValueError,"not a preview/stable alias"):
            self.channels()

    def test_bridge_both_assets_must_be_published_and_same_data(self):
        for tag_type in ("preview","stable"):
            self.setUp()
            stable=self.add_bridge("android",self.current)
            tag=pub.PREVIEW if tag_type=="preview" else stable["tag"]
            indexed=pub.indexed_releases(self.snapshot)
            chosen=pub.matching_asset(indexed[tag],self.current["file"])
            chosen["digest"]="sha256:"+"b"*64
            with self.subTest(tag=tag), self.assertRaises(ValueError):
                self.channels()

    def test_missing_previously_signed_asset_cannot_rebind_to_alias(self):
        previous=self.payload()
        self.add_bridge("android",self.current)
        preview=next(r for r in self.snapshot["releases"] if r["tag_name"]==pub.PREVIEW)
        preview["assets"]=[a for a in preview["assets"] if a["name"]!=self.current["file"]]
        self.legacy_parsed["android"].remove(self.current)
        with self.assertRaisesRegex(ValueError,"Previously signed source asset"):
            self.channels(previous)
        self.setUp()
        stable=self.add_bridge("android",self.current)
        previous=self.payload()
        self.future["android"].clear()
        self.snapshot["releases"]=[r for r in self.snapshot["releases"] if r["tag_name"]!=stable["tag"]]
        with self.assertRaisesRegex(ValueError,"Previously signed source asset"):
            self.channels(previous)

    def test_exact_live_metadata(self):
        for field,value in [("digest",None),("digest","sha256:"+"b"*64),("size",129),
                            ("state","new"),("browser_download_url",pub.ASSETS+"other-repo/foo.apk")]:
            with self.subTest(field=field), self.assertRaises(ValueError):
                altered = copy.deepcopy(self.snapshot)
                altered["releases"][-1]["assets"][0][field]=value
                pub.catalog_from_sources(altered,self.legacy_parsed,self.future,None)
        self.snapshot["releases"][-1]["assets"].append(self.snapshot["releases"][-1]["assets"][0])
        with self.assertRaises(ValueError):
            self.channels()

    def test_prior_history_preserved_only_if_currently_available(self):
        previous = self.payload()
        self.legacy_parsed["android"].pop()
        self.assertEqual(len(self.channels(previous)["android"]),2)
        self.snapshot["releases"][-1]["assets"].pop(1)
        self.assertEqual(len(self.channels(previous)["android"]),1)
        self.snapshot["releases"][0]["assets"][0]["digest"]="sha256:"+"c"*64
        with self.assertRaises(ValueError):
            self.channels(previous)

    def test_cli_sequence_and_exact_properties(self):
        with tempfile.TemporaryDirectory() as directory:
            p=Path(directory)
            (p/"public.json").write_bytes(pub.canonical(self.public))
            (p/"private.test").write_bytes(self.private.private_bytes(serialization.Encoding.PEM,
                        serialization.PrivateFormat.PKCS8,serialization.NoEncryption()))
            (p/"snapshot.json").write_bytes(pub.canonical(self.snapshot))
            (p/"legacy.properties").write_bytes(self.legacy)
            def args(output, sequence, previous=None):
                return ["build","--releases",str(p/"snapshot.json"),"--legacy",str(p/"legacy.properties"),
                        "--public-key",str(p/"public.json"),"--private-key",str(p/"private.test"),
                        "--output",str(p/output),"--sequence",str(sequence),"--published-at","1767225600"] + (
                        ["--previous",str(p/previous)] if previous else ["--initial"])
            def reject(*cli):
                with self.assertRaises(SystemExit) as ex:
                    pub.main(list(cli))
                self.assertEqual(ex.exception.code,2)
            reject(*args("bad.json",2))
            self.assertEqual(pub.main(args("one.json",1)),0)
            reject(*args("replay.json",1,"one.json"))
            self.assertEqual(pub.main(args("two.json",2,"one.json")),0)
            reject(*args("one.json",1))
            (p/"legacy.properties").write_bytes(self.legacy+b"\n")
            reject(*args("badlegacy.json",3,"two.json"))
            self.assertFalse((p/"badlegacy.json").exists())
            self.assertNotIn(b"PRIVATE KEY",(p/"two.json").read_bytes())
            self.assertEqual(pub.main(["verify","--envelope",str(p/"two.json"),"--public-key",str(p/"public.json")]),0)

    def test_legacy_duplicates_bad_numbers_and_text_bounds(self):
        for invalid in (self.legacy+b"android.build=9\n", self.legacy.replace(b"android.bytes=128",b"android.bytes=-2"),
                        self.legacy.replace(b"schema=1",b"schema=2"),self.legacy+b"unknown=7\n"):
            with self.assertRaises(ValueError):
                pub.parse_properties(invalid)
        with self.assertRaises(ValueError):
            pub.parse_json(b'{"schema":1,"schema":1}')

    def test_retention_bounds(self):
        self.snapshot["releases"].extend(wiiu(f"1.0.{idx}") for idx in range(40))
        for idx in range(3,25):
            version=f"1.2.{idx}"
            tag="android-windows-v"+version
            entry=companion("android",version,100+idx,tag=tag)
            self.future["android"].append(entry)
            self.snapshot["releases"].append(release(tag,[asset(tag,entry["file"])]))
        channels=self.channels()
        self.assertEqual(len(channels["wiiu"]),30)
        self.assertEqual(channels["wiiu"][0]["tag_name"],"wiiu-v1.0.39")
        self.assertEqual(len(channels["android"]),21)
        self.assertEqual(channels["android"][-1]["build"],124)

    def test_signed_but_malformed_json_rejected(self):
        payload = pub.canonical(self.payload()).replace(b'"schema":1,',b'"schema":1,"schema":1,')
        forged = pub.canonical({"schema":1,"alg":"RS256","keyId":self.public["keyId"],
            "payload":pub.b64(payload),"signature":pub.b64(self.private.sign(payload,padding.PKCS1v15(),hashes.SHA256()))})
        with self.assertRaises(ValueError):
            pub.verify_envelope(forged,self.public)
        with self.assertRaises(ValueError):
            pub.verify_envelope(b" "*(pub.MAX_ENVELOPE+1),self.public)


if __name__ == "__main__":
    unittest.main()
