import os
import platform
import shutil
import subprocess
import sys
from typing import TYPE_CHECKING

from methods import get_compiler_version, print_error, print_info, print_warning, using_gcc
from platform_helpers import (
    add_lto_flags,
    build_deps_folder,
    detect_arch,
    require_llvm_for_thin_lto,
    try_add_accesskit,
    validate_arch,
)

if TYPE_CHECKING:
    from SCons.Script.SConscript import SConsEnvironment

# Each system package replaces a vendored copy when `builtin_<name>` is off.
TEXT_PACKAGES = [
    ("freetype", "freetype2"),
    ("graphite", "graphite2"),
    ("icu4c", "icu-i18n icu-uc"),
    ("harfbuzz", "harfbuzz harfbuzz-icu harfbuzz-raster harfbuzz-vector"),
]
DATA_PACKAGES = [("zstd", "libzstd")]
CODEC_PACKAGES = [
    ("libogg", "ogg"),
    ("libwebp", "libwebp"),
    ("libjpeg_turbo", "libturbojpeg"),
    ("mbedtls", "mbedtls mbedcrypto mbedx509"),
    ("wslay", "libwslay"),
    ("miniupnpc", "miniupnpc"),
    ("pcre2", "libpcre2-32"),  # wchar_t is 32 bits here, so the 16 bit library is not needed.
    ("recastnavigation", "recastnavigation"),
]

# Libraries that sowrap loads at run time. Without sowrap the system package must exist:
# (pkg-config name, defines, warning when the package is missing)
FONTCONFIG = (
    "fontconfig",
    ["FONTCONFIG_ENABLED"],
    "fontconfig development libraries not found. Disabling the system fonts support.",
)
ALSA = (
    "alsa",
    ["ALSA_ENABLED", "ALSAMIDI_ENABLED"],
    "ALSA development libraries not found. Disabling the ALSA audio driver.",
)
PULSEAUDIO = (
    "libpulse",
    ["PULSEAUDIO_ENABLED"],
    "PulseAudio development libraries not found. Disabling the PulseAudio audio driver.",
)
DBUS = ("dbus-1", ["DBUS_ENABLED"], "D-Bus development libraries not found. Disabling screensaver prevention.")
SPEECHD = (
    "speech-dispatcher",
    ["SPEECHD_ENABLED"],
    "speech-dispatcher development libraries not found. Disabling text to speech support.",
)
UDEV = (
    "libudev",
    ["UDEV_ENABLED"],
    "libudev development libraries not found. Disabling controller hotplugging support.",
)

# (pkg-config name, what the error calls it)
X11_PACKAGES = [
    ("x11", "X11 libraries"),
    ("xcursor", "Xcursor library"),
    ("xinerama", "Xinerama library"),
    ("xext", "Xext library"),
    ("xrandr", "XrandR library"),
    ("xrender", "XRender library"),
    ("xi", "Xi library"),
]
WAYLAND_PACKAGES = [
    ("wayland-client", "Wayland client library"),
    ("wayland-cursor", "Wayland cursor library"),
    ("wayland-egl", "Wayland EGL library"),
]

# (option, define, compile flag, link flag)
SANITIZERS = [
    ("use_asan", "ASAN_ENABLED", "-fsanitize=address,pointer-subtract,pointer-compare", "-fsanitize=address"),
    ("use_lsan", "LSAN_ENABLED", "-fsanitize=leak", "-fsanitize=leak"),
    ("use_tsan", "TSAN_ENABLED", "-fsanitize=thread", "-fsanitize=thread"),
]

# Folder names of the AccessKit SDK.
ACCESSKIT_ARCHES = {"arm64": "arm64", "arm32": "arm32", "rv64": "riscv64gc", "x86_64": "x86_64", "x86_32": "x86"}


def get_name():
    return "LinuxBSD"


def can_build():
    if os.name != "posix" or sys.platform == "darwin":
        return False

    if shutil.which("pkg-config") is None:
        print_error("pkg-config not found. Aborting.")
        return False

    return True


