import os
import sys
from pathlib import Path
from typing import TYPE_CHECKING

from emscripten_helpers import (
    add_js_externs,
    add_js_libraries,
    add_js_post,
    add_js_pre,
    create_engine_file,
    create_template_zip,
    get_template_zip_path,
    run_closure_compiler,
)
from SCons.Util import WhereIs

from methods import get_compiler_version, print_error, print_info, print_warning
from platform_helpers import add_lto_flags, validate_arch

if TYPE_CHECKING:
    from SCons.Script.SConscript import SConsEnvironment

# (option, define, compile and link flag)
SANITIZERS = [
    ("use_ubsan", "UBSAN_ENABLED", "-fsanitize=undefined"),
    ("use_asan", "ASAN_ENABLED", "-fsanitize=address"),
    ("use_lsan", "LSAN_ENABLED", "-fsanitize=leak"),
]

# Methods the platform SConscript calls on env to assemble the engine files.
ENV_METHODS = [
    (add_js_libraries, "AddJSLibraries"),
    (add_js_pre, "AddJSPre"),
    (add_js_post, "AddJSPost"),
    (add_js_externs, "AddJSExterns"),
    (create_engine_file, "CreateEngineFile"),
    (get_template_zip_path, "GetTemplateZipPath"),
    (create_template_zip, "CreateTemplateZip"),
]


def get_name():
    return "Web"


def can_build():
    return WhereIs("emcc") is not None


def get_tools(env: "SConsEnvironment"):
    # Emscripten builds with the generic POSIX tools.
    return ["cc", "c++", "ar", "link", "textfile", "zip"]


def get_opts():
    from SCons.Variables import BoolVariable, EnumVariable

    return [
        ("initial_memory", "Initial WASM memory (in MiB)", 32),
        # Matches default values from before Emscripten 3.1.27. New defaults are too low for Orblit.
        ("stack_size", "WASM stack size (in KiB)", 5120),
        ("default_pthread_stack_size", "WASM pthread default stack size (in KiB)", 2048),
        EnumVariable(
            "use_assertions", "Use Emscripten runtime assertions", "auto", ["auto", "no", "yes", "extra"], ignorecase=2
        ),
        BoolVariable("use_ubsan", "Use Emscripten undefined behavior sanitizer (UBSAN)", False),
        BoolVariable("use_asan", "Use Emscripten address sanitizer (ASAN)", False),
        BoolVariable("use_lsan", "Use Emscripten leak sanitizer (LSAN)", False),
        BoolVariable("use_safe_heap", "Use Emscripten SAFE_HEAP sanitizer", False),
        # Turn it off for a game that must not run strings as JavaScript.
        BoolVariable("javascript_eval", "Enable JavaScript eval interface", True),
        BoolVariable(
            "dlink_enabled",
            "Enable WebAssembly dynamic linking (NativeExtension support). Produces bigger binaries",
            False,
        ),
        BoolVariable("use_closure_compiler", "Use closure compiler to minimize JavaScript code", False),
        BoolVariable(
            "proxy_to_pthread",
            "Use Emscripten PROXY_TO_PTHREAD option to run the main application code to a separate thread",
            False,
        ),
        BoolVariable("wasm_simd", "Use WebAssembly SIMD to improve CPU performance", True),
        BoolVariable("webgpu", "Compile the WebGPU binding", False),
    ]


def get_doc_classes():
    return [
        "EditorExportPlatformWeb",
    ]


def get_doc_path():
    return "doc_classes"


def get_flags():
    return {
        "arch": "wasm32",
        "target": "template_debug",
        "builtin_pcre2_with_jit": False,
        "rendering_device": False,
        # Embree needs more memory than a browser build can spare.
        "module_raycast_enabled": False,
        # Download time matters most on the web, so the default is -Os.
        # It makes the file about 5 MiB smaller than -O3 does. -Oz saves
        # only 100 KiB more and runs slower. This replaces the "auto"
        # level that target and dev_build would pick.
        "optimize": "size",
    }


def library_emitter(target, source, env):
    # A new Emscripten must not reuse cached objects, so every
    # source depends on the compiler version.
    env.Depends(source, env.Value(get_compiler_version(env)))
    return target, source


def _require_emscripten(env):
    found = get_compiler_version(env)
    version = (found["major"], found["minor"], found["patch"])
    if version < (6, 0, 1):
        print_error("Orblit requires Emscripten 6.0.1+. Detected: {}.{}.{}".format(*version))
        sys.exit(255)
    if env["dlink_enabled"] and env["threads"] and version < (6, 0, 12):
        print_error("Orblit with dlink+threads requires Emscripten 6.0.12+. Detected: {}.{}.{}".format(*version))
        sys.exit(255)


