import os
import sys
from typing import TYPE_CHECKING

from methods import detect_darwin_sdk_path, detect_darwin_toolchain_path, print_error, print_warning
from platform_helpers import add_lto_flags, build_deps_folder, missing_driver_message, validate_arch

if TYPE_CHECKING:
    from SCons.Script.SConscript import SConsEnvironment

X86_64_FLAGS = (
    "-fobjc-arc -arch x86_64 -fobjc-abi-version=2 -fobjc-legacy-dispatch -fmessage-length=0"
    " -fpascal-strings -fblocks -fasm-blocks -isysroot $APPLE_SDK_PATH"
)
ARM64_FLAGS = (
    "-fobjc-arc -arch arm64 -fmessage-length=0 -fdiagnostics-print-source-range-info"
    " -fdiagnostics-show-category=id -fdiagnostics-parseable-fixits -fpascal-strings -fblocks"
    " -fvisibility=hidden -MMD -MT dependencies -isysroot $APPLE_SDK_PATH"
)


def get_name():
    return "iOS"


def can_build():
    if sys.platform == "darwin" or ("OSXCROSS_IOS" in os.environ):
        return True

    return False


def get_opts():
    from SCons.Variables import BoolVariable

    deps_folder = build_deps_folder(os.getenv("LOCALAPPDATA"))

    return [
        ("vulkan_sdk_path", "Path to the Vulkan SDK", ""),
        (("SWIFT_COMPILER", "SWIFT_FRONTEND"), "Path to the swiftc binary", ""),
        # For example /Applications/Xcode.app/Contents/Developer/Toolchains/XcodeDefault.xctoolchain
        (("APPLE_TOOLCHAIN_PATH", "IOS_TOOLCHAIN_PATH"), "Path to the Apple toolchain", ""),
        (("APPLE_SDK_PATH", "IOS_SDK_PATH"), "Path to the iOS SDK", ""),
        (("apple_target_triple", "ios_triple"), "Triple for the corresponding target Apple platform toolchain", ""),
        BoolVariable(("simulator", "ios_simulator"), "Build for Simulator", False),
        BoolVariable("generate_bundle", "Generate an APP bundle after building iOS/macOS binaries", False),
        # AccessKit talks to screen readers.
        (
            "accesskit_sdk_path",
            "Path to the AccessKit C SDK",
            os.path.join(deps_folder, "accesskit"),
        ),
    ]


def get_doc_classes():
    return [
        "EditorExportPlatformIOS",
    ]


def get_doc_path():
    return "doc_classes"


def get_flags():
    return {
        "arch": "arm64",
        "target": "template_debug",
        "use_volk": False,
        "metal": True,
        "supported": ["metal", "csharp"],
        "builtin_pcre2_with_jit": False,
    }


def _set_compiler(env):
    # Modules read this too.
    if "OSXCROSS_IOS" in os.environ:
        env["osxcross"] = True

    env["ENV"]["PATH"] = env["APPLE_TOOLCHAIN_PATH"] + "/Developer/usr/bin/:" + env["ENV"]["PATH"]
    tools = "$APPLE_TOOLCHAIN_PATH/usr/bin/${apple_target_triple}"
    # No ccache wrappers ship for this toolchain, so the ccache binary leads each command.
    ccache = os.environ.get("CCACHE")
    launcher = "" if ccache is None else ccache + " "
    env["CC"] = launcher + tools + "clang"
    env["CXX"] = launcher + tools + "clang++"
    env["S_compiler"] = launcher + tools + "clang"
    env["AR"] = tools + "ar"
    env["RANLIB"] = tools + "ranlib"


def _set_target(env):
    if env["simulator"]:
        env["APPLE_PLATFORM"] = "iossimulator"
        minimum = "-mios-simulator-version-min=15.0"
        env.Append(CPPDEFINES=["IOS_SIMULATOR"])
        env.extra_suffix = ".simulator" + env.extra_suffix
    else:
        env["APPLE_PLATFORM"] = "ios"
        minimum = "-miphoneos-version-min=15.0"
    env.Append(ASFLAGS=[minimum])
    env.Append(CCFLAGS=[minimum])
    detect_darwin_sdk_path(env["APPLE_PLATFORM"], env)


