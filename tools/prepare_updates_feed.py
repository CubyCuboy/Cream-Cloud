"""Prepare local release metadata; never upload or sign packages."""
import argparse
import hashlib
from pathlib import Path
import re


def properties_text(value):
    return value.replace("\\", "\\\\").replace("\r\n", "\n").replace("\r", "\n").replace("\n", "\\n").replace("\t", "\\t").replace(" ", "\\ ")


def package_fields(platform, package, version, build, notes):
    extension = {"android": "apk", "windows": "msi"}[platform]
    if not re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9._-]{0,90}[.]" + extension, package.name) or ".." in package.name:
        raise ValueError(f"Invalid {platform} asset name: {package.name}. Use letters, digits, dots, dashes or underscores.")
    if len(version) > 32 or not re.fullmatch(r"[0-9]+[.][0-9]+(?:[.][0-9]+)?", version):
        raise ValueError(f"Invalid version: {version}")
    if platform == "windows":
        parts = [int(x) for x in version.split(".")]
        if len(parts) != 3 or max(parts) > 999:
            raise ValueError("Windows requires exactly three components in 0..999.")
        build = sum(x * weight for x, weight in zip(parts, [1000000, 1000, 1]))
    if build is None or not 1 <= build <= 2147483647:
        raise ValueError(f"Invalid or missing build for {platform}.")
    if len(notes) > 4000:
        raise ValueError("Release notes exceed 4000 characters.")
    digest = hashlib.sha256()
    size = 0
    with package.open("rb") as stream:
        while block := stream.read(1024 * 1024):
            size += len(block)
            if size > 1073741824:
                raise ValueError("Release asset exceeds 1 GiB.")
            digest.update(block)
    if not size:
        raise ValueError("Empty release asset.")
    return [f"{platform}.{key}={value}" for key, value in [
        ("build", build), ("version", version), ("file", package.name), ("bytes", size),
        ("sha256", digest.hexdigest()), ("notes", properties_text(notes)),
    ]]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ["android", "windows"]:
        parser.add_argument(f"--{key}", metavar="PACKAGE", type=Path)
        parser.add_argument(f"--{key}-version")
        parser.add_argument(f"--{key}-notes", type=Path)
    parser.add_argument("--android-build", type=int)
    parser.add_argument("--history", action="append", type=Path, default=[],
                        help="Previous verified schema-1 manifests whose named packages still exist in the preview release.")
    for platform in ("android", "windows"):
        parser.add_argument(f"--{platform}-label", help="Display label such as 1.0.8 Fix 1; package version remains numeric.")
    parser.add_argument("--output", type=Path, default=Path("creamcloud-updates.properties"))
    args = parser.parse_args()
    if not args.android and not args.windows:
        parser.error("Specify --android or --windows.")
    lines = ["schema=1"]
    try:
        for key in ["android", "windows"]:
            path = getattr(args, key)
            if not path:
                continue
            version = getattr(args, f"{key}_version")
            if not version:
                parser.error(f"--{key}-version is required.")
            notes_file = getattr(args, f"{key}_notes")
            latest = package_fields(key, path, version, args.android_build,
                                    notes_file.read_text(encoding="utf8") if notes_file else "")
            lines += latest
            label = getattr(args, f"{key}_label")
            if label:
                if not re.fullmatch(r"[A-Za-z0-9 ._-]{1,48}", label):
                    raise ValueError("Invalid release display label.")
                lines.append(f"{key}.label={label}")
            current_build = int(latest[0].split("=", 1)[1])
            history = {}
            for historic in args.history:
                fields = dict(line.split("=", 1) for line in historic.read_text(encoding="utf-8").splitlines()
                              if "=" in line and not line.startswith(("#", "!")))
                if fields.get("schema") != "1":
                    raise ValueError(f"Unsupported history schema: {historic}")
                prefix = key + "."
                if prefix + "build" not in fields:
                    continue
                build = int(fields[prefix + "build"])
                if build >= current_build:
                    continue
                names = ("build", "version", "file", "bytes", "sha256", "notes")
                entry = {k: fields[prefix + k] for k in names}
                if prefix + "label" in fields:
                    entry["label"] = fields[prefix + "label"]
                if build in history and history[build] != entry:
                    raise ValueError(f"Conflicting manifests for {key} build {build}")
                history[build] = entry
            if len(history) > 20:
                raise ValueError("At most 20 historic builds per platform are supported.")
            if history:
                lines.append(f"{key}.history.count={len(history)}")
                for i, build in enumerate(sorted(history), 1):
                    lines.extend(f"{key}.history.{i}.{field}={value}" for field, value in history[build].items())
        if len(("\n".join(lines) + "\n").encode("utf-8")) > 32768:
            raise ValueError("Manifest and history exceed the 32 KiB channel size limit.")
        with args.output.open("x", encoding="utf-8", newline="\n") as stream:
            stream.write("\n".join(lines) + "\n")
    except (OSError, ValueError) as error:
        parser.error(str(error))


if __name__ == "__main__":
    main()
