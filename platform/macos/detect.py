import os
import sys
from typing import TYPE_CHECKING

from methods import detect_darwin_sdk_path, get_compiler_version, is_apple_clang, print_error, print_warning
from platform_helpers import (
    add_lto_flags,
    build_deps_folder,
    detect_arch,
    detect_mvk,
    try_add_accesskit,
    try_add_angle,
    validate_arch,
)

if TYPE_CHECKING:
    from SCons.Script.SConscript import SConsEnvironment

# The main thread stack size on every desktop platform.
STACK_SIZE = 8388608
STACK_SIZE_SANITIZERS = 30 * 1024 * 1024

# The oldest macOS each architecture is built for.
MINIMUM_MACOS = {"arm64": "13.0", "x86_64": "11.0"}
# Linked into every build.
FRAMEWORKS = [
    "Cocoa",
    "Carbon",
    "AudioUnit",
    "CoreAudio",
    "CoreMIDI",
    "IOKit",
    "GameController",
    "CoreHaptics",
    "CoreVideo",
    "AVFoundation",
    "CoreMedia",
    "QuartzCore",
    "Security",
    "UniformTypeIdentifiers",
    "IOSurface",
]


def get_name():
    return "macOS"


def can_build():
    if sys.platform == "darwin" or "OSXCROSS_ROOT" in os.environ or "APPLE_LLVM_CROSS" in os.environ:
        return True

    return False


def get_opts():
    from SCons.Variables import BoolVariable, EnumVariable

    deps_folder = build_deps_folder(os.getenv("LOCALAPPDATA"))

    return [
        ("osxcross_sdk", "OSXCross SDK version", "darwin16"),
        (("SWIFT_COMPILER", "SWIFT_FRONTEND"), "Path to the swiftc binary", ""),
        ("MACOS_SDK_PATH", "Path to the macOS SDK", ""),
        ("vulkan_sdk_path", "Path to the Vulkan SDK", ""),
        EnumVariable("macports_clang", "Build using Clang from MacPorts", "no", ["no", "5.0", "devel"], ignorecase=2),
        BoolVariable("use_ubsan", "Use LLVM/GCC compiler undefined behavior sanitizer (UBSAN)", False),
        BoolVariable("use_asan", "Use LLVM/GCC compiler address sanitizer (ASAN)", False),
        BoolVariable("use_tsan", "Use LLVM/GCC compiler thread sanitizer (TSAN)", False),
        BoolVariable("use_coverage", "Use instrumentation codes in the binary (e.g. for code coverage)", False),
        # AccessKit talks to screen readers.
        (
            "accesskit_sdk_path",
            "Path to the AccessKit C SDK",
            os.path.join(deps_folder, "accesskit"),
        ),
        (
            "angle_libs",
            "Path to the ANGLE static libraries",
            os.path.join(deps_folder, "angle"),
        ),
        (
            "bundle_sign_identity",
            "The 'Full Name', 'Common Name' or SHA-1 hash of the signing identity used to sign editor .app bundle.",
            "-",
        ),
        BoolVariable("generate_bundle", "Generate an APP bundle after building iOS/macOS binaries", False),
    ]


def get_doc_classes():
    return [
        "EditorExportPlatformMacOS",
    ]


def get_doc_path():
    return "doc_classes"


def get_flags():
    return {
        "arch": detect_arch(),
        "use_volk": False,
        "metal": True,
        "supported": ["library", "metal", "csharp"],
    }


def _target_arch(env):
    arch = env["arch"]
    print(f"Building for macOS {MINIMUM_MACOS[arch]}+.")
    flags = ["-arch", arch, f"-mmacosx-version-min={MINIMUM_MACOS[arch]}"]
    env.Append(ASFLAGS=flags)
    env.Append(CCFLAGS=flags)
    env.Append(LINKFLAGS=flags)


def _add_sdk(env):
    detect_darwin_sdk_path("macos", env)
    env.Append(CCFLAGS=["-isysroot", "$MACOS_SDK_PATH"])
    env.Append(LINKFLAGS=["-isysroot", "$MACOS_SDK_PATH"])


