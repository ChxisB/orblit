import os
import re
import subprocess
import sys
from typing import TYPE_CHECKING

import methods
from methods import print_error, print_warning
from platform_helpers import (
    add_lto_flags,
    build_deps_folder,
    detect_arch,
    require_llvm_for_thin_lto,
    try_add_accesskit,
    try_add_angle,
    validate_arch,
)

if TYPE_CHECKING:
    from SCons.Script.SConscript import SConsEnvironment

# The main thread stack size on every desktop platform.
STACK_SIZE = 8388608
STACK_SIZE_SANITIZERS = 30 * 1024 * 1024

MINGW_PREFIXES = {
    "x86_64": "x86_64-w64-mingw32-",
    "x86_32": "i686-w64-mingw32-",
    "arm32": "armv7-w64-mingw32-",
    "arm64": "aarch64-w64-mingw32-",
}
WINDRES_TARGETS = {
    "x86_32": "pe-i386",
    "x86_64": "pe-x86-64",
    "arm32": "armv7-w64-mingw32",
    "arm64": "aarch64-w64-mingw32",
}
# What a Visual Studio prompt calls each target.
MSVC_ARCH_ALIASES = {
    "amd64": "x86_64",
    "i386": "x86_32",
    "i486": "x86_32",
    "i586": "x86_32",
    "i686": "x86_32",
    "x86": "x86_32",
    "x64": "x86_64",
    "x86_64": "x86_64",
    "arm": "arm32",
    "arm64": "arm64",
    "aarch64": "arm64",
}
# What each MSYS2 environment targets.
MSYS_ARCH_ALIASES = {
    "mingw32": "x86_32",
    "mingw64": "x86_64",
    "ucrt64": "x86_64",
    "clang64": "x86_64",
    "clang32": "x86_32",
    "clangarm64": "arm64",
}
# The oldest SCons that knows each Visual Studio release.
SCONS_FOR_MSVC = {"14.3": ("2022", (4, 8, 0)), "14.5": ("2026", (4, 10, 1))}
# Folder names of the AccessKit SDK.
ACCESSKIT_ARCHES = {"arm64": "arm64", "x86_64": "x86_64", "x86_32": "x86"}

MSVC_LIBS = [
    "winmm",
    "dsound",
    "kernel32",
    "ole32",
    "oleaut32",
    "sapi",
    "user32",
    "gdi32",
    "IPHLPAPI",
    "Shlwapi",
    "Shcore",
    "wsock32",
    "Ws2_32",
    "shell32",
    "advapi32",
    "dinput8",
    "dxguid",
    "imm32",
    "bcrypt",
    "Crypt32",
    "Avrt",
    "dwmapi",
    "dwrite",
    "wbemuuid",
    "ntdll",
    "hid",
    "mincore",
]
MINGW_LIBS = [
    "mingw32",
    "dsound",
    "ole32",
    "d3d9",
    "winmm",
    "gdi32",
    "iphlpapi",
    "shell32",
    "shlwapi",
    "shcore",
    "wsock32",
    "ws2_32",
    "kernel32",
    "oleaut32",
    "sapi",
    "dinput8",
    "dxguid",
    "ksuser",
    "imm32",
    "bcrypt",
    "crypt32",
    "avrt",
    "uuid",
    "dwmapi",
    "dwrite",
    "wbemuuid",
    "ntdll",
    "hid",
    "mincore",
]
ACCESSKIT_LIBS = ["accesskit", "runtimeobject", "propsys", "oleaut32", "user32", "userenv", "ntdll"]

# cl and link echo what they work on. These tell that echo from a warning.
REDIRECT_RE = re.compile(r"^[12]?>")
CL_ECHO_RE = re.compile(r"^.+\.(c|cc|cpp|cxx|c[+]{2})$", re.IGNORECASE)
LINK_ECHO_RE = re.compile(r'\s{3}\S.+\s(?:"[^"]+.lib"|\S+.lib)\s.+\s(?:"[^"]+.exp"|\S+.exp)')


def get_name():
    return "Windows"


