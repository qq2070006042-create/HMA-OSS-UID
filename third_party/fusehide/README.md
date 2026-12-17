# FuseHide zero-width integration

Vendored from [XiaoTong6666/FuseHide](https://github.com/XiaoTong6666/FuseHide) at commit
`f6a23c0a89389e8da7e70f3d75aa7a5026160c32` (Apache-2.0, see `LICENSE`).

HMA-OSS uses only FuseHide's MediaProvider default-ignorable / zero-width path mitigation:

- `is_app_accessible_path`, `is_package_owned_path` and `is_bpf_backing_path` receive
  Unicode-sanitized path arguments before the original MediaProvider checks run.
- `strcasecmp` and `android::base::EqualsIgnoreCase` ignore default-ignorable code points.
- The FuseHide Zygisk `dlopen` monitor and Dobby adapter install those hooks when
  `libfuse_jni.so` is loaded.

The following parts of upstream FuseHide are intentionally not included or disabled here:

- FuseHide's LSPosed backend and LSPosed scope arbitration.
- FuseHide's Android app, Java config bridge, config provider, broadcast receivers and UI.
- FuseHide's configurable path-hiding rules, directory filtering, reply rewriting, cache
  invalidation, and `ShouldNotCache`/session hooks.
- FuseHide's default hidden-file policy (`su`, `daemonsu`, detector package rules).

The zygisk helper is loaded by HMA's existing Zygisk loader only inside MediaProvider
processes. Its exported `hma_fusehide_module_*` entry points are HMA-specific; the original
standalone `REGISTER_ZYGISK_MODULE`/`REGISTER_ZYGISK_COMPANION` declarations are removed.

Dobby is vendored under `third_party/Dobby` from the same FuseHide tree and retains its
license in `third_party/Dobby/LICENSE`. `third_party/xz-embedded` is retained for FuseHide's
runtime ELF decompression support.