def _use_osxcross(env, ccache):
    root = os.environ.get("OSXCROSS_ROOT", "")
    cpu = "arm64" if env["arch"] == "arm64" else "x86_64"
    tools = root + f"/target/bin/{cpu}-apple-" + env["osxcross_sdk"] + "-"
    env["CC"] = ccache + tools + "cc"
    env["CXX"] = ccache + tools + "c++"
    env["AR"] = tools + "ar"
    env["RANLIB"] = tools + "ranlib"
    env["AS"] = tools + "as"


def _use_llvm_cross(env, ccache):
    """Cross compile from Linux with the clang on PATH, as the orblit-apple containers do.

    The target and the SDK go in as flags. The deployment target and the SDK version come
    from the version flag and the MACOS_SDK_PATH option.
    """
    env["CC"] = ccache + "clang"
    env["CXX"] = ccache + "clang++"
    env["AS"] = ccache + "clang"
    env["AR"] = "llvm-ar"
    env["RANLIB"] = "llvm-ranlib"

    target = env["arch"] + "-apple-darwin"
    env.Append(ASFLAGS=["-target", target])
    env.Append(CCFLAGS=["-target", target])
    env.Append(LINKFLAGS=["-target", target])
    _add_sdk(env)


def _use_native_clang(env, ccache):
    if env["macports_clang"] == "no":
        env["CC"] = ccache + "clang"
        env["CXX"] = ccache + "clang++"
    else:
        prefix = os.environ.get("MACPORTS_PREFIX", "/opt/local")
        tools = prefix + "/libexec/llvm-" + env["macports_clang"] + "/bin/"
        env["CC"] = tools + "clang"
        env["CXX"] = tools + "clang++"
        env["AR"] = tools + "llvm-ar"
        env["RANLIB"] = tools + "llvm-ranlib"
        env["AS"] = tools + "llvm-as"
    _add_sdk(env)


def _set_compiler(env):
    ccache = os.environ.get("CCACHE", "")
    if ccache != "":
        ccache += " "

    if "osxcross" in env:
        _use_osxcross(env, ccache)
    elif "APPLE_LLVM_CROSS" in os.environ:
        _use_llvm_cross(env, ccache)
    else:
        _use_native_clang(env, ccache)


def _add_sanitizers(env):
    env.extra_suffix += ".san"

    if env["use_ubsan"]:
        env.Append(CPPDEFINES=["UBSAN_ENABLED"])
        env.Append(
            CCFLAGS=[
                "-fsanitize=undefined,shift,shift-exponent,integer-divide-by-zero,unreachable,vla-bound,null,return,signed-integer-overflow,bounds,float-divide-by-zero,float-cast-overflow,nonnull-attribute,returns-nonnull-attribute,bool,enum,vptr,pointer-overflow,builtin"
            ]
        )
        env.Append(LINKFLAGS=["-fsanitize=undefined"])
        env.Append(CCFLAGS=["-fsanitize=nullability-return,nullability-arg,function,nullability-assign"])

    if env["use_asan"]:
        env.Append(CPPDEFINES=["ASAN_ENABLED"])
        env.Append(CCFLAGS=["-fsanitize=address,pointer-subtract,pointer-compare"])
        env.Append(LINKFLAGS=["-fsanitize=address"])

    if env["use_tsan"]:
        env.Append(CPPDEFINES=["TSAN_ENABLED"])
        env.Append(CCFLAGS=["-fsanitize=thread"])
        env.Append(LINKFLAGS=["-fsanitize=thread"])


def _add_accesskit(env):
    if try_add_accesskit(env, print_warning, python="python3"):
        library = env["accesskit_sdk_path"] + f"/lib/macos/{env['arch']}/static/"
        env.Append(LINKFLAGS=["-L" + library, "-laccesskit"])


def _framework_flags(names):
    return [flag for name in names for flag in ("-framework", name)]


def _add_angle(env):
    folder = try_add_angle(env, "macos", python="python3")
    if folder:
        env.Append(LINKFLAGS=["-L" + folder])
        env.Append(LINKFLAGS=[f"-l{name}.macos." + env["arch"] for name in ["ANGLE", "EGL", "GLES"]])


