"""Build the ARM64-only FuseHide zero-width bridge used by HMA's Zygisk loader."""
from pathlib import Path
import os
import shutil
import subprocess

root = Path(__file__).resolve().parent
ndk = os.environ.get("ANDROID_NDK_HOME") or os.environ.get("ANDROID_NDK_ROOT")
if not ndk:
    raise SystemExit("Set ANDROID_NDK_HOME or ANDROID_NDK_ROOT to Android NDK r27c")

ndk = Path(ndk)
toolchain = ndk / "build/cmake/android.toolchain.cmake"
if not toolchain.is_file():
    raise SystemExit(f"Android CMake toolchain not found: {toolchain}")

build_root = root / "fusehide-native/build"
cmake_build = build_root / "cmake-arm64-v8a"
out_dir = build_root / "arm64-v8a"
cmake = os.environ.get("CMAKE")
if not cmake:
    sdk_root = os.environ.get("ANDROID_SDK_ROOT") or os.environ.get("ANDROID_HOME")
    if sdk_root:
        candidates = sorted(Path(sdk_root).glob("cmake/*/bin/cmake.exe"))
        if candidates:
            cmake = str(candidates[-1])
cmake = cmake or "cmake"

generator = os.environ.get("CMAKE_GENERATOR")
if not generator and os.name == "nt":
    generator = "Ninja"
ninja = Path(cmake).with_name("ninja.exe")

subprocess.run(
    [
        cmake,
        "-S", str(root / "third_party/fusehide"),
        "-B", str(cmake_build),
        f"-DCMAKE_TOOLCHAIN_FILE={toolchain}",
        "-DCMAKE_BUILD_TYPE=Release",
        "-DANDROID_ABI=arm64-v8a",
        "-DANDROID_PLATFORM=android-29",
        "-DANDROID_STL=c++_static",
    ] + (["-G", generator] if generator else []) +
    (["-DCMAKE_MAKE_PROGRAM=" + str(ninja)] if generator == "Ninja" and ninja.is_file() else []),
    check=True,
)
subprocess.run(
    [
        cmake,
        "--build", str(cmake_build),
        "--target", "fusehide", "fusehide_zygisk",
        "-j", str(os.cpu_count() or 2),
    ],
    check=True,
)

out_dir.mkdir(parents=True, exist_ok=True)
for name in ("libfusehide.so", "libfusehide_zygisk.so"):
    source = cmake_build / "out" / name
    if not source.is_file():
        raise SystemExit(f"Expected build output missing: {source}")
    shutil.copy2(source, out_dir / name)
    print(f"Built {out_dir / name}: {(out_dir / name).stat().st_size} bytes")