def try_cmd(test, prefix, arch, check_clang=False):
    """True when the command runs for one of the MinGW targets."""
    archs = [arch] if arch else ["x86_64", "x86_32", "arm64", "arm32"]
    if os.name == "nt":
        archs += [""]

    for candidate in archs:
        try:
            process = subprocess.Popen(
                get_mingw_bin_prefix(prefix, candidate) + test,
                shell=True,
                stderr=subprocess.PIPE,
                stdout=subprocess.PIPE,
            )
            out, _ = process.communicate()
        except Exception:
            continue
        if process.returncode == 0:
            return not check_clang or out.startswith(b"clang")

    return False


def can_build():
    if os.name == "nt":
        return True
    if os.name != "posix":
        return False
    # Cross compiling needs MinGW-w64. The older MinGW32 is not supported.
    prefix = os.getenv("MINGW_PREFIX", "")
    return try_cmd("gcc --version", prefix, "") or try_cmd("clang --version", prefix, "")


def get_mingw_bin_prefix(prefix, arch):
    bin_prefix = (os.path.normpath(os.path.join(prefix, "bin")) + os.sep) if prefix else ""
    return bin_prefix + (MINGW_PREFIXES[arch] if arch else "")


def get_detected(env: "SConsEnvironment", tool: str) -> str:
    checks = [
        get_mingw_bin_prefix(env["mingw_prefix"], env["arch"]) + tool,
        get_mingw_bin_prefix(env["mingw_prefix"], "") + tool,
    ]
    return str(env.Detect(checks) or "")


def _msvc_prompt_arch():
    """The target of the Visual Studio prompt SCons runs in, from the three places it shows."""
    tools = os.getenv("VCTOOLSINSTALLDIR")
    if not tools:
        return ""
    for variable in ["Platform", "VSCMD_ARG_TGT_ARCH"]:
        arch = MSVC_ARCH_ALIASES.get((os.getenv(variable) or "").lower())
        if arch:
            return arch
    path = os.getenv("PATH")
    start = path.upper().find(tools.upper() + "BIN\\HOST")
    if start == -1:
        return ""
    folder = path[start:].split(";")[0].rsplit("\\", 1)[-1].lower()
    return MSVC_ARCH_ALIASES.get(folder, "")


def detect_build_env_arch():
    return _msvc_prompt_arch() or MSYS_ARCH_ALIASES.get((os.getenv("MSYSTEM") or "").lower(), "")


def check_mssdk_version(env, version, msvc_ver):
    """Return the Windows SDK to build with, the newest installed one unless one is named."""
    from SCons.Tool.MSCommon.MSVC.WinSDK import get_msvc_sdk_version_list

    installed = get_msvc_sdk_version_list(msvc_ver, False)
    if not installed:
        return ""
    mssdk = installed[0] if version == "" else version
    if mssdk not in installed:
        print_error(f"Specified Windows SDK version {mssdk} is not installed, installed versions are: {installed}.")
        sys.exit(255)

    print(f"Using Visual Studio {msvc_ver} with Windows SDK {mssdk}.")
    return mssdk


def get_tools(env: "SConsEnvironment"):
    from SCons.Tool.MSCommon import msvc_exists
    from SCons.Tool.MSCommon.vc import get_default_version

    if os.name != "nt" or env.get("use_mingw") or not msvc_exists():
        return ["mingw"]

    msvc_ver = env.get("msvc_version") or get_default_version(env)
    year, needed = SCONS_FOR_MSVC.get(msvc_ver, ("", (0, 0, 0)))
    if env.scons_version < needed:
        number = ".".join(str(part) for part in needed)
        print_error(f"Visual Studio {year} requires SCons {number}+, please update your SCons version.")
        sys.exit(255)

    env["TARGET_ARCH"] = {"x86_32": "x86", "arm32": "arm"}.get(env["arch"], env["arch"])
    env["MSVC_VERSION"] = env["MSVS_VERSION"] = env.get("msvc_version")
    env["MSVC_SDK_VERSION"] = check_mssdk_version(env, env.get("mssdk_version"), msvc_ver)

    return ["msvc", "mslink", "mslib"]