def _add_moltenvk(env):
    env.Append(LINKFLAGS=["-lMoltenVK"])
    for variant in ["macos-arm64_x86_64", "macos-" + env["arch"]]:
        framework = detect_mvk(env, variant)
        if framework != "":
            env.Append(LINKFLAGS=["-L" + os.path.join(framework, variant)])
            return
    print_error(
        "MoltenVK SDK installation directory not found, use 'vulkan_sdk_path' SCons parameter to specify SDK path."
    )
    sys.exit(255)


def _add_rendering_drivers(env):
    if env["opengl3"]:
        env.Append(CPPDEFINES=["GLES3_ENABLED"])
        if env["angle"]:
            _add_angle(env)

    env.Append(LINKFLAGS=["-rpath", "@executable_path/../Frameworks", "-rpath", "@executable_path"])

    if env["metal"] and env["arch"] != "arm64":
        print_warning("Target architecture '{}' does not support the Metal rendering driver".format(env["arch"]))
        env["metal"] = False

    # ANGLE and MoltenVK both draw through Metal.
    frameworks = set()
    if env["opengl3"] and env["angle"]:
        frameworks.add("Metal")
    if env["metal"]:
        env.AppendUnique(CPPDEFINES=["METAL_ENABLED"])
        frameworks.update(["Metal", "MetalKit", "MetalFX"])
        env.Prepend(CPPPATH=["#plugins/spirv-cross"])
    if env["vulkan"]:
        env.AppendUnique(CPPDEFINES=["VULKAN_ENABLED"])
        frameworks.add("Metal")
        if not env["use_volk"]:
            _add_moltenvk(env)

    if frameworks:
        env.Append(LINKFLAGS=_framework_flags(sorted(frameworks)))


def _work_around_linker(env):
    version = get_compiler_version(env)
    # The linker of Xcode 15.0 is broken.
    if is_apple_clang(env) and version["apple_major"] == 1500 and version["apple_minor"] == 0:
        env.Prepend(LINKFLAGS=["-ld_classic"])
    if env.dev_build:
        env.Prepend(LINKFLAGS=["-Xlinker", "-no_deduplicate"])


def _add_instrumentation(env):
    sanitized = env["use_ubsan"] or env["use_asan"] or env["use_tsan"]
    if sanitized:
        _add_sanitizers(env)
    if env["library_type"] == "executable":
        stack = STACK_SIZE_SANITIZERS if sanitized else STACK_SIZE
        env.Append(LINKFLAGS=["-Wl,-stack_size," + hex(stack)])
    if env["use_coverage"]:
        env.Append(CCFLAGS=["-ftest-coverage", "-fprofile-arcs"])
        env.Append(LINKFLAGS=["-ftest-coverage", "-fprofile-arcs"])


def configure(env: "SConsEnvironment"):
    validate_arch(env["arch"], get_name(), ["x86_64", "arm64"])

    # Modules read this too.
    if "OSXCROSS_ROOT" in os.environ:
        env["osxcross"] = True

    _target_arch(env)
    env.Append(CCFLAGS=["-ffp-contract=off"])
    env.Append(CCFLAGS=["-fobjc-arc", "-fvisibility=hidden"])

    _work_around_linker(env)

    _set_compiler(env)

    if env["lto"] == "auto":  # What LTO gains on macOS is not measured yet.
        env["lto"] = "none"
    add_lto_flags(env)

    _add_instrumentation(env)

    if env["accesskit"]:
        _add_accesskit(env)
    if env["builtin_libtheora"] and env["arch"] == "x86_64":
        env["x86_libtheora_opt_gcc"] = True
    if env["sdl"]:
        env.Append(CPPDEFINES=["SDL_ENABLED"])
        env.Append(LINKFLAGS=["-framework", "ForceFeedback"])

    env.Prepend(CPPPATH=["#platform/macos"])
    env.Append(CPPDEFINES=["MACOS_ENABLED", "UNIX_ENABLED", "COREAUDIO_ENABLED", "COREMIDI_ENABLED"])
    env.Append(LINKFLAGS=_framework_flags(FRAMEWORKS))
    env.Append(LIBS=["pthread", "z"])
    _add_rendering_drivers(env)
