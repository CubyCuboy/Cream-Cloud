"""Build/verify a signed, public CreamCloud update catalog; never upload anything."""
import argparse
import base64
import binascii
import hashlib
from datetime import datetime
import json
import os
from pathlib import Path
import re
import time
import urllib.error
import urllib.request

from cryptography.exceptions import InvalidSignature, UnsupportedAlgorithm
from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import padding, rsa

REPO = "CubyCuboy/Cream-Cloud"
ASSETS = f"https://github.com/{REPO}/releases/download/"
PREVIEW = "creamcloud-preview"
MAX_ENVELOPE = 512 * 1024
MAX_DATA = 16 * 1024 * 1024
MAX_SEQ = 2147483647
MAX_COMPANION_BYTES = 1073741824
MAX_WIIU_BYTES = 192 * 1024 * 1024
HEX = re.compile(r"[0-9a-f]{64}")
PART = r"(?:0|[1-9][0-9]{0,7})"
WIIU_VERSION = re.compile(rf"({PART})\.({PART})\.({PART})(?:-fix([1-9][0-9]{{0,2}}))?")
VERSION = re.compile(r"[0-9]+\.[0-9]+(?:\.[0-9]+)?")
COMPANION_TAG = re.compile(r"android-windows-v(?:0|[1-9][0-9]*)\.(?:0|[1-9][0-9]*)\.(?:0|[1-9][0-9]*)")
SECRET = re.compile(r"-----BEGIN [^\r\n]*PRIVATE KEY-----|(?:gh[pousr]_|github_pat_)[A-Za-z0-9_]{20,}", re.IGNORECASE)
CHANNELS = ("android", "windows")
KEY_FIELDS = {"keyId", "alg", "publicKeySpkiBase64"}
COMPANION_FIELDS = {"version", "build", "label", "notes", "file", "bytes", "sha256", "tag"}
WIIU_FIELDS = {"tag_name", "draft", "prerelease", "body", "assets"}
ASSET_FIELDS = {"name", "size", "digest", "browser_download_url"}


class CatalogError(ValueError):
    pass


def require(condition, message):
    if not condition:
        raise CatalogError(message)


def strict_object(pairs):
    value = {}
    for key, item in pairs:
        require(key not in value, "Duplicate JSON member")
        value[key] = item
    return value


def parse_json(raw):
    def fail(_):
        raise CatalogError("Non-finite JSON number")
    return json.loads(raw.decode("utf-8", "strict"), object_pairs_hook=strict_object,
                      parse_constant=fail)


def canonical(obj):
    return json.dumps(obj, ensure_ascii=False, sort_keys=True, separators=(",", ":"),
                      allow_nan=False).encode("utf-8")


def read_limited(path, size):
    with path.open("rb") as stream:
        data = stream.read(size + 1)
    require(len(data) <= size, "Input exceeds byte limit")
    return data


def input_json(path):
    return parse_json(read_limited(path, MAX_DATA))


def write_new(path, data):
    # Never overwrite an already published envelope/key; remove output if interrupted.
    require(len(data) <= MAX_DATA, "Output exceeds byte limit")
    require(not SECRET.search(data.decode("utf-8")), "Private credential marker in output")
    created = False
    try:
        with path.open("xb") as stream:
            created = True
            stream.write(data)
            stream.flush()
            os.fsync(stream.fileno())
    except BaseException:
        if created:
            path.unlink(missing_ok=True)
        raise


def integer(value, low, high):
    return type(value) is int and low <= value <= high


def valid_text(text, maximum):
    require(isinstance(text, str), "Missing text field")
    require(len(text.encode("utf-8", "strict")) <= maximum, "Text field exceeds byte limit")
    require(not any(ord(c) < 32 and c not in "\n\r\t" for c in text), "Invalid text character")
    require(not SECRET.search(text), "Private credential marker in text")
    return text


def exact_fields(obj, keys):
    require(isinstance(obj, dict) and set(obj) == keys, "Unexpected or missing object fields")


