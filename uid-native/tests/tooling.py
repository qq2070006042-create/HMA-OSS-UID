"""Shared host-test tool discovery derived from the repository version catalog."""
from pathlib import Path
import os
import shutil
import tomllib

ROOT = Path(__file__).resolve().parents[2]
CACHE = Path.home() / '.gradle/caches/modules-2/files-2.1'


def catalog() -> dict:
    with (ROOT / 'gradle/libs.versions.toml').open('rb') as stream:
        return tomllib.load(stream)


def version(alias: str) -> str:
    data = catalog()
    entry = data['versions'].get(alias)
    if entry is not None:
        return entry
    for section in ('libraries', 'plugins'):
        item = data.get(section, {}).get(alias)
        if not item:
            continue
        if 'version' in item and isinstance(item['version'], str):
            return item['version']
        ref = item.get('version', {}).get('ref')
        if ref:
            return data['versions'][ref]
    raise KeyError(alias)


def kotlin_version() -> str:
    return version('kotlin')


def library_version(alias: str) -> str:
    return version(alias)


def dependency_jar(group_path: str, artifact: str, requested: str | None = None) -> Path:
    base = CACHE / group_path / artifact
    candidates = []
    if requested:
        candidates.extend((base / requested).rglob('*.jar'))
    elif not candidates:
        candidates.extend(base.rglob('*.jar'))
    if not candidates:
        raise FileNotFoundError(f'Gradle dependency not found: {base}')
    return sorted(candidates)[-1]


def java_bin(name: str) -> Path:
    java_home = os.environ.get('JAVA_HOME')
    if java_home:
        candidate = Path(java_home) / 'bin' / (name + ('.exe' if os.name == 'nt' else ''))
        if candidate.exists():
            return candidate
    found = shutil.which(name)
    if found:
        return Path(found)
    raise FileNotFoundError(f'{name} not found; set JAVA_HOME or PATH')