def get_opts():
    from SCons.Variables import BoolVariable, EnumVariable

    deps_folder = build_deps_folder(os.getenv("LOCALAPPDATA"))

    return [
        EnumVariable("linker", "Linker program", "default", ["default", "bfd", "gold", "lld", "mold"], ignorecase=2),
        BoolVariable("use_llvm", "Use the LLVM compiler", False),
        BoolVariable("use_static_cpp", "Link libgcc and libstdc++ statically for better portability", True),
        BoolVariable("use_coverage", "Test Orblit coverage", False),
        BoolVariable("use_ubsan", "Use LLVM/GCC compiler undefined behavior sanitizer (UBSAN)", False),
        BoolVariable("use_asan", "Use LLVM/GCC compiler address sanitizer (ASAN)", False),
        BoolVariable("use_lsan", "Use LLVM/GCC compiler leak sanitizer (LSAN)", False),
        BoolVariable("use_tsan", "Use LLVM/GCC compiler thread sanitizer (TSAN)", False),
        BoolVariable("use_msan", "Use LLVM compiler memory sanitizer (MSAN)", False),
        BoolVariable("use_sowrap", "Dynamically load system libraries", True),
        BoolVariable("alsa", "Use ALSA", True),
        BoolVariable("pulseaudio", "Use PulseAudio", True),
        BoolVariable("dbus", "Use D-Bus to handle screensaver and portal desktop settings", True),
        BoolVariable("speechd", "Use Speech Dispatcher for Text-to-Speech support", True),
        BoolVariable("fontconfig", "Use fontconfig for system fonts support", True),
        BoolVariable("udev", "Use udev for gamepad connection callbacks", True),
        BoolVariable("x11", "Enable X11 display", True),
        BoolVariable("wayland", "Enable Wayland display", True),
        BoolVariable("libdecor", "Enable libdecor support", True),
        BoolVariable("touch", "Enable touch events", True),
        BoolVariable("execinfo", "Use libexecinfo on systems where glibc is not available", False),
        # AccessKit talks to screen readers.
        (
            "accesskit_sdk_path",
            "Path to the AccessKit C SDK",
            os.path.join(deps_folder, "accesskit"),
        ),
    ]


def get_doc_classes():
    return [
        "EditorExportPlatformLinuxBSD",
    ]


def get_doc_path():
    return "doc_classes"


def get_flags():
    return {
        "arch": detect_arch(),
        "supported": ["library", "csharp"],
    }


def _set_word_size(env):
    # Cross compiling between word sizes is only supported on x86.
    host_is_64_bit = sys.maxsize > 2**32
    if host_is_64_bit and env["arch"] == "x86_32":
        env.Append(CCFLAGS=["-m32"])
        env.Append(LINKFLAGS=["-m32"])
    elif not host_is_64_bit and env["arch"] == "x86_64":
        env.Append(CCFLAGS=["-m64"])
        env.Append(LINKFLAGS=["-m64"])

    if env["arch"] == "rv64":
        # G is the general purpose set, C the common compressed instructions.
        env.Append(CCFLAGS=["-march=rv64gc"])


def _choose_compiler(env):
    # A clang in CXX means LLVM even when `use_llvm` was not given.
    if "CXX" in env and "clang" in os.path.basename(env["CXX"]):
        env["use_llvm"] = True

    if env["use_llvm"]:
        if "clang++" not in os.path.basename(env["CXX"]):
            env["CC"] = "clang"
            env["CXX"] = "clang++"
        env.extra_suffix = ".llvm" + env.extra_suffix


def _mold_wrapper_folder():
    """The folder holding mold's `ld`, which GCC is pointed at with -B."""
    for path in ["/usr/libexec", "/usr/local/libexec", "/usr/lib", "/usr/local/lib"]:
        if os.path.isfile(path + "/mold/ld"):
            return path + "/mold"
    for path in os.environ["PATH"].split(os.pathsep):
        if os.path.isfile(path + "/ld.mold"):
            return path
    print_error(
        "Couldn't locate mold installation path. Make sure it's installed in /usr, /usr/local or in PATH environment variable."
    )
    sys.exit(255)


def _use_linker(env):
    print("Using linker program: " + env["linker"])
    if env["linker"] == "mold" and using_gcc(env):
        version = get_compiler_version(env)
        # GCC before 12.1 does not know -fuse-ld=mold.
        if (version["major"], version["minor"]) < (12, 1):
            env.Append(LINKFLAGS=["-B" + _mold_wrapper_folder()])
            return
    env.Append(LINKFLAGS=[f"-fuse-ld={env['linker']}"])