def safe_filename(name, extension):
    require(isinstance(name, str) and re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9._-]{0,90}\." + extension, name)
            and ".." not in name, "Invalid asset filename")
    return name


def wiiu_version(tag):
    require(isinstance(tag, str) and tag.startswith("wiiu-v"), "Invalid Wii U tag")
    match = WIIU_VERSION.fullmatch(tag[6:])
    require(match is not None and len(tag[6:]) < 32, "Invalid Wii U version")
    return tuple(int(n or 0) for n in match.groups())


def clean_digest(digest):
    require(isinstance(digest, str) and re.fullmatch(r"sha256:[0-9a-fA-F]{64}", digest),
            "Missing or invalid GitHub SHA-256 digest")
    return digest.lower()


def clean_asset(asset, tag, file_name, low, high):
    require(isinstance(asset, dict) and asset.get("name") == file_name, "Asset name mismatch")
    require(integer(asset.get("size"), low, high), "Invalid asset size")
    require(asset.get("browser_download_url") == ASSETS + tag + "/" + file_name, "Unexpected asset URL")
    require(asset.get("state", "uploaded") == "uploaded", "Asset is not published")
    return {"name": file_name, "size": asset["size"], "digest": clean_digest(asset.get("digest")),
            "browser_download_url": asset["browser_download_url"]}


def source_release(releases, tag):
    result = releases.get(tag)
    require(result is not None and result.get("draft") is False and result.get("published_at"),
            "Referenced release not published")
    require(tag == PREVIEW or result.get("prerelease") is False, "Referenced release is a prerelease")
    return result


def valid_publication_date(value):
    if not isinstance(value, str) or not re.fullmatch(r"[0-9]{4}-[0-9]{2}-[0-9]{2}T[0-9]{2}:[0-9]{2}:[0-9]{2}Z", value):
        return False
    try:
        datetime.strptime(value, "%Y-%m-%dT%H:%M:%SZ")
        return True
    except ValueError:
        return False


def indexed_releases(snapshot):
    exact_fields(snapshot, {"repository", "releases"})
    require(snapshot["repository"] == REPO and isinstance(snapshot["releases"], list),
            "Invalid repository snapshot")
    result = {}
    require(len(snapshot["releases"]) <= 5000, "Too many source releases")
    for release in snapshot["releases"]:
        require(isinstance(release, dict), "Malformed release")
        draft, prerelease = release.get("draft"), release.get("prerelease")
        require(type(draft) is bool and type(prerelease) is bool, "Missing release flags")
        if draft or not release.get("published_at"):
            continue
        require(valid_publication_date(release["published_at"]), "Invalid publication date")
        tag = release.get("tag_name")
        require(isinstance(tag, str) and tag and tag not in result, "Duplicate or missing release tag")
        require(isinstance(release.get("assets"), list), "Missing release assets")
        names = set()
        for asset in release["assets"]:
            require(isinstance(asset, dict) and isinstance(asset.get("name"), str), "Malformed asset")
            require(asset["name"] not in names, "Duplicate release asset")
            names.add(asset["name"])
        result[tag] = release
    return result


def matching_asset(release, name):
    return next((asset for asset in release["assets"] if asset["name"] == name), None)


def published_asset(asset, tag, file_name, low, high):
    require(isinstance(asset, dict) and asset.get("state") == "uploaded",
            "Source asset is not confirmed uploaded")
    return clean_asset(asset, tag, file_name, low, high)


def discover_wiiu(releases):
    items = []
    for tag, release in releases.items():
        if not tag.startswith("wiiu-v") or release["prerelease"]:
            continue
        # Old noncanonical version tags and releases lacking the exact self-updater
        # WUHB are historical only; malformed version identities cannot be emitted.
        if not WIIU_VERSION.fullmatch(tag[6:]):
            continue
        wiiu_version(tag)
        name = "Cream-Cloud-WiiU-" + tag[6:] + ".wuhb"
        candidate = matching_asset(release, name)
        if candidate is None:
            continue
        items.append({"tag_name": tag, "draft": False, "prerelease": False,
                      "body": valid_text(release.get("body") or "", 16384),
                      "assets": [published_asset(candidate, tag, name, 64, MAX_WIIU_BYTES)]})
    return sorted(items, key=lambda item: wiiu_version(item["tag_name"]), reverse=True)[:30]


