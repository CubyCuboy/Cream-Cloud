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
assert re.search(r'^\s*NAME "Cream Cloud"\s*$', cmake, re.M)
assert re.search(r'^\s*SHORTNAME "Cream Cloud"\s*$', cmake, re.M)
assert 'set(CREAM_LOCAL_WII_POINTER "" CACHE FILEPATH' in cmake
print("Update version, About, stable launcher name and opt-in owner art verified.")