def _add_ubsan(env):
    env.Append(CPPDEFINES=["UBSAN_ENABLED"])
    env.Append(
        CCFLAGS=[
            "-fsanitize=undefined,shift,shift-exponent,integer-divide-by-zero,unreachable,vla-bound,null,return,signed-integer-overflow,bounds,float-divide-by-zero,float-cast-overflow,nonnull-attribute,returns-nonnull-attribute,bool,enum,vptr,pointer-overflow,builtin"
        ]
    )
    env.Append(LINKFLAGS=["-fsanitize=undefined,vptr"])
    if env["use_llvm"]:
        env.Append(
            CCFLAGS=[
                "-fsanitize=nullability-return,nullability-arg,function,nullability-assign,implicit-integer-sign-change"
            ]
        )
    else:
        env.Append(CCFLAGS=["-fsanitize=bounds-strict"])


def _add_sanitizers(env):
    env.extra_suffix += ".san"

    # GCC's instrumented objects outgrow the 2 GB reach of the small code model.
    if not env["use_llvm"] and env["arch"] == "x86_64":
        env.Append(CCFLAGS=["-mcmodel=medium"])
        env.Append(LINKFLAGS=["-mcmodel=medium"])

    if env["use_ubsan"]:
        _add_ubsan(env)
    for option, define, compile_flag, link_flag in SANITIZERS:
        if env[option]:
            env.Append(CPPDEFINES=[define])
            env.Append(CCFLAGS=[compile_flag])
            env.Append(LINKFLAGS=[link_flag])

    if env["use_msan"] and env["use_llvm"]:
        env.Append(CPPDEFINES=["MSAN_ENABLED"])
        env.Append(CCFLAGS=["-fsanitize=memory", "-fsanitize-memory-track-origins", "-fsanitize-recover=memory"])
        env.Append(LINKFLAGS=["-fsanitize=memory"])


def _add_lto(env):
    if env["lto"] == "auto":  # Production builds get LTO.
        env["lto"] = "thin" if env["use_llvm"] else "full"
    if env["lto"] == "none":
        return

    require_llvm_for_thin_lto(env, print_error)
    if env["lto"] == "full" and not env["use_llvm"] and env.GetOption("num_jobs") > 1:
        env.Append(CCFLAGS=["-flto"])
        env.Append(LINKFLAGS=["-flto=" + str(env.GetOption("num_jobs"))])
    else:
        add_lto_flags(env)

    if not env["use_llvm"]:
        env["RANLIB"] = "gcc-ranlib"
        env["AR"] = "gcc-ar"


def _has_package(package):
    return subprocess.run(["pkg-config", "--exists", package], capture_output=True).returncode == 0


def _use_system_packages(env, packages):
    for name, modules in packages:
        if not env["builtin_" + name]:
            env.ParseConfig(f"pkg-config {modules} --cflags --libs")


def _add_system_data_libraries(env):
    _use_system_packages(env, TEXT_PACKAGES)
    if not env["builtin_icu4c"] or not env["builtin_harfbuzz"]:
        print_warning("System-provided icu4c or harfbuzz cause known issues for NativeExtension.")

    _use_system_packages(env, [("libpng", "libpng16"), ("enet", "libenet")])
    if not env["builtin_enet"]:
        print_warning(
            "System-provided ENet has its functionality limited to IPv4 only and no DTLS support, unless patched for Orblit."
        )
    _use_system_packages(env, DATA_PACKAGES)
    if env["brotli"]:
        _use_system_packages(env, [("brotli", "libbrotlicommon libbrotlidec")])


def _add_system_codec_libraries(env):
    # The order matters: theora needs vorbis and vorbis needs ogg, so a system copy of one
    # forces system copies of what it needs.
    if not env["builtin_libtheora"]:
        env["builtin_libogg"] = False
        env["builtin_libvorbis"] = False
        encoder = " theoraenc" if env.editor_build else ""
        env.ParseConfig(f"pkg-config theora theoradec{encoder} --cflags --libs")
    elif env["arch"] in ["x86_64", "x86_32"]:
        env["x86_libtheora_opt_gcc"] = True

    if not env["builtin_libvorbis"]:
        env["builtin_libogg"] = False
        encoder = " vorbisenc" if env.editor_build else ""
        env.ParseConfig(f"pkg-config vorbis vorbisfile{encoder} --cflags --libs")

    _use_system_packages(env, CODEC_PACKAGES)
    if not env["builtin_embree"] and env["arch"] in ["x86_64", "arm64"]:
        env.Append(LIBS=["embree4"])  # Embree ships no pkg-config file.
    _use_system_packages(env, [("openxr", "openxr")])


