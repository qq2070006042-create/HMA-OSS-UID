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

#include "dlopen_monitor.hpp"

#include <android/dlext.h>
#include <dlfcn.h>
#include <jni.h>
#include <link.h>
#include <pthread.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <string>
#include <string_view>
#include <thread>

#include "native_hook_adapter.hpp"
#include "fusehide/runtime/library_monitor.hpp"
#include "fusehide/logging.hpp"

// module.cpp provides these process-local values.
extern JavaVM* gVm;
extern void* gFuseHideHandle;

namespace {

constexpr char kFuseHideMarker[] = "libfusehide.so";

using LoaderDlopen = void* (*)(const char*, int, const void*);
using LoaderDlopenExt = void* (*)(const char*, int, const android_dlextinfo*, const void*);
using NativeInit = void* (*)(void*);
using PostNativeInit = void (*)(const char*, void*);

std::atomic<void*> gOriginalLoaderDlopen{nullptr};
std::atomic<void*> gOriginalLoaderDlopenExt{nullptr};
std::atomic_bool gDlopenMonitorActive{false};
// A synchronous target load takes precedence over polling: the observer can
// see a mapped image before the loading thread returns from its constructors.
// This is scheduling evidence only, NOT a process-wide execution lease.
std::atomic_uint gTargetLoadsInFlight{0};
enum class LoadSource : uint8_t { kLoaderReturn, kObserver };

struct TargetLoadScope {
    explicit TargetLoadScope(const char* name) : target(name && fusehide::IsFuseLibrary(name)) {
        if (target)
            gTargetLoadsInFlight.fetch_add(1, std::memory_order_acq_rel);
    }
    ~TargetLoadScope() {
        if (target)
            gTargetLoadsInFlight.fetch_sub(1, std::memory_order_acq_rel);
    }
    TargetLoadScope(const TargetLoadScope&) = delete;
    TargetLoadScope& operator=(const TargetLoadScope&) = delete;
    const bool target;
};
enum class FuseHideInitState : uint8_t {
    kNotStarted,
    kInitializing,
    kNativeCallbackCompleted,
    kSkippedForNativeFramework,
    // Binding is one-shot; never retry over a partially bound native host.
    kNativeFailed,
};
std::atomic<FuseHideInitState> gFuseHideInitState{FuseHideInitState::kNotStarted};
bool HasOtherFuseHideRuntime() {
    struct SearchState {
        void* ownBase;
        bool found;
    } state{nullptr, false};
    if (gFuseHideHandle != nullptr) {
        Dl_info own{};
        if (dladdr(dlsym(gFuseHideHandle, "JNI_OnLoad"), &own) == 0) {
            return false;
        }
        state.ownBase = own.dli_fbase;
    }
    dl_iterate_phdr(
        [](dl_phdr_info* info, size_t, void* opaque) -> int {
            auto* search = static_cast<SearchState*>(opaque);
            if (info == nullptr || info->dlpi_name == nullptr ||
                reinterpret_cast<void*>(info->dlpi_addr) == search->ownBase) {
                return 0;
            }
            const std::string_view name(info->dlpi_name);
            if (name == kFuseHideMarker || name.ends_with("/libfusehide.so")) {
                search->found = true;
                return 1;
            }
            return 0;
        },
        &state);
    return state.found;
}

bool IsInitializationFinished(FuseHideInitState state) {
    return state == FuseHideInitState::kNativeCallbackCompleted ||
           state == FuseHideInitState::kNativeFailed ||
           state == FuseHideInitState::kSkippedForNativeFramework;
}

void InitFuseHideOnFuseLoaded(const char* loadedLibrary, void* loadedHandle, LoadSource source) {
    if (gFuseHideHandle == nullptr) {
        FH_LOG(ANDROID_LOG_ERROR, "Zygisk", "preloaded libfusehide.so is unavailable");
        return;
    }

    auto expected = FuseHideInitState::kNotStarted;
    if (!gFuseHideInitState.compare_exchange_strong(expected, FuseHideInitState::kInitializing,
                                                    std::memory_order_acq_rel)) {
        return;
    }

    FH_LOG(ANDROID_LOG_INFO, "Zygisk", "target observed source=%s intercepted_loads=%u",
           source == LoadSource::kLoaderReturn ? "loader-return" : "observer",
           gTargetLoadsInFlight.load(std::memory_order_acquire));

    if (HasOtherFuseHideRuntime()) {
        gFuseHideInitState.store(FuseHideInitState::kSkippedForNativeFramework,
                                 std::memory_order_release);
        FH_LOG(ANDROID_LOG_INFO, "Zygisk",
               "another libfusehide.so instance is loaded; skip Zygisk initialization");
        return;
    }

    // No JNI calls here. Even after __loader_android_dlopen_ext returns,
    // the outer ART NativeLoader may still own its non-recursive namespace
    // mutex. Keep the early native Session hook installation synchronous.
    auto nativeInitStrict = reinterpret_cast<NativeInit>(dlsym(gFuseHideHandle, "native_init_v3"));
    auto nativeInit = reinterpret_cast<NativeInit>(dlsym(gFuseHideHandle, "native_init"));
    if (nativeInitStrict == nullptr && nativeInit == nullptr) {
        FH_LOG(ANDROID_LOG_ERROR, "Zygisk", "native_init not found in libfusehide.so");
        gFuseHideInitState.store(FuseHideInitState::kNativeFailed, std::memory_order_release);
        return;
    }

    void* postInitAddress = nullptr;
    if (nativeInitStrict) {
        const auto& api = fusehide::zygisk::GetStrictNativeHookApi();
        postInitAddress = nativeInitStrict(const_cast<fusehide::NativeApiEntriesV3*>(&api));
    } else {
        const auto& api = fusehide::zygisk::GetNativeHookApi();
        postInitAddress = nativeInit(const_cast<fusehide::NativeApiEntries*>(&api));
    }
    auto postNativeInit = reinterpret_cast<PostNativeInit>(postInitAddress);
    if (postNativeInit == nullptr) {
        FH_LOG(ANDROID_LOG_ERROR, "Zygisk", "native_init returned null");
        gFuseHideInitState.store(FuseHideInitState::kNativeFailed, std::memory_order_release);
        return;
    }

    {
        const fusehide::zygisk::ScopedLoaderHookPolicy policy(source == LoadSource::kLoaderReturn);
        postNativeInit(loadedLibrary, loadedHandle);
    }
    gFuseHideInitState.store(FuseHideInitState::kNativeCallbackCompleted,
                             std::memory_order_release);
    FH_LOG(ANDROID_LOG_INFO, "Zygisk", "native initialization callback completed after %s",
           loadedLibrary);
}

void MaybeInitAfterLoad(const char* name, void* handle) {
    if (handle != nullptr && name != nullptr && fusehide::IsFuseLibrary(name)) {
        InitFuseHideOnFuseLoaded(name, handle, LoadSource::kLoaderReturn);
    }
}

// Bionic libdl captures the caller's return address before entering the linker.
// Hook only an interface that receives that address explicitly; wrapping public
// dlopen/android_dlopen_ext changes the caller namespace (#135).
[[maybe_unused]] void* HookedLoaderDlopen(const char* name, int flags, const void* callerAddress) {
    const auto original =
        reinterpret_cast<LoaderDlopen>(gOriginalLoaderDlopen.load(std::memory_order_acquire));
    if (original == nullptr) {
        FH_LOG(ANDROID_LOG_ERROR, "Zygisk", "loader dlopen callback without backup");
        return nullptr;
    }
    const TargetLoadScope load(name);
    void* handle = original(name, flags, callerAddress);
    MaybeInitAfterLoad(name, handle);
    return handle;
}

[[maybe_unused]] void* HookedLoaderDlopenExt(const char* name, int flags,
                                             const android_dlextinfo* extinfo,
                                             const void* callerAddress) {
    const auto original =
        reinterpret_cast<LoaderDlopenExt>(gOriginalLoaderDlopenExt.load(std::memory_order_acquire));
    if (original == nullptr) {
        FH_LOG(ANDROID_LOG_ERROR, "Zygisk", "loader ext callback without backup");
        return nullptr;
    }
    const TargetLoadScope load(name);
    void* handle = original(name, flags, extinfo, callerAddress);
    MaybeInitAfterLoad(name, handle);
    return handle;
}

void StartFuseJniObserver() {
    using StartObserver = decltype(&fusehide_start_library_observer);
    const auto start =
        reinterpret_cast<StartObserver>(dlsym(gFuseHideHandle, "fusehide_start_library_observer"));
    if (!start) {
        FH_LOG(ANDROID_LOG_ERROR, "Zygisk", "shared library observer unavailable");
        return;
    }
    // This DSO stays resident in the target process. The common observer and
    // its admission state live only in libfusehide.so.
    const bool started = start(
        +[](const char* path) {
            if (gTargetLoadsInFlight.load(std::memory_order_acquire) != 0)
                return false;
            InitFuseHideOnFuseLoaded(path, nullptr, LoadSource::kObserver);
            return IsInitializationFinished(gFuseHideInitState.load(std::memory_order_acquire));
        },
        +[]() {
            return IsInitializationFinished(gFuseHideInitState.load(std::memory_order_acquire));
        },
        false);
    gDlopenMonitorActive.store(started, std::memory_order_release);
}

}  // namespace

