import os
import platform
import subprocess
import sys
from typing import TYPE_CHECKING

from methods import print_error, print_warning
from platform_helpers import add_lto_flags, build_deps_folder, try_add_accesskit, validate_arch

if TYPE_CHECKING:
    from SCons.Script.SConscript import SConsEnvironment

# The folder each architecture has in the AccessKit and Swappy downloads.
ANDROID_ABIS = {"arm64": "arm64-v8a", "arm32": "armeabi-v7a", "x86_32": "x86", "x86_64": "x86_64"}
TARGET_TRIPLES = {
    "arm32": "armv7a-linux-androideabi",
    "arm64": "aarch64-linux-android",
    "x86_32": "i686-linux-android",
    "x86_64": "x86_64-linux-android",
}


def get_name():
    return "Android"


def can_build():
    return os.path.exists(get_env_android_sdk_root())


def get_tools(env: "SConsEnvironment"):
    return ["clang", "clang++", "as", "ar", "link"]


def get_opts():
    from SCons.Variables import BoolVariable

    deps_folder = build_deps_folder(os.getenv("LOCALAPPDATA"))

    return [
        ("ANDROID_HOME", "Path to the Android SDK", get_env_android_sdk_root()),
        (
            "ndk_platform",
            'Target platform (android-<api>, e.g. "android-' + str(get_min_target_api()) + '")',
            "android-" + str(get_min_target_api()),
        ),
        BoolVariable("store_release", "Editor build for Google Play Store (for official builds only)", False),
        BoolVariable(
            ("generate_android_binaries", "generate_apk"),
            "Generate APK, AAB & AAR binaries after building Android library by calling Gradle",
            False,
        ),
        BoolVariable("swappy", "Use Swappy Frame Pacing library", False),
        # AccessKit talks to screen readers.
        (
            "accesskit_sdk_path",
            "Path to the AccessKit C SDK",
            os.path.join(deps_folder, "accesskit"),
        ),
    ]


def get_doc_classes():
    return [
        "EditorExportPlatformAndroid",
    ]


def get_doc_path():
    return "doc_classes"


# The SDK folder the environment points at.
def get_env_android_sdk_root():
    return os.environ.get("ANDROID_HOME", os.environ.get("ANDROID_SDK_ROOT", ""))


def get_min_sdk_version(platform):
    return int(platform.split("-")[1])


def get_android_ndk_root(env: "SConsEnvironment"):
    return os.path.join(env["ANDROID_HOME"], "ndk", get_ndk_version())


# config.gradle in platform/android/java/app holds the same value.
def get_ndk_version():
    return "29.0.14206865"


# config.gradle in platform/android/java/app holds the same value.
def get_min_target_api():
    return 24


def get_flags():
    return {
        "arch": "arm64",
        "target": "template_debug",
        "supported": ["csharp"],
    }


def install_ndk_if_needed(env: "SConsEnvironment"):
    ndk_root = get_android_ndk_root(env)
    if not os.path.exists(ndk_root):
        extension = ".bat" if os.name == "nt" else ""
        sdkmanager = os.path.join(env["ANDROID_HOME"], "cmdline-tools", "latest", "bin", "sdkmanager" + extension)
        if not os.path.exists(sdkmanager):
            print_error(
                f'Cannot find "{sdkmanager}". Please ensure ANDROID_HOME is correct and cmdline-tools'
                f' are installed, or install NDK version "{get_ndk_version()}" manually.'
            )
            sys.exit(255)
        print("Installing Android NDK...")
        subprocess.check_call([sdkmanager, "ndk;" + get_ndk_version()])
    env["ANDROID_NDK_ROOT"] = ndk_root


def detect_swappy():
    libraries = [f"plugins/swappy-frame-pacing/{abi}/libswappy_static.a" for abi in ANDROID_ABIS.values()]
    return all([os.path.isfile(library) for library in libraries])


def should_enable_perfetto(env: "SConsEnvironment"):
    from SCons.Script import ARGUMENTS

    profiler = ARGUMENTS.get("profiler")
    if profiler is not None:
        return profiler == "perfetto"
    return bool(env.debug_features and not env["store_release"] and not env["production"])


def detect_perfetto():
    return os.path.exists("plugins/perfetto")


def _ndk_host_folder():
    """The NDK's name for the machine that runs the build."""
    if sys.platform.startswith("linux"):
        return "linux-x86_64"
    if sys.platform.startswith("darwin"):
        return "darwin-x86_64"
    if sys.platform.startswith("win"):
        return "windows-x86_64" if platform.machine().endswith("64") else "windows"
    print_error(f'The Android NDK has no tools for this host: "{sys.platform}".')
    sys.exit(255)


def _set_toolchain(env):
    host = _ndk_host_folder()
    tools = os.path.join(env["ANDROID_NDK_ROOT"], "toolchains", "llvm", "prebuilt", host, "bin")
    env["CC"] = os.path.join(tools, "clang")
    env["CXX"] = os.path.join(tools, "clang++")
    env["AR"] = os.path.join(tools, "llvm-ar")
    env["RANLIB"] = os.path.join(tools, "llvm-ranlib")
    env["AS"] = os.path.join(tools, "clang")