def _add_optional_library(env, option, library):
    package, defines, missing = library
    if not env[option]:
        return
    if env["use_sowrap"]:
        env.Append(CPPDEFINES=list(defines))
    elif _has_package(package):
        env.ParseConfig(f"pkg-config {package} --cflags --libs")
        env.Append(CPPDEFINES=list(defines))
    else:
        print_warning(missing)
        env[option] = False


def _add_xkbcommon(env):
    if env["use_sowrap"]:
        env.Append(CPPDEFINES=["XKB_ENABLED"])
    elif _has_package("xkbcommon"):
        env.ParseConfig("pkg-config xkbcommon --cflags --libs")
        env.Append(CPPDEFINES=["XKB_ENABLED"])
    elif env["wayland"]:
        print_error("libxkbcommon development libraries required by Wayland not found. Aborting.")
        sys.exit(255)
    else:
        print_warning(
            "libxkbcommon development libraries not found. Disabling dead key composition and key label support."
        )


def _add_sdl(env):
    if not env["builtin_sdl"]:
        if not _has_package("sdl3"):
            print_warning(
                "SDL3 development libraries not found, and `builtin_sdl` was explicitly disabled. Disabling SDL input driver support."
            )
            env["sdl"] = False
            return
        env.ParseConfig("pkg-config sdl3 --cflags --libs")
    env.Append(CPPDEFINES=["SDL_ENABLED"])


def _add_desktop_services(env):
    _add_optional_library(env, "fontconfig", FONTCONFIG)
    _add_optional_library(env, "alsa", ALSA)
    _add_optional_library(env, "pulseaudio", PULSEAUDIO)
    if env["pulseaudio"] and env["use_sowrap"]:
        env.Append(CPPDEFINES=["_REENTRANT"])
    if env["threads"]:  # D-Bus needs threads.
        _add_optional_library(env, "dbus", DBUS)
    _add_optional_library(env, "speechd", SPEECHD)
    _add_xkbcommon(env)
    if platform.system() == "Linux":
        _add_optional_library(env, "udev", UDEV)
    else:
        env["udev"] = False  # udev is Linux only.
    if env["sdl"]:
        _add_sdl(env)


def _require_package(env, package, label):
    if not _has_package(package):
        print_error(f"{label} not found. Aborting.")
        sys.exit(255)
    env.ParseConfig(f"pkg-config {package} --cflags --libs")


def _add_x11(env):
    if not env["use_sowrap"]:
        for package, label in X11_PACKAGES:
            _require_package(env, package, label)
    env.Append(CPPDEFINES=["X11_ENABLED"])


def _add_wayland(env):
    if env["use_sowrap"]:
        env.Prepend(CPPPATH=["#plugins/linuxbsd_headers/wayland/"])
        if env["libdecor"]:
            env.Prepend(CPPPATH=["#plugins/linuxbsd_headers/libdecor-0/"])
    else:
        if _has_package("libdecor-0"):
            env.ParseConfig("pkg-config libdecor-0 --cflags --libs")
        else:
            print_warning("libdecor development libraries not found. Disabling client-side decorations.")
            env["libdecor"] = False
        for package, label in WAYLAND_PACKAGES:
            _require_package(env, package, label)

    if env["libdecor"]:
        env.Append(CPPDEFINES=["LIBDECOR_ENABLED"])
    env.Append(CPPDEFINES=["WAYLAND_ENABLED"])
    env.Append(LIBS=["rt"])  # _allocate_shm_file needs it with glibc.


def _add_accesskit(env):
    if not try_add_accesskit(env, print_warning, gap=""):
        return
    if env["arch"] in ACCESSKIT_ARCHES:
        folder = ACCESSKIT_ARCHES[env["arch"]]
        env.Append(LIBPATH=[env["accesskit_sdk_path"] + f"/lib/linux/{folder}/static/"])
    env.Append(LIBS=["accesskit"])