def properties_unescape(text):
    # Java Properties syntax: generated files are single physical lines with escaped
    # spaces and controls. Continue to accept standard Unicode escapes.
    token = []
    i = 0
    while i < len(text):
        char = text[i]
        i += 1
        if char == "\\":
            require(i < len(text), "Unsupported properties continuation")
            char = text[i]
            i += 1
            if char == "u":
                require(re.fullmatch(r"[0-9a-fA-F]{4}", text[i:i+4]), "Invalid Unicode escape")
                token.append(chr(int(text[i:i+4], 16)))
                i += 4
                continue
            char = {"t": "\t", "r": "\r", "n": "\n", "f": "\f"}.get(char, char)
        token.append(char)
    return "".join(token).encode("utf-16-le", "surrogatepass").decode("utf-16-le")


def parse_properties(raw):
    require(len(raw) <= 32768, "Legacy manifest exceeds 32 KiB")
    props = {}
    for line in raw.decode("utf-8", "strict").splitlines():
        if not line.strip() or line.lstrip().startswith(("#", "!")):
            continue
        key, delim, value = line.partition("=")
        require(delim and re.fullmatch(r"[a-z0-9_.]+", key) and key not in props,
                "Malformed or duplicate legacy property")
        props[key] = properties_unescape(value)
    require(props.pop("schema", None) == "1", "Unsupported legacy properties schema")
    result = {target: [] for target in CHANNELS}
    for target in CHANNELS:
        key = target + "."
        if not any(n.startswith(key) for n in props):
            continue
        count = parse_integer(props.pop(key + "history.count", "0"), 0, 20)
        for prefix in [key] + [key + f"history.{i}." for i in range(1, count+1)]:
            entry = {f: props.pop(prefix+f, None) for f in COMPANION_FIELDS - {"tag"}}
            entry["tag"] = PREVIEW
            entry["label"] = entry["label"] if entry["label"] is not None else entry["version"]
            entry["notes"] = entry["notes"] if entry["notes"] is not None else ""
            entry["build"] = parse_integer(entry["build"], 1, MAX_SEQ)
            entry["bytes"] = parse_integer(entry["bytes"], 1, MAX_COMPANION_BYTES)
            result[target].append(validate_companion(entry, target))
        require(all(e["build"] < result[target][0]["build"] for e in result[target][1:]),
                "Legacy history is not older than current build")
        require(len({e["build"] for e in result[target]}) == len(result[target]), "Duplicate legacy build")
    require(not props, "Unrecognized or incomplete legacy properties")
    return result


def parse_integer(text, low, high):
    require(isinstance(text, str) and re.fullmatch(r"[0-9]{1,12}", text), "Invalid integer")
    value = int(text)
    require(integer(value, low, high), "Integer out of range")
    return value


