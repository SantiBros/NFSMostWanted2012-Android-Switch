cmake_minimum_required(VERSION 3.16)
project(nfsmw_loader CXX C)

# The port's version: shown in the Homebrew Menu / Sphaira, in the release zip's
# name (NFSMostWanted2012-<version>.zip), at the top of logs/log.txt, and compared
# with GitHub's releases by the in-game updater.
set(NFSMW_VERSION "0.4.0")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()

if(NINTENDO_SWITCH)
  # Dynarmic needs the (header-only) Boost headers it uses. devkitPro has no
  # Boost package, so the host's copy is used (Linux: libboost-dev; macOS:
  # brew install boost; MSYS2: mingw-w64-x86_64-boost), or pass
  # -DNFSMW_BOOST_INCLUDE=<dir containing boost/>. Only the boost/ folder is
  # exposed to the cross compiler, never the host's other system headers.
  find_path(NFSMW_BOOST_INCLUDE boost/icl/interval_set.hpp
    PATHS /usr/include /usr/local/include /opt/homebrew/include /mingw64/include /ucrt64/include
    NO_CMAKE_FIND_ROOT_PATH NO_DEFAULT_PATH)
  if(NOT NFSMW_BOOST_INCLUDE)
    message(FATAL_ERROR "Boost headers not found: install them (e.g. libboost-dev) or pass -DNFSMW_BOOST_INCLUDE=<dir>")
  endif()
  set(_boost_fwd ${CMAKE_BINARY_DIR}/boost-headers)
  file(MAKE_DIRECTORY ${_boost_fwd})
  if(NOT EXISTS ${_boost_fwd}/boost)
    file(CREATE_LINK ${NFSMW_BOOST_INCLUDE}/boost ${_boost_fwd}/boost SYMBOLIC COPY_ON_ERROR)
  endif()
  set(Boost_INCLUDE_DIR ${_boost_fwd} CACHE PATH "" FORCE)
  set(Boost_NO_BOOST_CMAKE ON)
  # newlib hides POSIX functions (putc_unlocked, used by fmt) in strict C++ mode.
  add_compile_definitions(_GNU_SOURCE)
endif()

# Dynarmic (ARM -> host JIT). Only the 32-bit ARM frontend is needed.
set(FMT_OS OFF CACHE BOOL "" FORCE)  # fmt's OS layer is not needed (and not portable to Horizon)
set(DYNARMIC_FRONTENDS "A32" CACHE STRING "" FORCE)
set(DYNARMIC_TESTS OFF CACHE BOOL "" FORCE)
set(DYNARMIC_USE_BUNDLED_EXTERNALS ON CACHE BOOL "" FORCE)
set(DYNARMIC_WARNINGS_AS_ERRORS OFF CACHE BOOL "" FORCE)
add_subdirectory(external/dynarmic EXCLUDE_FROM_ALL)

set(CORE_SOURCES
  src/core/log.cpp
  src/core/memory.cpp
  src/core/cpu.cpp
  src/core/elf.cpp
  src/core/crc32.cpp
  src/core/crash.cpp
  src/core/thunks.cpp
  src/core/hook.cpp
  src/hle/hle.cpp
  src/hle/libc_string.cpp
  src/hle/guest_fast.cpp
  src/hle/libc_stdio.cpp
  src/hle/libc_io.cpp
  src/hle/file_cache.cpp
  src/core/jit_cache.cpp
  src/hle/libc_misc.cpp
  src/hle/net_block.cpp
  src/hle/libc_math.cpp
  src/hle/libc_pthread.cpp
  src/hle/android.cpp
  src/hle/gles.cpp
  src/hle/gl_queue.cpp
  src/hle/jni/jni.cpp
  src/hle/jni/java_classes.cpp
  src/hle/jni/text.cpp
  src/game/input.cpp
  src/game/motion.cpp
  src/game/prefs.cpp
  src/game/paths.cpp
  src/game/setup.cpp
  src/game/perf.cpp
  src/game/debug_menu.cpp
  src/game/ui_nav.cpp
  src/game/overlay.cpp
  src/game/fixes.cpp
  src/game/native.cpp
  src/game/rumble.cpp
  src/game/icon.cpp
  src/game/obb_patch.cpp
  src/game/controller_art.cpp
  src/game/rtti.cpp
  src/game/audio.cpp
  src/game/custom_music.cpp
  src/game/lang.cpp
  src/game/achievements.cpp
  src/game/port_menu.cpp
  src/game/setting_item.cpp
  src/game/settings_page.cpp
  src/game/states.cpp
  src/game/graphics_api.cpp
  src/game/update.cpp
  src/game/update_core.cpp
  src/platform/thread.cpp
  src/main.cpp
)

