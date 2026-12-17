# HMA-OSS UID · 应用隐藏与 FuseHide 零宽路径防护增强版

基于 HMA-OSS future 的 UID 过滤与应用隐藏增强版，集成 FuseHide 的 MediaProvider 零宽路径修复。UID 过滤让应用列表隐藏和 UID 查询隐藏共用一套规则；FuseHide 部分通过 Zygisk 原生注入修复 `Android/data`、`Android/obb` 的 Unicode 零宽字符绕过，不依赖 LSPosed。

当前源码基线：**HMA-OSS future `f153f1c`**（含 `master` 的 `oss-179`）；版本标识沿用 `HMA-OSS-future-cffe9e36-UID-5.0`。增强维护：[Moderate-Qi](https://github.com/Moderate-Qi)。

## 相比原版增加

- **UID 过滤自动跟随 HMA。** 根据每个作用应用的 HMA 规则生成配套 UID 策略。
- **完善 UID 查询隐藏。** 应用列表和相关 UID 查询一起管理，提升隐藏效果的一致性。
- **默认开启，独立开关。** 支持在全局总开关下为单个应用与“默认隐藏配置”独立开关 UID 过滤，手动关闭后持久保留用户控制权；修改后关闭并重开目标应用即刻生效。
- **实时状态与三段排序。** 开启总开关后，应用管理列表直接区分 `✅❌隐藏已启用，UID过滤并未启用`（置顶按名称排）与 `✅✅隐藏已启用，UID过滤也已启用`（居中按名称排），未启用隐藏的应用位于底部按名称排序；无法启用时弹出 3 秒提示说明真实原因（系统应用 / 无有效目标 / 超 128 规则上限等）。
- **开机自动恢复。** 系统就绪后恢复规则与开关状态，配合后台重试处理服务启动时序。
- **管理器与后端完整刷入包。** 在 SukiSU Nova 中刷入 ZIP，一次完成配套更新，管理器标题为 `HMA-OSS UID`，模块列表显示 `HMA-OSS-future-cffe9e36-UID-5.0`。
- **管理器配置迁移。** 签名切换时备份原管理器配置，安装配套管理器后恢复配置，并提供恢复入口。
- **MediaProvider 零宽路径保护。** 引入 [FuseHide](https://github.com/XiaoTong6666/FuseHide) 的 Zygisk 原生修复链路，在 MediaProvider 的 `libfuse_jni.so` 路径门禁与字符串比较处处理零宽/Default_Ignorable 字符，避免通过 `Android/data`、`Android/obb` 的 Unicode 路径绕过访问判断。此能力跟随 HMA 的 Zygisk 模块常开，对 MediaProvider 服务的所有 FUSE 请求生效，不受 HMA 作用应用列表限制；不依赖 LSPosed，不启用 FuseHide 的普通文件隐藏规则和配置界面。

## 上游更新

当前源码已同步至官方 `future` 分支 `f153f1c`（包含 `master` 的 `oss-179`），并保留 UID 5.0 的精细化管控：每应用及默认配置独立 UID 过滤开关、列表真实生效状态分色展示与三分组排序、128 规则/系统应用原因精准弹窗诊断、共享 UID 伴生包与 Android 15+ `checkUidPermission` 一致性修复；原有进程启动时装载规则、开机恢复和管理器配置迁移继续完整保留。

## FuseHide 零宽路径修复

- **注入范围：** 只进入 MediaProvider 进程（`com.android.providers.media.module`、`com.google.android.providers.media.module`），由 HMA 现有 Zygisk 加载器加载 FuseHide 原生桥接库。
- **处理内容：** `is_app_accessible_path`、`is_package_owned_path`、`is_bpf_backing_path` 在调用 MediaProvider 原判断前规范化零宽/Default_Ignorable 字符；`strcasecmp` 与 `EqualsIgnoreCase` 同步忽略这些字符。
- **不含内容：** FuseHide 的 LSPosed 后端、Java 配置桥、管理器 UI、普通路径隐藏规则、目录过滤和缓存失效 Hook。

## 使用方式

1. 从本仓库 Releases 下载 `HMA-OSS-future-cffe9e36-UID-5.0.zip`，在 SukiSU Nova 中刷入并重启。
2. 打开配套 `HMA-OSS UID` 管理器，按日常需求设置作用应用和隐藏列表。
3. 在“设置”中开启或关闭全局“UID 过滤”总开关，并查看真实的已配置应用总数；在“默认隐藏配置”中可配置新装应用的默认 UID 过滤开关。
4. 在“应用管理”中查看每个应用的 `✅✅` / `✅❌` 真实状态，点进详情即可在“伪装安装来源”下方独立开关“UID过滤”，调整后关闭并重新启动目标应用即可生效（无需重启手机）。

## 历史实测环境与截图

以下环境及截图来自历史版本；UID 5.0 实测反馈与更新说明查看 Release 日志。

小米 14 Ultra，HyperOS 3.0.5.0，Android 16，SukiSU Ultra v4.3.0 / 41131-6（LKM），Zygisk Next 1.5.2（864），LSPosed 2.2.1（7912）。系统原始安全补丁日期为 2025-11-01。

## 界面与实测截图

### HMA UID 过滤：后端 1eda3ef1-UID3.1 与规则状态，READY 145表示对145个不同的软件应用了HMA隐藏以及UID过滤

<a href="docs/screenshots/hma-oss-uid.jpg"><img src="docs/screenshots/hma-oss-uid.jpg" alt="HMA UID 过滤：后端 1eda3ef1-UID3.1 与规则状态" width="360"></a>

### AppListDetector：应用列表查询结果

<a href="docs/screenshots/applistdetector.jpg"><img src="docs/screenshots/applistdetector.jpg" alt="AppListDetector：应用列表查询结果" width="360"></a>

### Ruru 1.1.1：应用与环境查询结果

<a href="docs/screenshots/ruru-111.jpg"><img src="docs/screenshots/ruru-111.jpg" alt="Ruru 1.1.1：应用与环境查询结果" width="360"></a>

### Duck Detector 1103：20 Ready

<a href="docs/screenshots/duckdetector-1103.jpg"><img src="docs/screenshots/duckdetector-1103.jpg" alt="Duck Detector 1103：20 Ready" width="360"></a>

### 春秋 4.6.2：Normal

<a href="docs/screenshots/chunqiu-462.jpg"><img src="docs/screenshots/chunqiu-462.jpg" alt="春秋 4.6.2：Normal" width="360"></a>

### APT 检测 1.3：正常用户设备

<a href="docs/screenshots/apt-detector.jpg"><img src="docs/screenshots/apt-detector.jpg" alt="APT 检测 1.3：正常用户设备" width="360"></a>

### Holmes 1.5.1：Normal

<a href="docs/screenshots/holmes-151.jpg"><img src="docs/screenshots/holmes-151.jpg" alt="Holmes 1.5.1：Normal" width="360"></a>

### MemoryDetector 2.1：环境结果

<a href="docs/screenshots/memorydetector-21.jpg"><img src="docs/screenshots/memorydetector-21.jpg" alt="MemoryDetector 2.1：环境结果" width="360"></a>

### 校验者：系统状态正常

<a href="docs/screenshots/validator.jpg"><img src="docs/screenshots/validator.jpg" alt="校验者：系统状态正常" width="360"></a>

### AnyCheck：190 项安全，mi_ext 挂载被检测为AnyCheck的误报

<a href="docs/screenshots/anycheck.jpg"><img src="docs/screenshots/anycheck.jpg" alt="AnyCheck：190 项安全与 mi_ext 挂载详情" width="360"></a>

## 来源、版权与许可证

上游项目：[HMA-OSS；frknkrc44、Kr328、Vladimir Kozelkov 及原项目贡献者](https://github.com/frknkrc44/HMA-OSS)。零宽路径修复参考并裁剪自 [XiaoTong6666/FuseHide](https://github.com/XiaoTong6666/FuseHide)。功能增强、集成和文档由 Moderate-Qi 维护，保留原作者署名与第三方版权记录。

[AGPL-3.0](LICENSE.md)，UID 与 Loader 组件分别保留 [Apache-2.0](uid-native/UID-LICENSE) 和 [MIT](uid-native/LOADER-LICENSE)。具体修改、来源和构建入口见 [CHANGELOG_LOCAL.md](CHANGELOG_LOCAL.md)、[NOTICE.md](NOTICE.md) 和 [BUILDING.md](BUILDING.md)。

## 配套项目

- [PIF 日期管理增强版](https://github.com/Moderate-Qi/PlayIntegrityFix-Dates)
- [TS-OSS 199 兼容增强版](https://github.com/Moderate-Qi/TrickyStoreOSS-Compat)
- [DuckUSB Service 服务增强版](https://github.com/Moderate-Qi/DuckUSB-Service)
- [TrickyAddon 目标管理增强版](https://github.com/Moderate-Qi/TrickyAddon-Targets)

## 免责声明

如有侵权请联系我删除。

仅代表本人使用的当前系统和当前环境下的实测结果，且通过相关检测器不代表所有软件都检测不到环境异常，请勿用于游戏作弊等场景。
