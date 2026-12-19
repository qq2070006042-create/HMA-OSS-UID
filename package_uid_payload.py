"""Embed the separately built service dex and matching native loader into the manager."""
from pathlib import Path
import zipfile

root = Path(__file__).resolve().parent

def load_properties(path: Path) -> dict[str, str]:
    values: dict[str, str] = {}
    for raw in path.read_text(encoding='utf-8').splitlines():
        line = raw.strip()
        if not line or line.startswith('#') or '=' not in line:
            continue
        key, value = line.split('=', 1)
        values[key.strip()] = value.strip()
    return values

version = load_properties(root / 'publication/version.properties')
apks = list((root / 'zygote/build/outputs/apk/release').glob('*.apk'))
if len(apks) != 1:
    raise SystemExit(f'Expected one backend APK, got {apks}')
fusehide_dir = root / 'fusehide-native/build/arm64-v8a'
native = root / 'uid-native/build/arm64-v8a.so'
if not native.is_file():
    raise SystemExit(f'Missing UID native build output: {native}')
for name in ('libfusehide.so', 'libfusehide_zygisk.so'):
    if not (fusehide_dir / name).is_file():
        raise SystemExit(f'Missing FuseHide build output: {fusehide_dir / name}')
target = root / 'app/src/main/assets/uid-backend.zip'
target.parent.mkdir(parents=True, exist_ok=True)
with zipfile.ZipFile(apks[0]) as apk, zipfile.ZipFile(target, 'w', zipfile.ZIP_DEFLATED) as out:
    dex = [n for n in apk.namelist() if n.startswith('classes') and n.endswith('.dex')]
    if dex != ['classes.dex']:
        raise SystemExit(f'Unexpected backend dex layout: {dex}')
    out.writestr('payload/classes.dex', apk.read('classes.dex'))
    out.write(native, 'payload/zygisk/arm64-v8a.so')
    out.write(fusehide_dir / 'libfusehide.so', 'payload/lib/arm64-v8a/libfusehide.so')
    out.write(fusehide_dir / 'libfusehide_zygisk.so',
              'payload/lib/arm64-v8a/libfusehide_zygisk.so')
    out.write(root / 'uid-native/install-backend.sh', 'install-backend.sh')
    out.write(root / 'uid-native/restore-backend.sh', 'restore-backend.sh')
    out.writestr('payload/module.prop', f'''id=hma_oss_zygisk
name={version.get('moduleName', 'HMA-OSS-UID')}
version={version.get('appVersionName', 'oss-179')}
versionCode={version.get('appVersionCode', '7304673')}
minSdkVersion=29
author=酷安@月虹yh
description=System service loaded by HMA; optional scoped ARM64 UID filtering and MediaProvider zero-width path protection
entrypoint=org.frknkrc44.hma_oss.zygote.ZygoteEntry
attachNativeLibs=false
''')
print(f'Embedded backend payload: {target.stat().st_size} bytes')
