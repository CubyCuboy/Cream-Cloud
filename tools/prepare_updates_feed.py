"""Prepare local release metadata; never upload or sign packages."""
import argparse
import hashlib
from pathlib import Path
import re


def properties_text(value):
    return value.replace("\\", "\\\\").replace("\r\n", "\n").replace("\r", "\n").replace("\n", "\\n").replace("\t", "\\t").replace(" ", "\\ ")


def package_fields(platform, package, version, build, notes):
    extension = "apk"
    if not re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9._-]{0,90}[.]" + extension, package.name) or ".." in package.name:
        raise ValueError(f"Invalid {platform} asset name: {package.name}. Use letters, digits, dots, dashes or underscores.")
    if len(version) > 32 or not re.fullmatch(r"[0-9]+[.][0-9]+(?:[.][0-9]+)?", version):
        raise ValueError(f"Invalid version: {version}")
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
    parser.add_argument("--android", metavar="PACKAGE", type=Path, required=True)
    parser.add_argument("--android-version", required=True)
    parser.add_argument("--android-notes", type=Path)
    parser.add_argument("--android-build", type=int)
    parser.add_argument("--output", type=Path, default=Path("creamcloud-updates.properties"))
    args = parser.parse_args()
    lines = ["schema=1"]
    try:
        lines += package_fields("android", args.android, args.android_version, args.android_build,
                                args.android_notes.read_text(encoding="utf8") if args.android_notes else "")
        with args.output.open("x", encoding="utf-8", newline="\n") as stream:
            stream.write("\n".join(lines) + "\n")
    except (OSError, ValueError) as error:
        parser.error(str(error))


if __name__ == "__main__":
    main()