def _add_emscripten_includes(env):
    """Let compile_commands.json readers find the Emscripten headers."""
    emcc = Path(str(WhereIs("emcc")))
    while emcc.is_symlink():
        # mypy does not know Path.readlink for the Python it checks against.
        emcc = emcc.readlink()  # type: ignore[attr-defined]
    env.Append(CPPPATH=[emcc.parent.joinpath("cache", "sysroot", "include")])


def _set_assertions(env):
    if env["use_assertions"] == "auto":
        env["use_assertions"] = "yes" if env.debug_features else "no"
    if env["use_assertions"] == "yes":
        print_info("Building with runtime assertions.")
        env.Append(LINKFLAGS=["-sASSERTIONS=1"])
    elif env["use_assertions"] == "extra":
        print_info("Building with runtime assertions with extra tests.")
        env.Append(LINKFLAGS=["-sASSERTIONS=2"])


def _set_initial_memory(env):
    if env.editor_build and env["initial_memory"] < 64:
        print_info("Forcing `initial_memory=64` as it is required for the web editor.")
        env["initial_memory"] = 64
    env.Append(LINKFLAGS=[f"-sINITIAL_MEMORY={env['initial_memory']}MB"])


def _add_sanitizers(env):
    for option, define, flag in SANITIZERS:
        if env[option]:
            env.Append(CPPDEFINES=[define])
            env.Append(CCFLAGS=[flag])
            env.Append(LINKFLAGS=[flag])
    if env["use_safe_heap"]:
        env.Append(LINKFLAGS=["-sSAFE_HEAP=1"])


def _add_engine_builders(env):
    if env["use_closure_compiler"]:
        env.Append(LINKFLAGS=["--closure", "1"])  # For Emscripten's support code.
        closure = env.Builder(generator=run_closure_compiler, suffix=".cc.js", src_suffix=".js")
        env.Append(BUILDERS={"BuildJS": closure})  # For our engine files.

    env["JS_LIBS"] = []
    env["JS_PRE"] = []
    env["JS_POST"] = []
    env["JS_EXTERNS"] = []
    for method, name in ENV_METHODS:
        env.AddMethod(method, name)


def _set_file_formats(env):
    # Some `ar` command lines are too long for cmd.exe, so they go through a response file,
    # which needs POSIX paths.
    env["ARCOM_POSIX"] = env["ARCOM"].replace("$TARGET", "$TARGET.posix").replace("$SOURCES", "$SOURCES.posix")
    env["ARCOM"] = "${TEMPFILE('$ARCOM_POSIX','$ARCOMSTR')}"

    # All intermediate files are object files.
    env["OBJPREFIX"] = ""
    env["OBJSUFFIX"] = ".o"
    env["PROGPREFIX"] = ""
    # A program is several files, so the builder names each suffix itself.
    env["PROGSUFFIX"] = ""
    env["LIBPREFIX"] = "lib"
    env["LIBSUFFIX"] = ".a"
    env["LIBPREFIXES"] = ["$LIBPREFIX"]
    env["LIBSUFFIXES"] = ["$LIBSUFFIX"]


def _parse_initial_memory(env):
    try:
        env["initial_memory"] = int(env["initial_memory"])
    except Exception:
        print_error("Initial memory must be a valid integer")
        sys.exit(255)


def _add_thread_support(env):
    if env["threads"]:
        # Threads come from SharedArrayBuffer.
        env.Append(CPPDEFINES=["PTHREAD_NO_RENAME"])
        env.Append(CCFLAGS=["-pthread"])
        env.Append(LINKFLAGS=["-pthread"])
        env.Append(LINKFLAGS=[f"-sDEFAULT_PTHREAD_STACK_SIZE={env['default_pthread_stack_size']}KB"])
        env.Append(LINKFLAGS=["-sPTHREAD_POOL_SIZE=\"Module['emscriptenPoolSize']||8\""])
        env.Append(LINKFLAGS=["-sMAXIMUM_MEMORY=2048MB"])

    elif env["proxy_to_pthread"]:
        print_warning('"threads=no" support requires "proxy_to_pthread=no", disabling proxy to pthread.')
        env["proxy_to_pthread"] = False


def _add_dynamic_linking(env):
    if env["proxy_to_pthread"]:
        print_warning("NativeExtension support requires proxy_to_pthread=no, disabling proxy to pthread.")
        env["proxy_to_pthread"] = False

    env.Append(CPPDEFINES=["WEB_DLINK_ENABLED"])
    env.Append(CCFLAGS=["-sSIDE_MODULE=2"])
    env.Append(LINKFLAGS=["-sSIDE_MODULE=2"])
    env.Append(CCFLAGS=["-fvisibility=hidden"])
    env.Append(LINKFLAGS=["-fvisibility=hidden"])
    env.extra_suffix = ".dlink" + env.extra_suffix


def _set_toolchain(env):
    env["CC"] = "emcc"
    env["CXX"] = "em++"

    env["AR"] = "emar"
    env["RANLIB"] = "emranlib"

    _require_emscripten(env)
    env.Append(LIBEMITTER=[library_emitter])


