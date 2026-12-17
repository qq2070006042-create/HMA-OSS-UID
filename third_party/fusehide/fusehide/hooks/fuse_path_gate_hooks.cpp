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
// Modified for HMA-OSS: zero-width / default-ignorable path normalization only.
// FuseHide's configurable hidden-path policy is deliberately not consulted here.

#include "fusehide/hooks/wrapper_context.hpp"
#include "fusehide/hooks/wrappers.hpp"
#include "fusehide/policy/path_policy.hpp"

#include <cstring>

namespace fusehide {

// HMA integrates only the Unicode comparison fix, not FuseHide's file-hiding UI policy.
bool HiddenPathPolicy::IsTestHiddenUid(uint32_t /*uid*/) {
    return false;
}

bool HiddenPathPolicy::ShouldHideTestPath(uint32_t /*uid*/, std::string_view /*path*/) {
    return false;
}

// Sanitize default-ignorable code points before delegating to MediaProvider's
// original path gate. The sanitized copy uses the caller-owned string storage
// expected by the libc++ ABI adapter.
bool WrappedIsAppAccessiblePath(void* fuse, AbiStringParam pathArg, uint32_t uid) {
    const auto original = gOriginalIsAppAccessiblePath.get();
    if (original == nullptr) {
        return false;
    }
    const std::string_view path = AbiStringView(pathArg);
    if (!UnicodePolicy::NeedsSanitization(path)) {
        UnicodePolicy::LogSuspiciousDirectPath("app_accessible", path);
        if (ShouldDebugLogLimited(gAppAccessibleLogCount)) {
            DebugLogPrint(3, "FUSE", "app_accessible direct uid=%u path=%s", uid,
                          DebugPreview(path).c_str());
        }
        return original(fuse, pathArg, uid);
    }

    std::string sanitized(path);
    UnicodePolicy::RewriteString(sanitized);
    if (ShouldDebugLogLimited(gAppAccessibleLogCount)) {
        DebugLogPrint(3, "FUSE", "app_accessible rewrite uid=%u old=%s new=%s", uid,
                      DebugPreview(path).c_str(), DebugPreview(sanitized).c_str());
    }
    const ScopedAbiStringParam sanitizedArg(sanitized);
    return original(fuse, sanitizedArg.get(), uid);
}

// The package-owned helper only sanitizes the first path argument on the device build.
bool WrappedIsPackageOwnedPath(AbiStringParam lhsArg, AbiStringParam rhsArg) {
    const auto original = gOriginalIsPackageOwnedPath.get();
    if (original == nullptr) {
        return false;
    }
    const std::string_view lhs = AbiStringView(lhsArg);
    const std::string_view rhs = AbiStringView(rhsArg);
    if (!UnicodePolicy::NeedsSanitization(lhs)) {
        UnicodePolicy::LogSuspiciousDirectPath("package_owned", lhs);
        if (ShouldDebugLogLimited(gPackageOwnedLogCount)) {
            DebugLogPrint(3, "FUSE", "package_owned direct lhs=%s rhs=%s",
                          DebugPreview(lhs).c_str(), DebugPreview(rhs).c_str());
        }
        return original(lhsArg, rhsArg);
    }

    std::string sanitizedLhs(lhs);
    UnicodePolicy::RewriteString(sanitizedLhs);
    if (ShouldDebugLogLimited(gPackageOwnedLogCount)) {
        DebugLogPrint(3, "FUSE", "package_owned rewrite lhs=%s new=%s rhs=%s",
                      DebugPreview(lhs).c_str(), DebugPreview(sanitizedLhs).c_str(),
                      DebugPreview(rhs).c_str());
    }
    const ScopedAbiStringParam sanitizedArg(sanitizedLhs);
    return original(sanitizedArg.get(), rhsArg);
}

bool WrappedIsBpfBackingPath(AbiStringParam pathArg) {
    const auto original = gOriginalIsBpfBackingPath.get();
    if (original == nullptr) {
        return false;
    }
    const std::string_view path = AbiStringView(pathArg);
    if (!UnicodePolicy::NeedsSanitization(path)) {
        UnicodePolicy::LogSuspiciousDirectPath("bpf_backing", path);
        if (ShouldDebugLogLimited(gBpfBackingLogCount)) {
            DebugLogPrint(3, "FUSE", "bpf_backing direct path=%s", DebugPreview(path).c_str());
        }
        return original(pathArg);
    }

    std::string sanitized(path);
    UnicodePolicy::RewriteString(sanitized);
    if (ShouldDebugLogLimited(gBpfBackingLogCount)) {
        DebugLogPrint(3, "FUSE", "bpf_backing rewrite old=%s new=%s", DebugPreview(path).c_str(),
                      DebugPreview(sanitized).c_str());
    }
    const ScopedAbiStringParam sanitizedArg(sanitized);
    return original(sanitizedArg.get());
}

// Keep libc strcasecmp behavior aligned with the original case-folding compare.
extern "C" int WrappedStrcasecmp(const char* lhs, const char* rhs) {
    const char* lhsSafe = lhs != nullptr ? lhs : "";
    const char* rhsSafe = rhs != nullptr ? rhs : "";
    const auto finishAscii = [&](int result) {
        if (DebugLoggingEnabled() && ShouldDebugLogLimited(gStrcasecmpLogCount)) {
            const size_t lhsLen = std::strlen(lhsSafe);
            const size_t rhsLen = std::strlen(rhsSafe);
            DebugLogPrint(3, "FUSE", "strcasecmp lhs=%s rhs=%s result=%d",
                          DebugPreview(std::string_view(lhsSafe, lhsLen)).c_str(),
                          DebugPreview(std::string_view(rhsSafe, rhsLen)).c_str(), result);
        }
        return result;
    };

    size_t index = 0;
    while (true) {
        const uint8_t lhsByte = static_cast<uint8_t>(lhsSafe[index]);
        const uint8_t rhsByte = static_cast<uint8_t>(rhsSafe[index]);
        if ((lhsByte | rhsByte) >= 0x80) {
            break;
        }
        const uint8_t lhsFolded = static_cast<uint8_t>(
            lhsByte >= 'A' && lhsByte <= 'Z' ? lhsByte + ('a' - 'A') : lhsByte);
        const uint8_t rhsFolded = static_cast<uint8_t>(
            rhsByte >= 'A' && rhsByte <= 'Z' ? rhsByte + ('a' - 'A') : rhsByte);
        if (lhsFolded != rhsFolded) {
            return finishAscii(static_cast<int>(lhsFolded) - static_cast<int>(rhsFolded));
        }
        if (lhsByte == 0) {
            return finishAscii(0);
        }
        ++index;
    }

    const size_t lhsLen = std::strlen(lhsSafe);
    const size_t rhsLen = std::strlen(rhsSafe);
    const int result = UnicodePolicy::CompareCaseFoldIgnoringDefaultIgnorables(
        reinterpret_cast<const uint8_t*>(lhsSafe), lhsLen,
        reinterpret_cast<const uint8_t*>(rhsSafe), rhsLen);
    if (ShouldDebugLogLimited(gStrcasecmpLogCount)) {
        DebugLogPrint(3, "FUSE", "strcasecmp lhs=%s rhs=%s result=%d",
                      DebugPreview(std::string_view(lhsSafe, lhsLen)).c_str(),
                      DebugPreview(std::string_view(rhsSafe, rhsLen)).c_str(), result);
    }
    return result;
}

// ABI adapter for android::base::EqualsIgnoreCase(string_view, string_view).
extern "C" bool WrappedEqualsIgnoreCaseAbi(const char* lhsData, size_t lhsSize, const char* rhsData,
                                           size_t rhsSize) {
    const int result = UnicodePolicy::CompareCaseFoldIgnoringDefaultIgnorables(
        reinterpret_cast<const uint8_t*>(lhsData ? lhsData : ""), lhsSize,
        reinterpret_cast<const uint8_t*>(rhsData ? rhsData : ""), rhsSize);
    if (ShouldDebugLogLimited(gEqualsIgnoreCaseLogCount)) {
        DebugLogPrint(3, "FUSE", "equals_ignore_case lhs=%s rhs=%s result=%d",
                      DebugPreview(std::string_view(lhsData ? lhsData : "", lhsSize)).c_str(),
                      DebugPreview(std::string_view(rhsData ? rhsData : "", rhsSize)).c_str(),
                      result);
    }
    return result == 0;
}

bool IsTestHiddenUid(uint32_t uid) {
    return HiddenPathPolicy::IsTestHiddenUid(uid);
}

bool ShouldHideTestPath(uint32_t uid, std::string_view path) {
    return HiddenPathPolicy::ShouldHideTestPath(uid, path);
}

}  // namespace fusehide
