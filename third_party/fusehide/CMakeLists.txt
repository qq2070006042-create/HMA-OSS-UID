cmake_minimum_required(VERSION 3.22.1)

project(hma_fusehide_zero_width)

if(NOT ANDROID)
    message(FATAL_ERROR "This vendored FuseHide build targets Android only")
endif()

set(FUSEHIDE_CORE_SOURCES
    local_atexit.cpp
    fusehide.cpp
    fusehide/core/runtime_state.cpp
    fusehide/core/root_snapshot_cache.cpp
    fusehide/elf/elf_utils.cpp
    fusehide/filters/dirent_filter.cpp
    fusehide/filters/reply_buf_filter.cpp
    fusehide/hooks/wrapper_context.cpp
    fusehide/hooks/fuse_wrappers.cpp
    fusehide/hooks/fuse_directory_hooks.cpp
    fusehide/hooks/fuse_mutation_hooks.cpp
    fusehide/hooks/fuse_reply_hooks.cpp
    fusehide/hooks/fuse_lower_fs_hooks.cpp
    fusehide/hooks/fuse_path_gate_hooks.cpp
    fusehide/hooks/hook_resolver.cpp
    fusehide/hooks/hook_backend.cpp
    fusehide/hooks/hook_install_paths.cpp
    fusehide/hooks/hook_session.cpp
    fusehide/hooks/hook_install.cpp
    fusehide/runtime/native_runtime.cpp
    fusehide/runtime/library_monitor.cpp
    fusehide/jni/jni_entry.cpp
    fusehide/policy/path_policy.cpp
    fusehide/policy/unicode_policy.cpp
    third_party/xz-embedded/xz_dec_stream.c
    third_party/xz-embedded/xz_dec_lzma2.c
    third_party/xz-embedded/xz_crc32.c
)

add_library(fusehide SHARED ${FUSEHIDE_CORE_SOURCES})
target_compile_features(fusehide PRIVATE cxx_std_20)
target_compile_options(fusehide PRIVATE
    -Wall
    -Wextra
    -Werror
    -fvisibility=hidden
    $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions>
    $<$<COMPILE_LANGUAGE:CXX>:-fno-rtti>
)
target_compile_options(fusehide PRIVATE
    -Oz
    -flto=full
    -ffunction-sections
    -fdata-sections
    $<$<COMPILE_LANGUAGE:CXX>:-fno-unwind-tables>
    $<$<COMPILE_LANGUAGE:CXX>:-fno-asynchronous-unwind-tables>
    -fno-ident
    -fno-math-errno
    -fomit-frame-pointer
)
target_link_options(fusehide PRIVATE
    -flto=full
    -Wl,--gc-sections
    -Wl,--icf=all
    -Wl,--exclude-libs,ALL
    -Wl,-s
    -Wl,--hash-style=gnu
    -Wl,--build-id=none
    -Wl,-Bsymbolic
    -Wl,-z,max-page-size=16384
    -Wl,-z,nodelete
)
target_include_directories(fusehide PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    third_party/xz-embedded
)
find_library(log-lib log)
find_library(dl-lib dl)
target_link_libraries(fusehide ${log-lib} ${dl-lib})

set(DOBBY_GENERATE_SHARED OFF CACHE BOOL "Build Dobby statically for the HMA helper" FORCE)
if(ANDROID_ABI STREQUAL "arm64-v8a" OR CMAKE_ANDROID_ARCH_ABI STREQUAL "arm64-v8a")
    set(NearBranch ON CACHE BOOL "Require available ARM64 near trampoline backend" FORCE)
endif()
add_subdirectory(third_party/Dobby)
target_compile_definitions(dobby PRIVATE ANDROID_LOG_TAG="FuseHide" DOBBY_LOG_COMPONENT="Dobby")

add_library(fusehide_zygisk SHARED
    local_atexit.cpp
    zygisk/module.cpp
    zygisk/dlopen_monitor.cpp
    zygisk/native_hook_adapter.cpp
    fusehide/elf/elf_utils.cpp
    third_party/xz-embedded/xz_dec_stream.c
    third_party/xz-embedded/xz_dec_lzma2.c
    third_party/xz-embedded/xz_crc32.c
)
target_compile_features(fusehide_zygisk PRIVATE cxx_std_20)
target_compile_options(fusehide_zygisk PRIVATE
    -Wall
    -Wextra
    -Werror
    -fvisibility=hidden
    $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions>
    $<$<COMPILE_LANGUAGE:CXX>:-fno-rtti>
)
target_include_directories(fusehide_zygisk PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    third_party/xz-embedded
    third_party/Dobby/include
    zygisk/include
)
target_link_libraries(fusehide_zygisk dobby ${log-lib} ${dl-lib})
target_link_options(fusehide_zygisk PRIVATE
    -Wl,-z,max-page-size=16384
    -Wl,--exclude-libs,ALL
)

set_target_properties(fusehide fusehide_zygisk PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/out"
)