def get_opts():
    from SCons.Variables import BoolVariable, EnumVariable

    mingw = os.getenv("MINGW_PREFIX", "")
    # MSYS2 also sets LOCALAPPDATA, but its downloads go in the repository.
    deps_folder = build_deps_folder(None if os.getenv("MSYSTEM") else os.getenv("LOCALAPPDATA"))

    return [
        ("mingw_prefix", "MinGW prefix", mingw),
        EnumVariable("windows_subsystem", "Windows subsystem", "gui", ["gui", "console"], ignorecase=2),
        ("msvc_version", "MSVC version to use. Handled automatically by SCons if omitted.", ""),
        ("mssdk_version", "Windows SDK version to use. Handled automatically by SCons if omitted.", ""),
        BoolVariable("use_mingw", "Use the Mingw compiler, even if MSVC is installed.", False),
        BoolVariable("use_llvm", "Use the LLVM compiler", False),
        BoolVariable("use_static_cpp", "Link MinGW/MSVC C++ runtime libraries statically", True),
        BoolVariable("use_asan", "Use address sanitizer (ASAN)", False),
        BoolVariable("use_ubsan", "Use LLVM compiler undefined behavior sanitizer (UBSAN)", False),
        BoolVariable("debug_crt", "Compile with MSVC's debug CRT (/MDd)", False),
        BoolVariable("incremental_link", "Use MSVC incremental linking. May increase or decrease build times.", False),
        BoolVariable("silence_msvc", "Silence MSVC's cl/link stdout bloat, redirecting any errors to stderr.", True),
        # AccessKit talks to screen readers.
        (
            "accesskit_sdk_path",
            "Path to the AccessKit C SDK",
            os.path.join(deps_folder, "accesskit"),
        ),
        # ANGLE runs OpenGL on Direct3D 11.
        (
            "angle_libs",
            "Path to the ANGLE static libraries",
            os.path.join(deps_folder, "angle"),
        ),
        # The Direct3D 12 renderer.
        (
            "mesa_libs",
            "Path to the MESA/NIR static libraries (required for D3D12)",
            os.path.join(deps_folder, "mesa"),
        ),
        (
            "agility_sdk_path",
            "Path to the Agility SDK distribution (optional for D3D12)",
            os.path.join(deps_folder, "agility_sdk"),
        ),
        BoolVariable(
            "agility_sdk_multiarch",
            "Whether the Agility SDK DLLs will be stored in arch-specific subdirectories",
            False,
        ),
        BoolVariable("use_pix", "Use PIX (Performance tuning and debugging for DirectX 12) runtime", False),
        (
            "pix_path",
            "Path to the PIX runtime distribution (optional for D3D12)",
            os.path.join(deps_folder, "pix"),
        ),
        BoolVariable(
            "prefer_high_performance_gpu", "Prefer high-performance GPU on NVIDIA Optimus/AMD PowerXpress systems", True
        ),
    ]


def get_doc_classes():
    return [
        "EditorExportPlatformWindows",
    ]


def get_doc_path():
    return "doc_classes"


def get_flags():
    arch = detect_build_env_arch() or detect_arch()

    return {
        "arch": arch,
        "d3d12": True,
        "supported": ["d3d12", "dcomp", "library", "csharp", "xaudio2"],
    }


def _link_msvc(env, libs):
    env.Append(LINKFLAGS=[lib + env["LIBSUFFIX"] for lib in libs])


def _use_clang_cl(env):
    env["CC"] = "clang-cl"
    env["CXX"] = "clang-cl"
    env["LINK"] = "lld-link"
    env["AR"] = "llvm-lib"
    env.AppendUnique(CPPDEFINES=["R128_STDC_ONLY"])
    env.extra_suffix = ".llvm" + env.extra_suffix
    # compile_commands.json readers expect the GCC style of these two.
    env["CPPDEFPREFIX"] = "-D"
    env["INCPREFIX"] = "-I"
    env.AppendUnique(CPPDEFINES=[("alloca", "_alloca")])


def _sort_msvc_output(lines, is_cl, capture_path):
    """Move the file names cl and link echo into the log. The rest goes to stderr."""
    content = ""
    caught = False
    for line in lines:
        first_compile = not caught and is_cl and CL_ECHO_RE.match(line)
        if not (first_compile or (not is_cl and LINK_ECHO_RE.match(line))):
            content += line + "\n"
            continue
        caught = True
        try:
            with open(capture_path, "a", encoding=sys.stdout.encoding, errors="replace") as log:
                log.write(line + "\n")
        except OSError:
            print_warning(f'Failed to log captured line: "{line}".')
    if content:
        sys.stderr.write(content)


