# 来源与版权记录

直接上游为 [Moderate-Qi/HMA-OSS-UID](https://github.com/Moderate-Qi/HMA-OSS-UID)，基础项目为 [frknkrc44/HMA-OSS](https://github.com/frknkrc44/HMA-OSS) future。保留 HMA 的 Kr328、Vladimir Kozelkov、frknkrc44 与各源文件原作者记录。主项目沿用 LICENSE.md 中的 AGPL-3.0。

UID 集成、策略发布、开关、开机恢复和管理器迁移由 Moderate-Qi 维护，主项目修改沿用 AGPL-3.0。UID 组件含 longze777/UID- 32b9924 的 Apache-2.0 代码，许可证见 uid-native/UID-LICENSE；Loader 组件许可证见 uid-native/LOADER-LICENSE（MIT）。AOSP atexit 与 Zygisk API 的原版权头继续保留。

publication/manager-migration 中的 Java 源码对应刷入时使用的 helper.dex。签名证书 DER 是公开证书；签名私钥与本机 properties 独立保管。源码的 external 子模块按 .gitmodules 固定版本继承各自许可证。

MediaProvider 零宽路径修复使用 XiaoTong6666/FuseHide 的原生代码（Apache-2.0，来源提交 f6a23c0），裁剪后位于 third_party/fusehide/，许可证为 third_party/fusehide/LICENSE；静态链接的 Dobby 许可证为 third_party/fusehide/third_party/Dobby/LICENSE。该集成只保留 FuseHide 的 Zygisk 原生注入与 Unicode 路径门禁修复，不包含其 LSPosed 后端和 Java 配置界面。