def _add_arch_flags(env):
    if env["arch"] == "arm64":
        env.Append(CCFLAGS=ARM64_FLAGS.split())
        env.Append(ASFLAGS=["-arch", "arm64"])
        return

    if not env["simulator"]:
        print_error("Building for iOS with 'arch=x86_64' requires 'simulator=yes'.")
        sys.exit(255)
    env["ENV"]["MACOSX_DEPLOYMENT_TARGET"] = "11.0"
    env.Append(CCFLAGS=X86_64_FLAGS.split())
    env.Append(ASFLAGS=["-arch", "x86_64"])


def _framework_headers(names):
    return [f"$APPLE_SDK_PATH/System/Library/Frameworks/{name}.framework/Headers" for name in names]


def _add_accesskit(env):
    sdk = env["accesskit_sdk_path"]
    if os.path.isdir(os.path.join(sdk, "lib", "ios", "AccessKit.xcframework")):
        env.Prepend(CPPPATH=[os.path.join(sdk, "include")])
        env.Append(CPPDEFINES=["ACCESSKIT_ENABLED"])
        return
    print_warning(missing_driver_message("screen reader support driver", "accesskit", "python3", ""))
    env["accesskit"] = False


def _add_rendering_drivers(env):
    if env["metal"] and env["simulator"]:
        print_warning("iOS Simulator does not support the Metal rendering driver")
        env["metal"] = False
    if env["metal"]:
        env.AppendUnique(CPPDEFINES=["METAL_ENABLED"])
        env.Prepend(CPPPATH=_framework_headers(["Metal", "MetalFX", "QuartzCore"]))
        env.Prepend(CPPPATH=["#plugins/spirv-cross"])

    if env["vulkan"] and env["simulator"]:
        print_warning("iOS Simulator does not support the Vulkan rendering driver")
        env["vulkan"] = False
    if env["vulkan"]:
        env.AppendUnique(CPPDEFINES=["VULKAN_ENABLED"])

    if env["opengl3"]:
        env.Append(CPPDEFINES=["GLES3_ENABLED", "GLES_SILENCE_DEPRECATION"])
        env.Append(CCFLAGS=["-Wno-module-import-in-extern-c"])
        env.Prepend(CPPPATH=_framework_headers(["OpenGLES"]))


def _add_sdl(env):
    if env["builtin_sdl"]:
        env.Append(CPPDEFINES=["SDL_ENABLED"])
    else:
        print_warning("`builtin_sdl` was explicitly disabled. Disabling SDL input driver support.")
        env["sdl"] = False


def configure(env: "SConsEnvironment"):
    validate_arch(env["arch"], get_name(), ["x86_64", "arm64"])
    detect_darwin_toolchain_path(env)

    if env["lto"] == "auto":  # LTO makes linking in Xcode very slow.
        env["lto"] = "none"
    add_lto_flags(env)

    _set_compiler(env)
    _set_target(env)
    env.Append(CCFLAGS=["-ffp-contract=off"])
    _add_arch_flags(env)
    # The SDK's ABS, MAX and MIN macros clash with ours.
    env.Append(CCFLAGS=["-Wno-ambiguous-macro"])

    env.Prepend(CPPPATH=["$APPLE_SDK_PATH/usr/include"] + _framework_headers(["AudioUnit"]))
    env.Prepend(CPPPATH=["#platform/ios"])
    env.Append(CPPDEFINES=["IOS_ENABLED", "APPLE_EMBEDDED_ENABLED", "UNIX_ENABLED", "COREAUDIO_ENABLED"])

    if env["accesskit"]:
        _add_accesskit(env)
    _add_rendering_drivers(env)
    if env["sdl"]:
        _add_sdl(env)