def _capture_msvc_output(env):
    """Quiet cl and link: they print every file they handle."""
    from tempfile import mkstemp

    # A log keeps the quieted lines in case one of them was not an echo.
    capture_path = methods.base_folder / "platform" / "windows" / "msvc_capture.log"
    with open(capture_path, "wt", encoding="utf-8"):
        pass
    spawn = env["SPAWN"]

    # SCons calls a SPAWN function with these five arguments.
    def spawn_capture(sh, escape, cmd, args, env):
        # Output the caller redirects by hand is left alone.
        if args[0] not in ["cl", "link"] or any(REDIRECT_RE.match(arg) for arg in args):
            return spawn(sh, escape, cmd, args, env)

        handle, output_path = mkstemp()
        os.close(handle)
        args.append(f">{output_path}")
        result = spawn(sh, escape, cmd, args, env)

        lines = []
        try:
            with open(output_path, "r", encoding=sys.stdout.encoding, errors="replace") as output:
                lines = output.read().splitlines()
            os.remove(output_path)
        except OSError:
            pass
        if lines:
            _sort_msvc_output(lines, args[0] == "cl", capture_path)
        return result

    env["SPAWN"] = spawn_capture


def _add_msvc_compile_flags(env):
    if env["debug_crt"]:
        # The static debug runtime breaks thread_local, so this one is always dynamic.
        env.AppendUnique(CCFLAGS=["/MDd"])
    else:
        env.AppendUnique(CCFLAGS=["/MT" if env["use_static_cpp"] else "/MD"])

    # MSVC incremental linking is broken and may make links slower.
    if not env["incremental_link"]:
        env.Append(LINKFLAGS=["/INCREMENTAL:NO"])

    if env["arch"] == "x86_32":
        env["x86_libtheora_opt_vc"] = True

    env.Append(CCFLAGS=["/fp:strict"])
    env.AppendUnique(CCFLAGS=["/Gd", "/GR", "/nologo", "/utf-8", "/bigobj"])
    env.AppendUnique(
        CPPDEFINES=[
            "WINDOWS_ENABLED",
            "WASAPI_ENABLED",
            "WINMIDI_ENABLED",
            "TYPED_METHOD_BIND",
            "WIN32",
            ("WINVER", "0x0A00"),
            ("_WIN32_WINNT", "0x0A00"),
            "NOMINMAX",  # WinDef.h defines min and max as macros without it.
        ]
    )
    if env["arch"] == "x86_64":
        env.AppendUnique(CPPDEFINES=["_WIN64"])


def _add_msvc_asan(env):
    env.extra_suffix += ".san"
    env.Append(CPPDEFINES=["ASAN_ENABLED"])
    env.Append(CCFLAGS=["/fsanitize=address"])
    env.Append(LINKFLAGS=["/INFERASANLIBS"])


def _add_msvc_accesskit(env):
    if not (env["accesskit"] and try_add_accesskit(env, print_error)):
        return
    if env["arch"] in ACCESSKIT_ARCHES:
        folder = ACCESSKIT_ARCHES[env["arch"]]
        env.Append(LIBPATH=[env["accesskit_sdk_path"] + f"/lib/windows/{folder}/msvc/static"])
    _link_msvc(env, ACCESSKIT_LIBS)


def _add_msvc_d3d12(env, lib_suffix):
    check_d3d12_installed(env, env["arch"] + "-msvc")
    env.AppendUnique(CPPDEFINES=["D3D12_ENABLED"])
    _link_msvc(env, ["dxgi", "dxguid", "version"])  # Mesa needs version.

    if env["arch"] not in ["x86_64", "arm64"] or env["pix_path"] == "" or not os.path.exists(env["pix_path"]):
        env["use_pix"] = False
    if env["use_pix"]:
        env.Append(LIBPATH=[env["pix_path"] + "/bin/" + ("arm64" if env["arch"] == "arm64" else "x64")])
        _link_msvc(env, ["WinPixEventRuntime"])

    mesa = env["mesa_libs"] + "-" + env["arch"] + "-msvc"
    env.Append(LIBPATH=[(mesa if os.path.exists(mesa) else env["mesa_libs"]) + "/bin"])
    _link_msvc(env, ["libNIR.windows." + env["arch"] + lib_suffix])