def validate_companion(entry, target):
    exact_fields(entry, COMPANION_FIELDS)
    version = entry["version"]
    require(isinstance(version, str) and len(version) <= 32 and VERSION.fullmatch(version),
            "Invalid companion version")
    build = entry["build"]
    require(integer(build, 1, MAX_SEQ), "Invalid companion build")
    if target == "windows":
        parts = [int(part) for part in version.split(".")]
        require(len(parts) == 3 and all(part <= 999 for part in parts)
                and sum(p*w for p,w in zip(parts, [1000000, 1000, 1])) == build,
                "Windows build does not match MSI version")
    tag = entry["tag"]
    require(isinstance(tag, str) and (tag == PREVIEW or
            (COMPANION_TAG.fullmatch(tag) and tag == "android-windows-v" + version)),
            "Invalid companion release tag")
    require(isinstance(entry["label"], str) and re.fullmatch(r"[A-Za-z0-9 ._-]{1,48}", entry["label"]),
            "Invalid companion display label")
    # Legacy JVM clients impose a 4000-character notes limit; byte cap bounds JSON.
    notes = valid_text(entry["notes"], 12000)
    require(len(notes.encode("utf-16-le")) // 2 <= 4000, "Companion notes exceed 4000 characters")
    safe_filename(entry["file"], {"android": "apk", "windows": "msi"}[target])
    require(integer(entry["bytes"], 1, MAX_COMPANION_BYTES), "Invalid companion asset size")
    require(isinstance(entry["sha256"], str) and re.fullmatch(r"[0-9a-fA-F]{64}", entry["sha256"]),
            "Missing or invalid companion digest")
    return {**entry, "sha256": entry["sha256"].lower()}


def verify_companion_asset(entry, releases):
    release = source_release(releases, entry["tag"])
    candidate = matching_asset(release, entry["file"])
    asset = published_asset(candidate, entry["tag"], entry["file"], 1, MAX_COMPANION_BYTES)
    require((asset["size"], asset["digest"]) == (entry["bytes"], "sha256:" + entry["sha256"]),
            "Companion descriptor disagrees with published GitHub asset metadata")


def catalog_from_sources(snapshot, legacy, future, previous):
    releases = indexed_releases(snapshot)
    channels = {"wiiu": discover_wiiu(releases), **{x: [] for x in CHANNELS}}
    if future is None:
        future = {x: [] for x in CHANNELS}
    exact_fields(future, set(CHANNELS))
    for target in CHANNELS:
        require(isinstance(future[target], list), "Malformed companion descriptor list")
        by_build = {}
        identities = {}
        # Keep the signed identity even when its source was removed. Missing
        # assets stay out of the new catalog; a newly offered alias cannot
        # silently change the previous signed URL for the same build.
        prior = {e["build"]: e for e in previous["channels"][target]} if previous else {}
        filenames = {}
        def record_identity(entry):
            build, tag, name = entry["build"], entry["tag"], entry["file"]
            identity = tag, name
            require(identity not in identities or identities[identity] == build,
                    "One published asset assigned to multiple builds")
            named = filenames.setdefault(name, {})
            # Preview and stable may alias one versioned filename only for
            # this exact build. Do not disguise a build change by changing tags.
            for other, assigned in named.items():
                if other != tag and PREVIEW in (other, tag):
                    require(assigned == build, "Preview/stable asset assigned to different builds")
            identities[identity] = build
            named[tag] = build

        def add(entry):
            build = entry["build"]
            signed = prior.get(build)
            existing = signed or by_build.get(build)
            if existing is not None:
                require(all(existing[k] == entry[k] for k in COMPANION_FIELDS - {"tag"}),
                        "Conflicting descriptor for same build")
                if existing["tag"] != entry["tag"]:
                    require({existing["tag"], entry["tag"]} == {PREVIEW, "android-windows-v" + entry["version"]},
                            "Conflicting release identity for same build")
            record_identity(entry)
            if signed is not None:
                # The prior entry itself is inserted only after its asset has
                # been reverified below. If its source vanished, a matching
                # alternate tag is insufficient to rebind an already signed URL.
                require(build in by_build, "Previously signed source asset is no longer available")
                return
            # A build entering the signed channel for the first time may have
            # two independently verified copies. Prefer the official stable tag.
            if existing is None or existing["tag"] == PREVIEW:
                by_build[build] = entry

        # Keep verified prior descriptors while the originally signed assets
        # remain published, and reserve their identities even if unavailable.
        for entry in prior.values():
            record_identity(entry)
            release = releases.get(entry["tag"])
            if not release or not matching_asset(release, entry["file"]):
                continue
            verify_companion_asset(entry, releases)
            by_build[entry["build"]] = entry
        input_builds = {}
        for collection in (legacy[target], future[target]):
            seen = set()
            for raw in collection:
                entry = validate_companion(raw, target)
                require(entry["build"] not in seen, "Duplicate input companion build")
                seen.add(entry["build"])
                other = input_builds.get(entry["build"])
                if other is not None:
                    require({other, entry["tag"]} == {PREVIEW, "android-windows-v" + entry["version"]},
                            "Duplicate build is not a preview/stable alias")
                input_builds[entry["build"]] = entry["tag"]
                verify_companion_asset(entry, releases)
                add(entry)
        channels[target] = sorted(by_build.values(), key=lambda e: e["build"])[-21:]
    if previous:
        # A compatible exact stable Wii U tag is immutable for updater purposes.
        prior = {r["tag_name"]: r["assets"] for r in previous["channels"]["wiiu"]}
        for item in channels["wiiu"]:
            if item["tag_name"] in prior:
                require(item["assets"] == prior[item["tag_name"]],
                        "A previously signed Wii U asset has changed; publish a new tag instead")
    return channels


def b64(raw):
    return base64.b64encode(raw).decode("ascii")


def unb64(value):
    require(isinstance(value, str), "Invalid base64 type")
    try:
        data = base64.b64decode(value, validate=True)
    except (ValueError, binascii.Error):
        raise CatalogError("Invalid base64 encoding") from None
    require(b64(data) == value, "Noncanonical base64 encoding")
    return data


def load_public(obj):
    exact_fields(obj, KEY_FIELDS)
    require(obj["alg"] == "RS256" and isinstance(obj["keyId"], str) and HEX.fullmatch(obj["keyId"]),
            "Invalid public key descriptor")
    der = unb64(obj["publicKeySpkiBase64"])
    require(hashlib.sha256(der).hexdigest() == obj["keyId"], "Public-key fingerprint mismatch")
    key = serialization.load_der_public_key(der)
    require(isinstance(key, rsa.RSAPublicKey) and key.key_size == 3072
            and key.public_numbers().e == 65537, "Expected RSA3072/e65537 public key")
    require(key.public_bytes(serialization.Encoding.DER, serialization.PublicFormat.SubjectPublicKeyInfo) == der,
            "Invalid SPKI format")
    return key


def validate_payload(payload):
    exact_fields(payload, {"schema", "sequence", "publishedAt", "channels"})
    require(type(payload["schema"]) is int and payload["schema"] == 1
            and integer(payload["sequence"], 1, MAX_SEQ)
            and integer(payload["publishedAt"], 1, 253402300799), "Invalid payload header")
    channels = payload["channels"]
    exact_fields(channels, {"wiiu", *CHANNELS})
    require(isinstance(channels["wiiu"], list) and len(channels["wiiu"]) <= 30, "Invalid Wii U channel")
    tags = set()
    last_version = None
    for entry in channels["wiiu"]:
        exact_fields(entry, WIIU_FIELDS)
        tag = entry["tag_name"]
        version = wiiu_version(tag)
        require(last_version is None or version < last_version, "Invalid Wii U ordering")
        last_version = version
        require(tag not in tags and entry["draft"] is False and entry["prerelease"] is False,
                "Invalid or duplicate Wii U release")
        tags.add(tag)
        valid_text(entry["body"], 16384)
        require(isinstance(entry["assets"], list) and len(entry["assets"]) == 1, "Invalid Wii U asset count")
        asset = entry["assets"][0]
        exact_fields(asset, ASSET_FIELDS)
        require(clean_asset(asset, tag, "Cream-Cloud-WiiU-" + tag[6:] + ".wuhb", 64, MAX_WIIU_BYTES) == asset,
                "Unnormalized Wii U asset")
    for target in CHANNELS:
        entries = channels[target]
        require(isinstance(entries, list) and len(entries) <= 21, "Invalid companion channel")
        builds, filenames = set(), set()
        last_build = 0
        for entry in entries:
            require(validate_companion(entry, target) == entry, "Unnormalized companion descriptor")
            build, identity = entry["build"], (entry["tag"], entry["file"])
            require(build > last_build and build not in builds and identity not in filenames, "Invalid companion ordering or duplicate identity")
            last_build = build
            builds.add(build)
            filenames.add(identity)


def verify_envelope(raw, public):
    require(len(raw) <= MAX_ENVELOPE, "Envelope exceeds 512 KiB")
    obj = parse_json(raw)
    exact_fields(obj, {"schema", "alg", "keyId", "payload", "signature"})
    require(type(obj["schema"]) is int and obj["schema"] == 1 and obj["alg"] == "RS256"
            and obj["keyId"] == public["keyId"], "Invalid envelope header or untrusted key")
    key = load_public(public)
    data, signature = unb64(obj["payload"]), unb64(obj["signature"])
    require(len(signature) == 384, "Invalid RSA3072 signature length")
    try:
        key.verify(signature, data, padding.PKCS1v15(), hashes.SHA256())
    except InvalidSignature:
        raise CatalogError("Invalid catalog signature") from None
    payload = parse_json(data)
    validate_payload(payload)
    require(canonical(payload) == data, "Catalog payload is not canonical JSON")
    return payload


def sign_payload(payload, public, private):
    key = load_public(public)
    require(isinstance(private, rsa.RSAPrivateKey) and private.key_size == 3072
            and private.public_key().public_numbers() == key.public_numbers(), "Signing key does not match pinned key")
    validate_payload(payload)
    data = canonical(payload)
    require(not SECRET.search(data.decode("utf-8")), "Private credential marker in payload")
    signature = private.sign(data, padding.PKCS1v15(), hashes.SHA256())
    raw = canonical({"schema": 1, "alg": "RS256", "keyId": public["keyId"],
                     "payload": b64(data), "signature": b64(signature)}) + b"\n"
    verify_envelope(raw, public)
    return raw


class NoRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, *args, **kwargs):
        return None