def _set_lto(env):
    if env["lto"] == "auto":  # Production builds get LTO.
        env["lto"] = "thin"
    add_lto_flags(env)


# Over length on purpose: one block per build option, so the link flags keep their order.
def configure(env: "SConsEnvironment"):
    _set_toolchain(env)

    env["EXPORTED_FUNCTIONS"] = ["_main"]
    env["EXPORTED_RUNTIME_METHODS"] = []

    validate_arch(env["arch"], get_name(), ["wasm32"])

    _parse_initial_memory(env)

    _add_emscripten_includes(env)
    _set_assertions(env)
    if env["debug_symbols"]:
        # Function names in backtraces, at the cost of file size.
        env.Append(LINKFLAGS=["--profiling-funcs"])
    _set_initial_memory(env)
    env["ENV"] = os.environ

    _set_lto(env)
    _add_sanitizers(env)
    _add_engine_builders(env)
    _set_file_formats(env)

    env.Prepend(CPPPATH=["#platform/web"])
    env.Append(CPPDEFINES=["WEB_ENABLED", "UNIX_ENABLED", "UNIX_SOCKET_UNAVAILABLE"])

    if env["opengl3"]:
        env.AppendUnique(CPPDEFINES=["GLES3_ENABLED"])
        # This setting just makes WebGL 2 APIs available, it does NOT disable WebGL 1.
        env.Append(LINKFLAGS=["-sMAX_WEBGL_VERSION=2"])
        # Disables the use of *glGetProcAddress() which is inefficient.
        # See https://emscripten.org/docs/tools_reference/settings_reference.html#gl-enable-get-proc-address
        env.Append(LINKFLAGS=["-sGL_ENABLE_GET_PROC_ADDRESS=0"])

    if env["javascript_eval"]:
        env.Append(CPPDEFINES=["JAVASCRIPT_EVAL_ENABLED"])

    env.Append(LINKFLAGS=[f"-sSTACK_SIZE={env['stack_size']}KB"])

    _add_thread_support(env)

    if env["lto"] != "none":
        # LTO can drop this symbol. https://github.com/emscripten-core/emscripten/issues/16836.
        env.Append(LINKFLAGS=["-Wl,-u,_emscripten_run_callback_on_thread"])

    if env["dlink_enabled"]:
        _add_dynamic_linking(env)

    # main() runs in a web worker.
    if env["proxy_to_pthread"]:
        env.Append(LINKFLAGS=["-sPROXY_TO_PTHREAD=1"])
        env.Append(CPPDEFINES=["PROXY_TO_PTHREAD_ENABLED"])
        if env["opengl3"]:
            # A worker owns the context and swaps it by hand. Emscripten does that by
            # blitting an offscreen framebuffer, which costs a GPU round trip each frame.
            # On the main thread the browser swaps by itself, so the flag stays off.
            env.Append(LINKFLAGS=["-sOFFSCREEN_FRAMEBUFFER=1"])

    # 128 bit vector instructions.
    if env["wasm_simd"]:
        env.Append(CCFLAGS=["-msimd128"])

    _set_runtime_settings(env)


def _set_runtime_settings(env):
    """Link settings every web build has."""
    # No Node.js support code, which makes the output smaller.
    env.Append(LINKFLAGS=["-sENVIRONMENT=web,worker"])

    # longjmp uses WebAssembly exceptions instead of JavaScript.
    env.Append(CCFLAGS=["-sSUPPORT_LONGJMP='wasm'"])
    env.Append(LINKFLAGS=["-sSUPPORT_LONGJMP='wasm'"])

    # A game's memory use is unknown at build time, so the heap may
    # grow. WebAssembly does this cheaply.
    env.Append(LINKFLAGS=["-sALLOW_MEMORY_GROWTH=1"])

    # The page decides when main runs.
    env.Append(LINKFLAGS=["-sINVOKE_RUN=0"])

    # callMain for manual start.
    # Make sure also to have those memory-related functions available.
    heap_arrays = [f"HEAP{heap_type}{heap_size}" for heap_size in [8, 16, 32, 64] for heap_type in ["", "U"]] + [
        "HEAPF32",
        "HEAPF64",
    ]
    env["EXPORTED_RUNTIME_METHODS"] += ["callMain", "cwrap"] + heap_arrays
    env["EXPORTED_FUNCTIONS"] += ["_malloc", "_free"]

    # The game can quit and shut the runtime down.
    env.Append(LINKFLAGS=["-sEXIT_RUNTIME=1"])

    # The Safari workaround holds a closure that keeps the WebGL context
    # alive. Only WebGL 2 is used here, so it is left off.
    env.Append(LINKFLAGS=["-sGL_WORKAROUND_SAFARI_GETCONTEXT_BUG=0"])