def _add_msvc_angle(env, lib_suffix):
    folder = try_add_angle(env, "msvc")
    if folder:
        env.Append(LIBPATH=[folder])
        tail = ".windows." + env["arch"] + lib_suffix
        _link_msvc(env, ["libANGLE" + tail, "libEGL" + tail, "libGLES" + tail, "dxgi", "d3d9", "d3d11"])


def _add_msvc_drivers(env, lib_suffix):
    _add_msvc_accesskit(env)
    if env["vulkan"]:
        env.AppendUnique(CPPDEFINES=["VULKAN_ENABLED"])
        if not env["use_volk"]:
            _link_msvc(env, ["vulkan"])
    if env["sdl"]:
        env.Append(CPPDEFINES=["SDL_ENABLED"])
    if env["d3d12"]:
        _add_msvc_d3d12(env, lib_suffix)
    if env["opengl3"]:
        env.AppendUnique(CPPDEFINES=["GLES3_ENABLED"])
        if env["angle"]:
            _add_msvc_angle(env, lib_suffix)


def _add_msvc_lto(env):
    if env["lto"] == "auto":  # LTO does not help MSVC builds.
        env["lto"] = "none"
    if env["lto"] == "none":
        return

    require_llvm_for_thin_lto(env, print)
    if env["lto"] == "thin":
        env.AppendUnique(CCFLAGS=["-flto=thin"])
    else:
        env.AppendUnique(CCFLAGS=["-flto" if env["use_llvm"] else "/GL"])
    env.AppendUnique(LINKFLAGS=["/LTCG:STATUS" if env["progress"] else "/LTCG"])
    env.AppendUnique(ARFLAGS=["/LTCG"])


def _set_msvc_subsystem(env):
    # A windowed release build starts at main(), so it needs no WinMain.
    if env["target"] == "template_release" and env["library_type"] == "executable":
        env.Append(LINKFLAGS=["/ENTRY:mainCRTStartup"])

    if env["windows_subsystem"] == "gui":
        env.Append(LINKFLAGS=["/SUBSYSTEM:WINDOWS"])
    else:
        env.Append(LINKFLAGS=["/SUBSYSTEM:CONSOLE"])
        env.AppendUnique(CPPDEFINES=["WINDOWS_SUBSYSTEM_CONSOLE"])


def configure_msvc(env: "SConsEnvironment"):
    """Configure env to work with MSVC"""
    _set_msvc_subsystem(env)

    if env["use_llvm"]:
        _use_clang_cl(env)
    if env["silence_msvc"] and not env.GetOption("clean"):
        _capture_msvc_output(env)
    _add_msvc_compile_flags(env)
    if env["use_asan"]:
        _add_msvc_asan(env)

    _link_msvc(env, MSVC_LIBS + (["psapi", "dbghelp"] if env.debug_features else []))
    _add_msvc_drivers(env, ".san" if env["use_asan"] else "")
    if env["target"] in ["editor", "template_debug"]:
        _link_msvc(env, ["psapi", "dbghelp"])
    if env["use_llvm"]:
        _link_msvc(env, [f"clang_rt.builtins-{env['arch']}"])

    _add_msvc_lto(env)
    env.Append(LINKFLAGS=["/NATVIS:platform\\windows\\orblit.natvis"])
    stack = STACK_SIZE_SANITIZERS if env["use_asan"] else STACK_SIZE
    env.AppendUnique(LINKFLAGS=["/STACK:" + str(stack)])


AR_VERSION_PATTERNS = [
    (r"GNU ar(?: \((?:GNU )?Binutils[^\)]*\)| version) (\d+)\.(\d+)(?:\.(\d+))?", False),
    (r"LLVM version (\d+)\.(\d+)\.(\d+)", True),
]