def _add_rendering_drivers(env):
    if env["vulkan"]:
        env.Append(CPPDEFINES=["VULKAN_ENABLED"])
        if not env["use_volk"]:
            env.ParseConfig("pkg-config vulkan --cflags --libs")
        if not env["builtin_glslang"]:
            # glslang ships no pkg-config file.
            env.Append(LIBS=["glslang", "SPIRV", "glslang-default-resource-limits"])
    if env["opengl3"]:
        env.Append(CPPDEFINES=["GLES3_ENABLED"])


def _add_system_runtime(env):
    env.Append(LIBS=["pthread"])
    if platform.system() == "Linux":
        env.Append(LIBS=["dl"])

    # The crash handler needs backtraces. Only glibc has them built in.
    if platform.libc_ver()[0] == "glibc":
        env.Append(CPPDEFINES=["CRASH_HANDLER_ENABLED"])
    elif env["execinfo"]:
        env.Append(LIBS=["execinfo"])
        env.Append(CPPDEFINES=["CRASH_HANDLER_ENABLED"])
    else:
        print_info("Using `execinfo=no` disables the crash handler on platforms where glibc is missing.")

    if platform.system() == "FreeBSD":
        env.Append(LINKFLAGS=["-lkvm"])


def _link_cpp_runtime(env):
    needs_atomic = env["use_llvm"] and platform.system() != "FreeBSD"
    # Static runtimes make the binary portable between distributions.
    if env["use_static_cpp"]:
        env.Append(LINKFLAGS=["-static-libgcc", "-static-libstdc++"])
        if needs_atomic:
            env["LINKCOM"] = env["LINKCOM"] + " -l:libatomic.a"
    elif needs_atomic:
        env.Append(LIBS=["atomic"])


def _set_link_mode(env):
    # PIE costs speed on 32 bit targets, which are rare enough to skip it.
    if env["library_type"] == "executable" and env["arch"] not in ["x86_32", "arm32"]:
        env.Append(CCFLAGS=["-fPIE"], LINKFLAGS=["-pie"])
    env.Append(LINKFLAGS=["-Wl,-z,relro", "-Wl,-z,now"])

    if env["linker"] != "default":
        _use_linker(env)


def _add_instrumentation(env):
    if env["use_coverage"]:
        env.Append(CCFLAGS=["-ftest-coverage", "-fprofile-arcs"])
        env.Append(LINKFLAGS=["-ftest-coverage", "-fprofile-arcs"])
    if env["use_ubsan"] or env["use_asan"] or env["use_lsan"] or env["use_tsan"] or env["use_msan"]:
        _add_sanitizers(env)


def _check_features(env):
    if env["use_sowrap"]:
        env.Append(CPPDEFINES=["SOWRAP_ENABLED"])
    if env["wayland"] and not env.WhereIs("wayland-scanner"):
        print_warning("wayland-scanner not found. Disabling Wayland support.")
        env["wayland"] = False
    if env["touch"]:
        env.Append(CPPDEFINES=["TOUCH_ENABLED"])


def configure(env: "SConsEnvironment"):
    supported_arches = ["x86_32", "x86_64", "arm32", "arm64", "rv64", "ppc64", "loongarch64"]
    validate_arch(env["arch"], get_name(), supported_arches)

    _set_word_size(env)
    _choose_compiler(env)

    _set_link_mode(env)
    _add_instrumentation(env)

    env.Append(CCFLAGS=["-ffp-contract=off"])
    if env["library_type"] == "shared_library":
        env.Append(CCFLAGS=["-fPIC"])
    _add_lto(env)
    env.Append(CCFLAGS=["-pipe"])

    _check_features(env)

    _add_system_data_libraries(env)
    _add_system_codec_libraries(env)
    _add_desktop_services(env)
    # Libraries linked from here on should stay last.
    _use_system_packages(env, [("zlib", "zlib")])

    env.Prepend(CPPPATH=["#platform/linuxbsd"])
    if env["use_sowrap"]:
        env.Prepend(CPPPATH=["#plugins/linuxbsd_headers"])
    env.Append(CPPDEFINES=["LINUXBSD_ENABLED", "UNIX_ENABLED", ("_FILE_OFFSET_BITS", 64)])

    if env["x11"]:
        _add_x11(env)
    if env["wayland"]:
        _add_wayland(env)
    if env["accesskit"]:
        _add_accesskit(env)
    _add_rendering_drivers(env)
    _add_system_runtime(env)
    _link_cpp_runtime(env)