bool InstallEarlyDlopenGotMonitor() {
#if defined(__aarch64__) || defined(__x86_64__)
    if (gFuseHideHandle == nullptr)
        return false;
    using Installer = bool (*)(const char*, void*, std::atomic<void*>*);
    const auto installer = reinterpret_cast<Installer>(
        dlsym(gFuseHideHandle, "FuseHideInstallEarlyCallerAwareLoaderGotHook"));
    if (!installer) {
        FH_LOG(ANDROID_LOG_ERROR, "Zygisk", "early loader GOT installer export missing");
        return false;
    }
    const bool ext =
        installer("__loader_android_dlopen_ext", reinterpret_cast<void*>(+HookedLoaderDlopenExt),
                  &gOriginalLoaderDlopenExt);
    const bool plain = installer("__loader_dlopen", reinterpret_cast<void*>(+HookedLoaderDlopen),
                                 &gOriginalLoaderDlopen);
    if (!ext || !plain) {
        FH_LOG(ANDROID_LOG_WARN, "Zygisk",
               "early caller-aware GOT coverage partial: ext=%d dlopen=%d; observer "
               "remains available",
               ext, plain);
        return false;
    }
    FH_LOG(ANDROID_LOG_INFO, "Zygisk",
           "early loader GOT interceptor ready before app specialization");
    return true;
#else
    return false;
#endif
}

void InstallDlopenMonitor() {
    // ARM64 and x86_64 share the early caller-aware GOT path. Do not patch
    // public loader entries or relocate linker instructions on a live process.
    StartFuseJniObserver();
}

#if defined(FUSEHIDE_LINKER_REVIEW_TEST)
extern "C" int FuseHideDlopenMonitorReviewState() {
    return gDlopenMonitorActive.load(std::memory_order_acquire) ? 1 : 0;
}
// Legacy inline rollback fixture: no inline transaction is created anymore.
extern "C" int FuseHideDlopenMonitorReviewRecoveryState() {
    return 0;
}
extern "C" void* FuseHideDlopenMonitorReviewTarget() {
    return nullptr;
}
#endif