def get_ar_version(env):
    unknown = {"major": -1, "minor": -1, "patch": -1, "is_llvm": False}
    try:
        command = [env.subst(env["AR"]), "--version"]
        output = subprocess.check_output(command, shell=(os.name == "nt")).strip().decode("utf-8")
    except (subprocess.CalledProcessError, OSError):
        print_warning("Couldn't check version of `ar`.")
        return unknown

    for pattern, is_llvm in AR_VERSION_PATTERNS:
        match = re.search(pattern, output)
        if match:
            major, minor, patch = (int(part or 0) for part in match.groups())
            return {"major": major, "minor": minor, "patch": patch, "is_llvm": is_llvm}

    print_warning("Couldn't parse version of `ar`.")
    return unknown


def get_is_ar_thin_supported(env):
    """Check whether `ar --thin` is supported. It is only supported since Binutils 2.38 or LLVM 14."""
    version = get_ar_version(env)
    if version["major"] == -1:
        return False
    if version["is_llvm"]:
        return version["major"] >= 14
    if version["major"] == 2:
        return version["minor"] >= 38

    print_warning("Unknown Binutils `ar` version.")
    return False


WINPATHSEP_RE = re.compile(r"\\([^\"'\\]|$)")


def tempfile_arg_esc_func(arg):
    from SCons.Subst import quote_spaces

    arg = quote_spaces(arg)
    # MinGW GCC reads a single backslash as an escape.
    return WINPATHSEP_RE.sub(r"/\1", arg)


def _check_mingw_shell(env):
    """Stop early when the shell or the compiler cannot build for the asked target."""
    if os.getenv("MSYSTEM") == "MSYS":
        print_error(
            "Running from base MSYS2 console/environment, use target specific environment instead (e.g., mingw32, mingw64, clang32, clang64)."
        )
        sys.exit(255)

    if (env_arch := detect_build_env_arch()) and env["arch"] != env_arch:
        print_error(
            f"Arch argument ({env['arch']}) is not matching MSYS2 console/environment that is being used to run SCons ({env_arch}).\n"
            "Run SCons again without arch argument (example: scons p=windows) and SCons will attempt to detect what MSYS2 compiler will be executed and inform you."
        )
        sys.exit(255)

    if not try_cmd("gcc --version", env["mingw_prefix"], env["arch"]) and not try_cmd(
        "clang --version", env["mingw_prefix"], env["arch"]
    ):
        print_error("No valid compilers found, use MINGW_PREFIX environment variable to set MinGW path.")
        sys.exit(255)


def _prepare_mingw_commands(env):
    # See https://www.scons.org/wiki/LongCmdLinesOnWin32
    env.use_windows_spawn_fix()

    # MinGW tools misread path separators in Windows shells unless their folder leads PATH.
    if os.sep == "\\":
        env.PrependENVPath("PATH", os.path.join(env["mingw_prefix"], "bin"))

    # A response file keeps long `ar` command lines within the limit.
    env["ARCOM_ORIG"] = env["ARCOM"]
    env["ARCOM"] = "${TEMPFILE('$ARCOM_ORIG', '$ARCOMSTR')}"
    env["TEMPFILESUFFIX"] = ".rsp"
    if os.name == "nt":
        env["TEMPFILEARGESCFUNC"] = tempfile_arg_esc_func


def _choose_mingw_compiler(env):
    """Set `use_llvm` to the compiler that is really there."""

    def runs(command, check_clang=False):
        return try_cmd(command + " --version", env["mingw_prefix"], env["arch"], check_clang)

    if not env["use_llvm"] and not runs("gcc"):
        env["use_llvm"] = True
    if env["use_llvm"] and not runs("clang"):
        env["use_llvm"] = False
    if not env["use_llvm"] and runs("gcc", True):
        print("Detected GCC to be a wrapper for Clang.")
        env["use_llvm"] = True


