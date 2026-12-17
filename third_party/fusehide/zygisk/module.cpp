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
// Modified for HMA-OSS: this is a helper DSO loaded by HMA's existing Zygisk
// loader, not a standalone Zygisk module. It keeps only the native injection
// needed by the MediaProvider zero-width path fix; FuseHide's Java config
// bridge and LSPosed arbitration are intentionally left out.

#include "zygisk.hpp"

#include <android/dlext.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <cstring>

#include "dlopen_monitor.hpp"
#include "fusehide/logging.hpp"

// Used by dlopen_monitor.cpp.
JavaVM* gVm = nullptr;
void* gFuseHideHandle = nullptr;

namespace {

constexpr char kFuseHideLibrary[] = "libfusehide.so";
constexpr char kMediaProviderPackage[] = "com.android.providers.media.module";
constexpr char kGoogleMediaProviderPackage[] = "com.google.android.providers.media.module";

#if defined(__aarch64__)
constexpr char kAbi[] = "arm64-v8a";
#elif defined(__arm__)
constexpr char kAbi[] = "armeabi-v7a";
#elif defined(__x86_64__)
constexpr char kAbi[] = "x86_64";
#elif defined(__i386__)
constexpr char kAbi[] = "x86";
#else
#error Unsupported Android ABI
#endif

int GetTargetProcess(JNIEnv* env, jstring niceName) {
    if (env == nullptr || niceName == nullptr) {
        return -1;
    }
    const char* processName = env->GetStringUTFChars(niceName, nullptr);
    if (processName == nullptr) {
        if (env->ExceptionCheck()) {
            env->ExceptionClear();
        }
        return -1;
    }
    const int target = strcmp(processName, kMediaProviderPackage) == 0         ? 0
                       : strcmp(processName, kGoogleMediaProviderPackage) == 0 ? 1
                                                                               : -1;
    env->ReleaseStringUTFChars(niceName, processName);
    return target;
}

bool PreloadModuleRuntime(zygisk::Api* api, JNIEnv* env) {
    if (gFuseHideHandle != nullptr) {
        return true;
    }
    if (api == nullptr || env == nullptr) {
        return false;
    }
    const int moduleDirFd = api->getModuleDir();
    if (moduleDirFd < 0) {
        FH_LOG(ANDROID_LOG_ERROR, "Zygisk", "getModuleDir failed");
        return false;
    }

    char libraryPath[96];
    snprintf(libraryPath, sizeof(libraryPath), "lib/%s/%s", kAbi, kFuseHideLibrary);
    const int libraryFd = openat(moduleDirFd, libraryPath, O_RDONLY | O_CLOEXEC);
    close(moduleDirFd);
    if (libraryFd < 0) {
        FH_LOG(ANDROID_LOG_ERROR, "Zygisk", "failed to open %s: %s", libraryPath, strerror(errno));
        return false;
    }

    android_dlextinfo extinfo{};
    extinfo.flags = ANDROID_DLEXT_USE_LIBRARY_FD;
    extinfo.library_fd = libraryFd;
    gFuseHideHandle = android_dlopen_ext(kFuseHideLibrary, RTLD_NOW | RTLD_LOCAL, &extinfo);
    close(libraryFd);
    if (gFuseHideHandle == nullptr) {
        FH_LOG(ANDROID_LOG_ERROR, "Zygisk", "preload libfusehide.so failed: %s", dlerror());
        return false;
    }

    // The native library still records the VM for its own diagnostics/guards.
    // HMA does not ship FuseHide's Java config bridge, so no Java worker starts.
    using JniOnLoad = jint (*)(JavaVM*, void*);
    const auto onLoad = reinterpret_cast<JniOnLoad>(dlsym(gFuseHideHandle, "JNI_OnLoad"));
    if (gVm == nullptr || onLoad == nullptr || onLoad(gVm, nullptr) < JNI_VERSION_1_6) {
        FH_LOG(ANDROID_LOG_ERROR, "Zygisk", "preloaded native VM initialization failed");
        return false;
    }

    FH_LOG(ANDROID_LOG_INFO, "Zygisk", "preloaded zero-width runtime for abi=%s", kAbi);
    return true;
}

class FuseHideZygiskModule : public zygisk::ModuleBase {
   public:
    void onLoad(zygisk::Api* api, JNIEnv* env) override {
        api_ = api;
        if (env != nullptr) {
            env->GetJavaVM(&gVm);
        }
    }

    void preAppSpecialize(zygisk::AppSpecializeArgs* args) override {
        const int target = GetTargetProcess(gVmEnv(), args != nullptr ? args->nice_name : nullptr);
        shouldInject_ = target >= 0;
        if (!shouldInject_) {
            return;
        }
        if (!PreloadModuleRuntime(api_, gVmEnv())) {
            FH_LOG(ANDROID_LOG_ERROR, "Zygisk",
                   "failed to preload module runtime for target process");
            shouldInject_ = false;
        } else {
            // Patch libdl's caller-aware import before it can load libfuse_jni.so.
            InstallEarlyDlopenGotMonitor();
        }
    }

    void postAppSpecialize(const zygisk::AppSpecializeArgs* /*args*/) override {
        if (!shouldInject_) {
            return;
        }
        InstallDlopenMonitor();
    }

   private:
    JNIEnv* gVmEnv() const {
        if (gVm == nullptr) {
            return nullptr;
        }
        JNIEnv* env = nullptr;
        if (gVm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) != JNI_OK) {
            return nullptr;
        }
        return env;
    }

    zygisk::Api* api_ = nullptr;
    bool shouldInject_ = false;
};

}  // namespace

// Called by HMA's Zygisk loader for MediaProvider processes only.
extern "C" __attribute__((visibility("default"))) void* hma_fusehide_module_create(
    zygisk::Api* api, JNIEnv* env) {
    auto* module = new FuseHideZygiskModule();
    module->onLoad(api, env);
    return module;
}

extern "C" __attribute__((visibility("default"))) void hma_fusehide_module_pre(
    void* module, zygisk::AppSpecializeArgs* args) {
    static_cast<FuseHideZygiskModule*>(module)->preAppSpecialize(args);
}

extern "C" __attribute__((visibility("default"))) void hma_fusehide_module_post(
    void* module, const zygisk::AppSpecializeArgs* args) {
    static_cast<FuseHideZygiskModule*>(module)->postAppSpecialize(args);
}
