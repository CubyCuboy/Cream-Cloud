from pathlib import Path
import re
root = Path(__file__).resolve().parents[1]
update = (root / "update.h").read_text(encoding="utf-8")
about = (root / "cream_paths.h").read_text(encoding="utf-8")
cmake = (root / "CMakeLists.txt").read_text(encoding="utf-8")
version = re.search(r'CREAM_UPDATE_VERSION "([0-9]+\.[0-9]+\.[0-9]+(?:-fix[0-9]+)?)"', update).group(1)
shown = re.search(r'CREAM_CLOUD_VERSION "([^"]+)"', about).group(1).split()[0]
base=version.split('-fix')[0]
assert shown == base or (base.endswith(".0") and shown == base[:-2])
if '-fix' in version:
    label=re.search(r'CREAM_CLOUD_VERSION "([^"]+)"', about).group(1)
    assert label == f"{base} Fix {version.split('-fix')[1]}"
assert 'set(CC_LAUNCHER_NAME "Cream Cloud")' in cmake
assert 'Cream Cloud Interna' not in cmake
assert re.search(r'^\s*NAME "\$\{CC_LAUNCHER_NAME\}"\s*$', cmake, re.M)
assert re.search(r'^\s*SHORTNAME "\$\{CC_LAUNCHER_NAME\}"\s*$', cmake, re.M)
assert '#define CREAM_UPDATE_VERSION "1.5.0"' in update and '#define CREAM_UPDATE_VERSION "1.5.0-i1"' in update
assert '#define CREAM_CLOUD_VERSION "1.5.0"' in about and '#define CREAM_CLOUD_VERSION "1.5.0 Interna 1"' in about
assert 'option(CREAM_INTERNAL_BUILD "Build local internal preview rather than public stable release" OFF)' in cmake
assert 'CREAM_UPDATE_PUBLIC_BASE="1.4.0"' in cmake
assert 'set(CREAM_LOCAL_WII_POINTER "" CACHE FILEPATH' in cmake
print("Update version, About, stable launcher name and opt-in owner art verified.")
