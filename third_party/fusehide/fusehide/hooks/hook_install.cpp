// Copyright (C) 2026 XiaoTong6666
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.
//
// Modified for HMA-OSS: install only the MediaProvider path gate and
// case-fold comparison hooks needed for the zero-width path fix. FuseHide's
// configurable path-hiding, directory filtering, reply rewriting and cache
// invalidation hook set is intentionally not installed.

#include "fusehide/elf/elf_utils.hpp"
#include "fusehide/hooks/hook_install_internal.hpp"
#include "fusehide/hooks/wrappers.hpp"

namespace fusehide {

bool InstallFuseHooks() {
    static std::atomic_flag installing = ATOMIC_FLAG_INIT;
    if (installing.test_and_set(std::memory_order_acquire)) {
        FH_LOG(ANDROID_LOG_INFO, "Hook",
               "zero-width hook installation already in progress; skipping overlap");
        return false;
    }
    struct InstallAttemptExit {
        std::atomic_flag& flag;
        ~InstallAttemptExit() {
            flag.clear(std::memory_order_release);
        }
    } exit{installing};

    auto module = FindTargetModule();
    if (!module.has_value()) {
        FH_LOG(6, "Hook", "no %s found", kTargetLibrary);
        return false;
    }

    FH_LOG(4, "Hook", "installing zero-width hooks in libfuse_jni");
    FH_LOG(4, "Hook", "target module base=%p path=%s", reinterpret_cast<void*>(module->base),
           module->path.c_str());
    const bool useRuntimeElf = module->path.find("!/") != std::string::npos;
    if (useRuntimeElf) {
        FH_LOG(4, "Hook", "using in-memory ELF parser for embedded library path");
    }

    CoreHookStatus coreStatus;
    RefreshCoreHookStatus(*module, &coreStatus);

    if (!useRuntimeElf) {
        if (auto fileContext = BuildFileElfContext(*module); fileContext.has_value()) {
            FH_LOG(4, "Hook", "installing minimal file-backed path gate hooks first");
            InstallMinimalCoreHooks(*module, *fileContext, &coreStatus);
            LogCoreHookStatus("after minimal", coreStatus);
        } else {
            FH_LOG(5, "Hook", "minimal file-backed hook path unavailable, falling back");
        }
    }

    if (!HasAllCoreHooks(coreStatus) || useRuntimeElf) {
        FH_LOG(4, "Hook", "installing advanced path gate hook fallback");
        InstallAdvancedCoreHooks(*module, &coreStatus);
        LogCoreHookStatus("after fallback", coreStatus);
    }

    FH_LOG(4, "Hook",
           "zero-width hook summary app=%p package_ptr=%p package_compare=%d bpf=%p "
           "strcasecmp=%p equals=%p unicode=12.1.0",
           reinterpret_cast<void*>(Process().originalIsAppAccessiblePath),
           reinterpret_cast<void*>(Process().originalIsPackageOwnedPath),
           coreStatus.packageCoveredByComparePath,
           reinterpret_cast<void*>(Process().originalIsBpfBackingPath),
           Process().originalStrcasecmp, Process().originalEqualsIgnoreCase);
    return true;
}

}  // namespace fusehide