def _set_mingw_tools(env):
    llvm = env["use_llvm"]
    env["CC"] = get_detected(env, "clang" if llvm else "gcc")
    env["CXX"] = get_detected(env, "clang++" if llvm else "g++")
    env["AR"] = get_detected(env, "ar" if llvm else "gcc-ar")
    if not llvm and not env["AR"]:
        print_warning("Couldn't find `gcc-ar`; falling back to `ar`. LTO builds might fail.")
        env["AR"] = get_detected(env, "ar")
    env["RANLIB"] = get_detected(env, "ranlib" if llvm else "gcc-ranlib")
    env["AS"] = get_detected(env, "clang" if llvm else "gcc")
    env.Append(ASFLAGS=["-c"])
    if llvm:
        env.extra_suffix = ".llvm" + env.extra_suffix

    env["RC"] = get_detected(env, "windres")
    env.AppendUnique(RCFLAGS=f"--target={WINDRES_TARGETS[env['arch']]}")
    env["OBJCOPY"] = get_detected(env, "objcopy")
    env["STRIP"] = get_detected(env, "strip")


def _add_mingw_lto(env):
    if env["lto"] == "auto":  # Production builds get LTO.
        env["lto"] = "thin" if env["use_llvm"] else "full"
    if env["lto"] == "none":
        return

    require_llvm_for_thin_lto(env, print)
    if env["lto"] == "full" and not env["use_llvm"] and env.GetOption("num_jobs") > 1:
        env.Append(CCFLAGS=["-flto"])
        env.Append(LINKFLAGS=["-flto=" + str(env.GetOption("num_jobs"))])
    else:
        add_lto_flags(env)

    if not env["use_llvm"]:
        # mingw-gcc fails to link LTO objects through the linker plugin.
        env.Append(CCFLAGS=["-fno-use-linker-plugin", "-fwhole-program"])
        env.Append(LINKFLAGS=["-fno-use-linker-plugin", "-fwhole-program"])


def _add_mingw_sanitizers(env):
    if not env["use_llvm"]:
        print("GCC does not support sanitizers on Windows.")
        sys.exit(255)
    if env["arch"] not in ["x86_32", "x86_64"]:
        print("Sanitizers are only supported for x86_32 and x86_64.")
        sys.exit(255)

    env.extra_suffix += ".san"
    flags = []
    if env["use_asan"]:
        env.Append(CPPDEFINES=["ASAN_ENABLED"])
        flags.append("-fsanitize=address")
    if env["use_ubsan"]:
        env.Append(CPPDEFINES=["UBSAN_ENABLED"])
        flags.append("-fsanitize=undefined")
        flags.append("-fno-sanitize=vptr")  # Every COM interface call trips it.
    env.Append(CFLAGS=flags)
    env.Append(CCFLAGS=flags)
    env.Append(LINKFLAGS=flags)


def _add_mingw_accesskit(env):
    if not (env["accesskit"] and try_add_accesskit(env, print_warning)):
        return
    # The SDK has no arm64 library for GCC.
    if env["arch"] in ACCESSKIT_ARCHES and (env["use_llvm"] or env["arch"] != "arm64"):
        folder = ACCESSKIT_ARCHES[env["arch"]]
        variant = "mingw-llvm" if env["use_llvm"] else "mingw"
        env.Append(LIBPATH=[env["accesskit_sdk_path"] + f"/lib/windows/{folder}/{variant}/static/"])
    env.Append(LIBPATH=["#bin/obj/platform/windows"])
    env.Append(LIBS=list(ACCESSKIT_LIBS))
    env.Append(LIBPATH=["#platform/windows"])


def _add_mingw_d3d12(env):
    compiler = "llvm" if env["use_llvm"] else "gcc"
    check_d3d12_installed(env, env["arch"] + "-" + compiler)
    env.AppendUnique(CPPDEFINES=["D3D12_ENABLED"])
    env.Append(LIBS=["dxgi", "dxguid"])

    if env["arch"] not in ["x86_64", "arm64"] or env["pix_path"] == "" or not os.path.exists(env["pix_path"]):
        env["use_pix"] = False
    if env["use_pix"]:
        env.Append(LIBPATH=[env["pix_path"] + "/bin/" + ("arm64" if env["arch"] == "arm64" else "x64")])
        env.Append(LIBS=["WinPixEventRuntime"])

    mesa = env["mesa_libs"] + "-" + env["arch"] + "-" + compiler
    env.Append(LIBPATH=[(mesa if os.path.exists(mesa) else env["mesa_libs"]) + "/bin"])
    env.Append(LIBS=["libNIR.windows." + env["arch"], "version"])  # Mesa needs version.