def discover_metadata():
    token = os.environ.get("GH_TOKEN")
    require(isinstance(token, str) and bool(token.strip()), "GH_TOKEN is required only for publisher discovery")
    opener = urllib.request.build_opener(NoRedirect())
    def get(path):
        req = urllib.request.Request("https://api.github.com/repos/" + REPO + path,
            headers={"Accept": "application/vnd.github+json", "Authorization": "Bearer " + token,
                     "User-Agent": "CreamCloud-catalog-publisher", "X-GitHub-Api-Version": "2022-11-28"})
        with opener.open(req, timeout=30) as response:
            data = response.read(MAX_DATA+1)
        require(len(data) <= MAX_DATA, "GitHub response exceeds byte limit")
        return parse_json(data)
    repository = get("")
    require(repository.get("full_name") == REPO and repository.get("private") is False
            and repository.get("visibility") == "public", "Fixed repository is not public")
    releases = []
    for page in range(1, 51):
        data = get(f"/releases?per_page=100&page={page}")
        require(isinstance(data, list), "Invalid releases response")
        for r in data:
            if r.get("draft") is not False or not r.get("published_at"):
                continue
            tag = r["tag_name"]
            if tag != PREVIEW and not tag.startswith("wiiu-v") and not COMPANION_TAG.fullmatch(tag):
                continue
            assets = []
            # The releases API embeds only up to 100 assets; traverse all release
            # asset metadata separately when needed. This is JSON, not content.
            raw_assets = r.get("assets", [])
            if len(raw_assets) >= 100:
                all_assets = []
                require(integer(r.get("id"), 1, 2**63-1), "Invalid release ID")
                for assets_page in range(1, 51):
                    group = get(f"/releases/{r['id']}/assets?per_page=100&page={assets_page}")
                    require(isinstance(group, list), "Invalid assets response")
                    all_assets.extend(group)
                    if len(group) < 100:
                        break
                else:
                    raise CatalogError("Too many release assets")
                raw_assets = all_assets
            for asset in raw_assets:
                assets.append({k: asset.get(k) for k in ASSET_FIELDS | {"state"}})
            releases.append({**{k: r.get(k) for k in ("tag_name", "draft", "prerelease", "published_at")},
                             "body": r.get("body") or "", "assets": assets})
        if len(data) < 100:
            break
    else:
        raise CatalogError("Too many release pages; snapshot incomplete")
    result = {"repository": REPO, "releases": releases}
    indexed_releases(result)
    return result