if(NINTENDO_SWITCH)
  # ---- Nintendo Switch (devkitPro / libnx) ----------------------------------
  # cmake -B build-switch -DCMAKE_TOOLCHAIN_FILE=$DEVKITPRO/cmake/Switch.cmake
  # 0.4.0: deko3d, the Switch's own graphics API (src/gfx: GLES2 on deko3d, the game's GLSL rewritten for it and
  # compiled on the console by libuam), with Mesa's OpenGL ES as the backup.
  find_library(NFSMW_UAM_LIB uam PATHS $ENV{DEVKITPRO}/portlibs/switch/lib /opt/devkitpro/portlibs/switch/lib)
  if(NOT NFSMW_UAM_LIB)
    message(FATAL_ERROR "libuam (deko3d's shader compiler) not found: build it with tools/build_libuam.sh")
  endif()
  # libuam carries its own copy of Mesa's GLSL compiler, as switch-mesa's libEGL does (another version): it is
  # linked as one object whose only global symbols are its uam_ functions (its COMDAT groups made plain sections
  # first), so the two copies never meet.
  get_filename_component(_a64_bin ${CMAKE_CXX_COMPILER} DIRECTORY)
  set(NFSMW_UAM_OBJ ${CMAKE_CURRENT_BINARY_DIR}/uam_private.o)
  add_custom_command(OUTPUT ${NFSMW_UAM_OBJ}
    COMMAND ${_a64_bin}/aarch64-none-elf-ld -r --force-group-allocation --whole-archive ${NFSMW_UAM_LIB}
            -o ${CMAKE_CURRENT_BINARY_DIR}/uam_all.o
    COMMAND ${_a64_bin}/aarch64-none-elf-objcopy -w --keep-global-symbol=uam_* ${CMAKE_CURRENT_BINARY_DIR}/uam_all.o
            ${NFSMW_UAM_OBJ}
    COMMAND ${CMAKE_COMMAND} -E remove ${CMAKE_CURRENT_BINARY_DIR}/uam_all.o
    DEPENDS ${NFSMW_UAM_LIB}
    COMMENT "libuam as one object with only its uam_ symbols")
  add_executable(nfsmw ${CORE_SOURCES} src/platform/platform_switch.cpp src/platform/audio_switch.cpp
                       src/platform/switch_heap.cpp src/gfx/dk_gles.cpp src/gfx/dk_glsl.cpp ${NFSMW_UAM_OBJ})
  # Every malloc in the program goes through src/platform/switch_heap.cpp
  # (blocks of 1 MiB and more in their own region of the heap: issue #1).
  target_link_options(nfsmw PRIVATE
    -Wl,--wrap=malloc,--wrap=free,--wrap=calloc,--wrap=realloc,--wrap=memalign
    -Wl,--wrap=aligned_alloc,--wrap=posix_memalign,--wrap=malloc_usable_size)
  target_compile_definitions(nfsmw PRIVATE NFSMW_VERSION="${NFSMW_VERSION}")
  target_include_directories(nfsmw PRIVATE src . external/dynarmic/src)
  target_compile_options(nfsmw PRIVATE -Wall -Wno-unused-function -ffunction-sections)
  # switch-mesa: EGL + the GL dispatch (glapi) + the nouveau driver interface.
  # The game's GL calls go straight to the GLESv2 entry points.
  find_package(OpenGL REQUIRED)
  find_library(NFSMW_GLESV2 GLESv2 REQUIRED)
  target_link_libraries(nfsmw PRIVATE dynarmic deko3d ${NFSMW_GLESV2} OpenGL::EGL nx)
  nx_generate_nacp(nfsmw.nacp
    NAME "NFS Most Wanted 2012 Loader"
    AUTHOR "SantiBros"
    VERSION "${NFSMW_VERSION}")
  # The port's file name on the SD card: sd:/switch/NFSMostWanted2012/NFSMostWanted2012.nro, one name for every
  # version since 0.4.0 (a forwarder keeps working after an update; it finds its files in the folder it is started
  # from, so both can be renamed). res/romfs is built into the .nro: the /proc and /sys files the game reads.
  nx_create_nro(nfsmw
    OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/NFSMostWanted2012.nro
    NACP nfsmw.nacp
    ICON ${CMAKE_CURRENT_SOURCE_DIR}/res/icon.jpg
    ROMFS ${CMAKE_CURRENT_SOURCE_DIR}/res/romfs)
  return()
endif()

# NFSMW_SWITCH_TEST=ON builds the desktop loader the way the Switch build
# works: no fastmem (page table), dual-mapped JIT code memory, and (for
# cross builds without GPU libraries) no-op GL.
option(NFSMW_SWITCH_TEST "Use the Switch memory/JIT model on Linux" OFF)
option(NFSMW_NO_GL "Build without OpenGL (smoke tests)" OFF)

add_executable(nfsmw ${CORE_SOURCES} src/platform/platform_linux.cpp)
target_compile_definitions(nfsmw PRIVATE NFSMW_VERSION="${NFSMW_VERSION}")
target_include_directories(nfsmw PRIVATE src . external/dynarmic/src)
target_link_libraries(nfsmw PRIVATE dynarmic pthread)
if(NOT NFSMW_NO_GL)
  target_link_libraries(nfsmw PRIVATE EGL GLESv2)
else()
  target_compile_definitions(nfsmw PRIVATE NFSMW_NO_GL)
endif()
if(NFSMW_SWITCH_TEST)
  target_compile_definitions(nfsmw PRIVATE NFSMW_SWITCH_MEMORY_MODEL)
  target_compile_definitions(dynarmic PRIVATE DYNARMIC_DUAL_MAPPED_CODE)
endif()
target_compile_options(nfsmw PRIVATE -Wall -Wno-unused-function)
# The /proc and /sys files the game reads (built into the .nro on the Switch).
target_compile_definitions(nfsmw PRIVATE NFSMW_ROMFS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/res/romfs")