def _add_mingw_angle(env):
    folder = try_add_angle(env, "llvm" if env["use_llvm"] else "gcc")
    if folder:
        env.Append(LIBPATH=[folder])
        env.Append(LIBS=[name + ".windows." + env["arch"] for name in ["EGL", "GLES", "ANGLE"]])
        env.Append(LIBS=["dxgi", "d3d9", "d3d11"])


def _add_mingw_libraries(env):
    env.Append(
        CPPDEFINES=[
            "WINDOWS_ENABLED",
            "WASAPI_ENABLED",
            "WINMIDI_ENABLED",
            ("WINVER", "0x0A00"),
            ("_WIN32_WINNT", "0x0A00"),
        ]
    )
    env.Append(LIBS=list(MINGW_LIBS))
    _add_mingw_accesskit(env)
    if env.debug_features:
        env.Append(LIBS=["psapi", "dbghelp"])
    if env["vulkan"]:
        env.Append(CPPDEFINES=["VULKAN_ENABLED"])
        if not env["use_volk"]:
            env.Append(LIBS=["vulkan"])
    if env["sdl"]:
        env.Append(CPPDEFINES=["SDL_ENABLED"])
    if env["d3d12"]:
        _add_mingw_d3d12(env)
    if env["opengl3"]:
        env.Append(CPPDEFINES=["GLES3_ENABLED"])
        if env["angle"]:
            _add_mingw_angle(env)


def configure_mingw(env: "SConsEnvironment"):
    _check_mingw_shell(env)
    _prepare_mingw_commands(env)
    _choose_mingw_compiler(env)

    if env["windows_subsystem"] == "gui":
        env.Append(LINKFLAGS=["-Wl,--subsystem,windows"])
    else:
        env.Append(LINKFLAGS=["-Wl,--subsystem,console"])
        env.AppendUnique(CPPDEFINES=["WINDOWS_SUBSYSTEM_CONSOLE"])

    if env["use_static_cpp"]:
        env.Append(LINKFLAGS=["-static"])
        if env["arch"] == "x86_32":
            env.Append(LINKFLAGS=["-static-libgcc", "-static-libstdc++"])

    env.AppendUnique(CCFLAGS=["-Wa,-mbig-obj"])  # Support big objects.
    if env["arch"] == "x86_32":
        env["x86_libtheora_opt_gcc"] = True
    env.Append(CCFLAGS=["-ffp-contract=off"])

    _set_mingw_tools(env)
    _add_mingw_lto(env)

    stack = STACK_SIZE_SANITIZERS if env["use_asan"] else STACK_SIZE
    env.Append(LINKFLAGS=["-Wl,--stack," + str(stack)])
    if not env["use_llvm"]:
        env.Append(CCFLAGS=["-mwindows"])
    if env["use_asan"] or env["use_ubsan"]:
        _add_mingw_sanitizers(env)
    if get_is_ar_thin_supported(env):
        env.Append(ARFLAGS=["--thin"])

    _add_mingw_libraries(env)
    env.Append(CPPDEFINES=["MINGW_ENABLED", ("MINGW_HAS_SECURE_API", 1)])


def configure(env: "SConsEnvironment"):
    validate_arch(env["arch"], get_name(), ["x86_32", "x86_64", "arm32", "arm64"])

    # SCons has loaded the basic compiler tools by now.
    env.Prepend(CPPPATH=["#platform/windows"])

    if env["prefer_high_performance_gpu"]:
        env.Append(CPPDEFINES=["ENABLE_PREFER_HIGH_PERFORMANCE_GPU"])

    env.msvc = "mingw" not in env["TOOLS"]
    if env.msvc:
        configure_msvc(env)
    else:
        configure_mingw(env)


def check_d3d12_installed(env, suffix):
    if not os.path.exists(env["mesa_libs"]) and not os.path.exists(env["mesa_libs"] + "-" + suffix):
        print_error(
            "The Direct3D 12 rendering driver requires dependencies to be installed.\n"
            f"You can install them by running `python {os.path.join('dist', 'scripts', 'install_d3d12_sdk_windows.py')}`.\n"
            "\nAlternatively, disable this driver by compiling with `d3d12=no` explicitly."
        )
        sys.exit(255)