def build(args):
    public = input_json(args.public_key)
    previous = verify_envelope(read_limited(args.previous, MAX_ENVELOPE), public) if args.previous else None
    if previous:
        require(args.sequence > previous["sequence"], "Sequence must increase from verified previous envelope")
    else:
        require(args.sequence == 1, "Initial publication must start at sequence 1")
    require(integer(args.sequence, 1, MAX_SEQ), "Invalid sequence")
    published = args.published_at if args.published_at is not None else int(time.time())
    if previous:
        require(published >= previous["publishedAt"], "Publication timestamp moved backwards")
    snapshot = input_json(args.releases)
    releases = indexed_releases(snapshot)
    legacy_raw = read_limited(args.legacy, 32768)
    legacy_meta = published_asset(matching_asset(source_release(releases, PREVIEW), "creamcloud-updates.properties"),
                              PREVIEW, "creamcloud-updates.properties", 1, 32768)
    require((len(legacy_raw), "sha256:" + hashlib.sha256(legacy_raw).hexdigest()) ==
            (legacy_meta["size"], legacy_meta["digest"]), "Legacy properties are not the exact published asset")
    channels = catalog_from_sources(snapshot,
                parse_properties(legacy_raw),
                input_json(args.companion) if args.companion else None, previous)
    payload = {"schema": 1, "sequence": args.sequence, "publishedAt": published, "channels": channels}
    # Load private key only after resolving and validating all metadata. Never
    # print key/path or persist private data to the envelope/output directory.
    validate_payload(payload)
    private_path = args.private_key.resolve()
    repository_root = Path(__file__).resolve().parent.parent
    require(not private_path.is_relative_to(repository_root), "Signing key must stay outside the source checkout")
    private = serialization.load_pem_private_key(read_limited(private_path, 16384), password=None)
    write_new(args.output, sign_payload(payload, public, private))
    print("Verified signed catalog prepared at sequence", args.sequence, "channel counts:",
          *(f"{key}={len(items)}" for key, items in channels.items()))


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    subs = parser.add_subparsers(dest="action", required=True)
    discovery = subs.add_parser("discover", help="Read authenticated release JSON only")
    discovery.add_argument("--output", type=Path, required=True)
    signer = subs.add_parser("build", help="Validate and sign with an external RSA3072 key")
    for arg in ("releases", "legacy", "public-key", "private-key", "output"):
        signer.add_argument("--" + arg, type=Path, required=True)
    signer.add_argument("--companion", type=Path)
    signer.add_argument("--sequence", type=int, required=True)
    signer.add_argument("--published-at", type=int)
    previous = signer.add_mutually_exclusive_group(required=True)
    previous.add_argument("--previous", type=Path)
    previous.add_argument("--initial", action="store_true")
    verifier = subs.add_parser("verify", help="Verify exact envelope bytes and all descriptor shapes offline")
    verifier.add_argument("--public-key", type=Path, required=True)
    verifier.add_argument("--envelope", type=Path, required=True)
    args = parser.parse_args(argv)
    try:
        if args.action == "discover":
            write_new(args.output, canonical(discover_metadata()) + b"\n")
            print("Public release metadata snapshot prepared; no packages downloaded.")
        elif args.action == "build":
            build(args)
        else:
            payload = verify_envelope(read_limited(args.envelope, MAX_ENVELOPE), input_json(args.public_key))
            print("Verified catalog sequence", payload["sequence"], "channel counts:",
                  *(f"{k}={len(v)}" for k,v in payload["channels"].items()))
    except (ValueError, TypeError, UnicodeError, OSError, urllib.error.URLError, KeyError,
            RecursionError, OverflowError, UnsupportedAlgorithm) as exc:
        # Error messages above are constant; never echo external text, key bytes,
        # token, filesystem key paths, URLs containing credentials, or HTTP bodies.
        message = str(exc) if isinstance(exc, CatalogError) else "Invalid or inaccessible publisher input"
        # cryptography/json exceptions may include details not from our constants.
        if isinstance(exc, (json.JSONDecodeError, UnicodeError)) or not message or len(message)>160:
            message = "Invalid or inaccessible publisher input"
        parser.exit(2, f"Catalog rejected: {message}\n")
    return 0


if __name__ == "__main__":
    main()