def _add_profiler(env):
    if not should_enable_perfetto(env):
        return
    if detect_perfetto():
        env["profiler"] = "perfetto"
        env["profiler_path"] = os.path.abspath("plugins/perfetto")
    else:
        print_warning(
            f"Perfetto not detected! It is recommended you run `python {os.path.join('dist', 'scripts', 'install_perfetto.py')}` to download and install Perfetto before compiling.\n"
        )


def _check_swappy(env, has_swappy):
    if has_swappy:
        return
    print_warning(
        f"Swappy Frame Pacing not detected! It is strongly recommended you run `python {os.path.join('dist', 'scripts', 'install_swappy_android.py')}` to download and install Swappy before compiling.\n"
        + "Without Swappy, Orblit apps on Android will inevitably suffer stutter and struggle to keep a consistent framerate. Although Swappy cannot guarantee your app will be stutter-free, not having Swappy will guarantee there will be stutter even on the best phones and the most simple of scenes."
    )
    if env["swappy"]:
        print_error("Use build option `swappy=no` to ignore missing Swappy dependency and build without it.")
        sys.exit(255)


def _add_accesskit(env):
    if not try_add_accesskit(env, print_warning, gap=""):
        return
    env.Append(LIBPATH=[env["accesskit_sdk_path"] + f"/lib/android/{ANDROID_ABIS[env['arch']]}/static/"])
    env.Append(LIBS=["accesskit"])


def _add_arch_flags(env):
    if env["arch"] == "arm32":
        env.Append(CCFLAGS=["-march=armv7-a", "-mfloat-abi=softfp"])
        env.Append(CPPDEFINES=["__ARM_ARCH_7__", "__ARM_ARCH_7A__", "__ARM_NEON__"])
    elif env["arch"] == "arm64":
        env.Append(CCFLAGS=["-mfix-cortex-a53-835769"])
        env.Append(CPPDEFINES=["__ARM_ARCH_8A__"])


def _add_rendering_drivers(env, has_swappy):
    if env["vulkan"]:
        env.Append(CPPDEFINES=["VULKAN_ENABLED"])
        if has_swappy:
            env.Append(CPPDEFINES=["SWAPPY_FRAME_PACING_ENABLED"])
            env.Append(LIBS=["swappy_static"])
        if not env["use_volk"]:
            env.Append(LIBS=["vulkan"])
    if env["opengl3"]:
        env.Append(CPPDEFINES=["GLES3_ENABLED"])
        env.Append(LIBS=["GLESv3"])


def configure(env: "SConsEnvironment"):
    validate_arch(env["arch"], get_name(), ["x86_32", "x86_64", "arm32", "arm64"])

    lowest = get_min_target_api()
    if get_min_sdk_version(env["ndk_platform"]) < lowest:
        print_warning(f"Minimum supported Android target api is {lowest}. Forcing target api {lowest}.")
        env["ndk_platform"] = "android-" + str(lowest)

    install_ndk_if_needed(env)

    target = ["-target", TARGET_TRIPLES[env["arch"]] + str(get_min_sdk_version(env["ndk_platform"]))]
    env.Append(ASFLAGS=[target, "-c"])
    env.Append(CCFLAGS=target)
    env.Append(LINKFLAGS=target)

    if env["lto"] == "auto":  # What LTO gains on Android is not measured yet.
        env["lto"] = "none"
    add_lto_flags(env)

    env["SHLIBSUFFIX"] = ".so"
    if env["PLATFORM"] == "win32":
        env.use_windows_spawn_fix()
    _set_toolchain(env)
    env.Append(
        CCFLAGS=["-fpic", "-ffunction-sections", "-funwind-tables", "-fstack-protector-strong", "-fvisibility=hidden"]
    )

    _add_profiler(env)
    has_swappy = detect_swappy()
    _check_swappy(env, has_swappy)
    if get_min_sdk_version(env["ndk_platform"]) >= 24:
        env.Append(CPPDEFINES=[("_FILE_OFFSET_BITS", 64)])

    if env["accesskit"]:
        _add_accesskit(env)
    _add_arch_flags(env)
    if has_swappy:
        env.Append(LIBPATH=["#plugins/swappy-frame-pacing/" + ANDROID_ABIS[env["arch"]]])

    env.Append(CCFLAGS=["-ffp-contract=off"])
    env.Append(LINKFLAGS=["-Wl,--gc-sections", "-Wl,--no-undefined", "-Wl,-z,now"])
    env.Append(LINKFLAGS=["-Wl,--build-id", "-Wl,-soname,liborblit_android.so"])
    env.Prepend(CPPPATH=["#platform/android"])
    env.Append(CPPDEFINES=["ANDROID_ENABLED", "UNIX_ENABLED"])
    env.Append(LIBS=["OpenSLES", "EGL", "android", "log", "z", "dl"])
    _add_rendering_drivers(env, has_swappy)
