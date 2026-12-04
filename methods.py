import atexit
import contextlib
import glob
import hashlib
import json
import math
import os
import re
import subprocess
import sys
import uuid
import zlib
from collections import OrderedDict
from collections.abc import Generator
from io import StringIO
from pathlib import Path
from typing import TextIO, cast

from dist.utility.color import print_error, print_info, print_warning
from platform_helpers import detect_arch

# Build scripts resolve repository paths from here, whatever folder SCons was started in.
base_folder = Path(__file__).resolve().parent

# Folders that unity_build.py merges into a few large compile units.
_scu_folders = set[str]()

_compiler_version = None


def set_scu_folders(scu_folders):
    global _scu_folders
    _scu_folders = scu_folders


def _add_objects(env, sources, files, allow_gen):
    """Append the object of each file, leaving out any that is listed already."""
    if isinstance(files, str):
        pattern = files
        files = env.Glob(pattern)
        # A wildcard skips `.gen.cpp`, because a stale one may be left from an older build.
        # Generated sources are added by name.
        if "*" in pattern and not allow_gen:
            files = [file for file in files if not str(file).endswith(".gen.cpp")]

    for file in files:
        node = env.Object(file)
        if node in sources:
            print_warning(f'Object "{node}" already included in environment sources.')
        else:
            sources.append(node)


def _scu_pattern(env, files):
    """The merged sources that stand in for wildcard `files`, or "" to build them as they are."""
    if not env["scu_build"] or not isinstance(files, str) or "*." not in files:
        return ""
    folder = os.path.dirname(files)
    folder = folder + "/" if folder else ""
    if env.Dir(folder).tpath.replace("\\", "/") not in _scu_folders:
        return ""
    return folder + ".scu/scu_*.gen.cpp"


def add_source_files(self, sources, files, allow_gen=False):
    """Add `files` to `sources`. True when a unity build stands in for them."""
    merged = _scu_pattern(self, files)
    if merged:
        _add_objects(self, sources, merged, True)
    else:
        _add_objects(self, sources, files, allow_gen)
    return bool(merged)


def _redirected_node(item, env):
    """The node under `bin/obj` that a build output moves to, or `item` when it stays put."""
    path = Path(item.get_abspath()).resolve()
    if path.parent == base_folder / "bin":
        return item
    if base_folder in path.parents:
        return env.File(f"#bin/obj/{path.relative_to(base_folder)}")
    # An out of tree build keeps its layout, measured from the folder above its own.
    outside = Path(env.Dir(".").get_abspath()).resolve().parent
    if outside in path.parents:
        return env.File(f"#bin/obj/external/{path.relative_to(outside)}")
    print_warning(f'Failed to redirect "{path}"')
    return item


def redirect_emitter(target, source, env):
    """Move object and library outputs into `bin/obj`, keeping their folder layout.

    `redirect_build_objects=no` turns this off. A file written straight into `bin` stays there.
    """
    if not env["redirect_build_objects"]:
        return target, source
    return [_redirected_node(item, env) for item in target], source


def disable_warnings(self):
    msvc_syntax = self.msvc and not using_clang(self)
    self["WARNLEVEL"] = "/w" if msvc_syntax else "-w"


def force_optimization_on_debug(self):
    if self["target"] != "template_release":
        self["OPTIMIZELEVEL"] = "/O2" if self.msvc else "-O3"


def add_module_version_string(self, s):
    self.module_version_string += "." + s


def get_version_info(module_version_string="", silent=False):
    build_name = "custom_build"
    custom_name = os.getenv("BUILD_NAME")
    if custom_name is not None:
        build_name = custom_name
        if not silent:
            print_info(f"Using custom build name: '{build_name}'.")

    import version

    version_info = {
        "short_name": str(version.short_name),
        "name": str(version.name),
        "major": int(version.major),
        "minor": int(version.minor),
        "patch": int(version.patch),
        "status": str(version.status),
        "build": str(build_name),
        "module_config": str(version.module_config) + module_version_string,
        "website": str(version.website),
    }

    # A beta or release candidate is built by setting this, so `version.py` stays as committed.
    status = os.getenv("ORBLIT_VERSION_STATUS")
    if status is not None:
        version_info["status"] = status
        if not silent:
            print_info(f"Using version status '{status}', overriding the original '{version.status}'.")

    return version_info


def _first_line(path):
    with open(path, "r", encoding="utf-8") as file:
        return file.readline().strip()


def _git_folder():
    """`.git`, or where it points when the checkout is a worktree or a submodule."""
    if os.path.isfile(".git"):
        pointer = _first_line(".git")
        if pointer.startswith("gitdir: "):
            return pointer.removeprefix("gitdir: ")
    return ".git"


def _packed_hash(path, ref):
    """The hash of `ref` in a `packed-refs` file, or "" when it is not listed."""
    with open(path, "r", encoding="utf-8") as file:
        for line in file.read().splitlines():
            if line.startswith("#"):
                continue
            line_hash, line_ref = line.split(" ")
            if line_ref == ref:
                return line_hash
    return ""


def _head_hash(folder):
    """The commit that `HEAD` names, or "" when the files do not say."""
    head_path = os.path.join(folder, "HEAD")
    if not os.path.isfile(head_path):
        return ""
    head = _first_line(head_path)
    if not head.startswith("ref: "):
        return head

    ref = head.removeprefix("ref: ")
    # A worktree's refs live in the main clone, above `.git/worktrees/<name>`.
    parts = folder.split("/")
    if len(parts) > 2 and parts[-2] == "worktrees":
        folder = "/".join(parts[:-2])
    loose = os.path.join(folder, ref)
    if os.path.isfile(loose):
        return _first_line(loose)
    packed = os.path.join(folder, "packed-refs")
    return _packed_hash(packed, ref) if os.path.isfile(packed) else ""


def get_git_info():
    os.chdir(base_folder)
    git_hash = _head_hash(_git_folder())

    git_timestamp = 0
    if os.path.exists(".git"):
        command = ["git", "log", "-1", "--pretty=format:%ct", "--no-show-signature", git_hash]
        # Without `git` on PATH the build goes on with no timestamp.
        with contextlib.suppress(subprocess.CalledProcessError, OSError):
            git_timestamp = subprocess.check_output(command, encoding="utf-8")

    return {"git_hash": git_hash, "git_timestamp": git_timestamp}


def get_cmdline_bool(option, default):
    """A yes or no build option as typed on the command line, or `default` when it was not."""
    from SCons.Script import ARGUMENTS
    from SCons.Variables.BoolVariable import _text2bool

    text = ARGUMENTS.get(option)
    return default if text is None else _text2bool(text)


def _is_engine_copy(path):
    """True for an Orblit source tree, which a `custom_modules` search must not walk into."""
    version_path = os.path.join(path, "version.py")
    if not os.path.exists(version_path):
        return False
    with open(version_path, "r", encoding="utf-8") as file:
        return 'short_name = "orblit"' in file.read()


def _child_paths(path):
    # Sorted, so the generated registration code only changes when the set of modules does.
    return sorted(glob.glob(os.path.join(path, "*")))


def _search_paths(search_path, recursive):
    """The folders to test for a module, in the order modules are listed."""
    yield search_path
    if not recursive:
        yield from (path for path in _child_paths(search_path) if not _is_engine_copy(path))
        return

    queue = [search_path]
    for path in queue:  # The queue grows while it is walked, which makes this breadth first.
        if path != search_path:
            yield path
        queue += [child for child in _child_paths(path) if os.path.isdir(child) and not _is_engine_copy(child)]


def detect_modules(search_path, recursive=False):
    """The C++ modules found at `search_path`, as name to folder.

    A module folder `<name>` holds `<name>_register.h`, `SConscript` and `config.py`.
    `search_path` may itself be a module. Without `recursive`, only it and its direct
    subfolders are looked at. A relative folder is a built-in module. An absolute one is
    a custom module from outside the engine.
    """
    modules = OrderedDict()
    for path in _search_paths(search_path, recursive):
        name = os.path.basename(path)
        if is_module(path):
            modules[name] = path.replace("\\", "/")
        elif has_old_register_file(path):
            print_warning(f'Skipping "{path}". Rename its register_types.h to {name}_register.h so the build finds it.')
    return modules


def detect_grouped_modules(search_path):
    """Detects built-in modules, which sit at `search_path` or one group folder below it.

    A group folder holds modules and is not a module itself. The result is sorted
    by module name, so the registration order does not depend on the grouping.
    """
    modules = detect_modules(search_path)
    folders = sorted(glob.glob(os.path.join(search_path, "*")))
    groups = (folder for folder in folders if os.path.isdir(folder) and not is_module(folder))
    for group in groups:
        for name, path in detect_modules(group).items():
            if name in modules:
                raise ValueError(f"Module '{name}' is at '{modules[name]}' and at '{path}'. Names must be unique.")
            modules[name] = path
    return OrderedDict(sorted(modules.items()))


def _has_files(folder, names):
    return os.path.isdir(folder) and all(os.path.exists(os.path.join(folder, name)) for name in names)


def is_module(path):
    return _has_files(path, [f"{os.path.basename(path)}_register.h", "SConscript", "config.py"])


def has_old_register_file(path):
    """True for a folder that would be a module if its register file still had the old name."""
    return _has_files(path, ["register_types.h", "SConscript", "config.py"])


def convert_custom_modules_path(path):
    """`path` with variables and links resolved, once checked as a home for custom modules."""
    if not path:
        return path
    path = os.path.realpath(os.path.expanduser(os.path.expandvars(path)))
    if not os.path.isdir(path):
        raise ValueError("Build option 'custom_modules' must point to an existing directory.")
    if path == os.path.realpath("modules"):
        raise ValueError("Build option 'custom_modules' must be a directory other than built-in `modules` directory.")
    return path


def module_add_dependencies(self, module, dependencies, optional=False):
    """Record what a module needs. Called from its `can_build`.

    An optional dependency only affects the order modules are registered in.
    """
    required, wanted = self.module_dependencies.setdefault(module, [[], []])
    (wanted if optional else required).extend(dependencies)


def module_check_dependencies(self, module):
    """True when every required dependency of `module` is enabled. Warns once when not."""
    required = self.module_dependencies[module][0] if module in self.module_dependencies else []
    missing = set()
    for dependency in required:
        option = f"module_{dependency}_enabled"
        if option not in self or not self[option] or not module_check_dependencies(self, dependency):
            missing.add(dependency)

    if not missing:
        return True
    if module not in self.disabled_modules:
        names = ", ".join(missing)
        print_warning(f"Disabling '{module}' module as the following dependencies are not satisfied: {names}")
        self.disabled_modules.add(module)
    return False


def sort_module_list(env):
    """Reorder `env.module_list` so that each module comes after the ones it depends on."""
    needs = {
        name: required + [dependency for dependency in optional if dependency in env.module_list]
        for name, (required, optional) in env.module_dependencies.items()
    }
    waiting = list(env.module_list)
    ordered = []
    while waiting:
        name = waiting.pop()
        if all(dependency in ordered for dependency in needs.get(name, [])):
            ordered.append(name)
        else:
            waiting.insert(0, name)  # Comes round again once more of the others are placed.
    for name in ordered:
        env.module_list.move_to_end(name)


def _run_hidden(command_line, env):
    """Run a command with no console window, passing on anything it writes to stderr."""
    startupinfo = subprocess.STARTUPINFO()
    startupinfo.dwFlags |= subprocess.STARTF_USESHOWWINDOW
    process = subprocess.Popen(
        command_line,
        stdin=subprocess.PIPE,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        startupinfo=startupinfo,
        shell=False,
        env=env,
        text=True,
    )
    _, errors = process.communicate()
    status = process.wait()
    if status:
        print_error(errors)
    elif errors and not errors.isspace():
        print(errors)
    return status


# SCons calls a SPAWN function with these five arguments.
def _windows_spawn(sh, escape, cmd, args, env):
    # SCons deletes its response files with `del`, which is not a program of its own.
    if cmd == "del":
        os.remove(args[1])
        return 0
    text_env = {str(key): str(value) for key, value in env.items()}
    return _run_hidden(cmd + " " + " ".join(args[1:]), text_env)


def use_windows_spawn_fix(self):
    """Start Windows tools directly, so that the shell's length limit cuts no command off."""
    if os.name == "nt":
        self["SPAWN"] = _windows_spawn


# Label of a build step, the file it names and the SCons variables that print it.
_QUIET_MESSAGES = [
    ("Compiling", "$SOURCE", ["CXXCOMSTR", "CCCOMSTR", "SWIFTCOMSTR", "JAVACCOMSTR"]),
    ("Compiling shared", "$SOURCE", ["SHCCCOMSTR", "SHCXXCOMSTR"]),
    ("Linking Program", "$TARGET", ["LINKCOMSTR"]),
    ("Linking Static Library", "$TARGET", ["ARCOMSTR"]),
    ("Ranlib Library", "$TARGET", ["RANLIBCOMSTR"]),
    ("Linking Shared Library", "$TARGET", ["SHLINKCOMSTR"]),
    ("Creating Java Archive", "$TARGET", ["JARCOMSTR"]),
    ("Creating Compiled Resource", "$TARGET", ["RCCOMSTR"]),
    ("Archiving", "$TARGET", ["ZIPCOMSTR"]),
    ("Generating", "$TARGET", ["GENCOMSTR"]),
]


def no_verbose(env):
    """Print one short line for each build step in place of its command."""
    from dist.utility.color import Ansi, is_stdout_color

    colors = [Ansi.BLUE, Ansi.BOLD, Ansi.REGULAR, Ansi.RESET] if is_stdout_color() else ["", "", "", ""]
    blue, bold, regular, reset = colors
    for label, subject, variables in _QUIET_MESSAGES:
        # The space before "..." keeps the file name Ctrl+clickable in the VS Code terminal.
        message = f"{blue}{label} {bold}{subject}{regular} ...{reset}"
        for variable in variables:
            env[variable] = message


def find_visual_c_batch_file(env):
    """The `vcvarsall.bat` of the Visual Studio that SCons picks."""
    # SCons has no public call for this, so it comes from its MSVC internals.
    from SCons.Tool.MSCommon import vc

    version = vc.get_default_version(env)
    host, target, _ = vc.get_host_target(env, version)
    if env.scons_version < (4, 6, 0):
        return vc.find_batch_file(env, version, host, target)[0]

    # 4.6 takes the product folder in place of `env`. 4.8 renamed the parameters, so they go by position.
    folder = vc.find_vc_pdir(msvc_version=version, env=env)
    return vc.find_batch_file(version, host, target, folder)[0]


def _hint_lines():
    """A stand-in for each binding macro, so that Visual Studio reads its use as a function."""
    yield "#define ORBLIT_CLASS(m_class, m_inherits)"
    for macro in ["ORBLIT_VIRTUAL", "EXBIND", "MODBIND"]:
        for count in range(13):
            for suffix in ["", "R", "C", "RC"]:
                parameters = ["m_ret"] if "R" in suffix else []
                parameters += ["m_name"] + [f"type{index}" for index in range(1, count + 1)]
                yield f"#define {macro}{count}{suffix}({', '.join(parameters)})"


def generate_cpp_hint_file(filename):
    # An existing file may hold edits of the user's own.
    if os.path.isfile(filename):
        return
    try:
        with open(filename, "w", encoding="utf-8", newline="\n") as file:
            file.writelines(line + "\n" for line in _hint_lines())
    except OSError:
        print_warning("Could not write cpp.hint file.")


def glob_recursive(pattern, node="."):
    """Every file matching `pattern` in `node` and the folders below it, deepest first."""
    from SCons import Node
    from SCons.Script import Glob

    found = []
    for child in Glob(str(node) + "/*", source=True):
        if type(child) is Node.FS.Dir:
            found += glob_recursive(pattern, child)
    return found + Glob(str(node) + "/" + pattern, source=True)


def precious_program(env, program, sources, **args):
    """A program SCons keeps while relinking, so that the linker can update it in place."""
    node = env.Program(program, sources, **args)
    env.Precious(node)
    return node


def _uncached(env, node):
    """Keep `node` out of the build cache: linking it again costs less than storing it."""
    env.NoCache(node)
    return node


def add_shared_library(env, name, sources, **args):
    return _uncached(env, env.SharedLibrary(name, sources, **args))


def add_library(env, name, sources, **args):
    return _uncached(env, env.Library(name, sources, **args))


def add_program(env, name, sources, **args):
    return _uncached(env, env.Program(name, sources, **args))


def CommandNoCache(env, target, sources, command, **args):
    return _uncached(env, env.Command(target, sources, command, **args))


def Run(env, function, comstr="$GENCOMSTR"):
    """An action that calls a Python builder and prints the short "Generating" line."""
    from SCons.Script import Action

    return Action(function, comstr)


def detect_darwin_toolchain_path(env):
    """Fill in `APPLE_TOOLCHAIN_PATH` from the selected Xcode, unless it was given."""
    if env["APPLE_TOOLCHAIN_PATH"]:
        return
    try:
        xcode = subprocess.check_output(["xcode-select", "-p"]).strip().decode("utf-8")
    except (subprocess.CalledProcessError, OSError):
        print_error("Failed to find SDK path while running 'xcode-select -p'.")
        raise
    if xcode:
        env["APPLE_TOOLCHAIN_PATH"] = xcode + "/Toolchains/XcodeDefault.xctoolchain"


# Apple platform to its `xcrun` SDK name and the build option that holds the SDK's folder.
_APPLE_SDKS = {
    "macos": ("macosx", "MACOS_SDK_PATH"),
    "ios": ("iphoneos", "APPLE_SDK_PATH"),
    "iossimulator": ("iphonesimulator", "APPLE_SDK_PATH"),
    "visionos": ("xros", "APPLE_SDK_PATH"),
    "visionossimulator": ("xrsimulator", "APPLE_SDK_PATH"),
}


def detect_darwin_sdk_path(platform, env):
    """Fill in the SDK folder option of an Apple platform, unless it was given."""
    if platform not in _APPLE_SDKS:
        raise Exception("Invalid platform argument passed to detect_darwin_sdk_path")
    sdk, option = _APPLE_SDKS[platform]
    if env[option]:
        return
    try:
        folder = subprocess.check_output(["xcrun", "--sdk", sdk, "--show-sdk-path"]).strip().decode("utf-8")
    except (subprocess.CalledProcessError, OSError):
        print_error(f"Failed to find SDK path while running 'xcrun --sdk {sdk} --show-sdk-path'.")
        raise
    if folder:
        env[option] = folder


def _version_command(env):
    """The command that prints the compiler's version. `CXX` may name a wrapper such as ccache."""
    import shlex

    return shlex.split(env.subst(env["CXX"]), posix=False) + ["--version"]


def is_apple_clang(env):
    if env["platform"] not in ["macos", "ios"] or not using_clang(env):
        return False
    try:
        banner = subprocess.check_output(_version_command(env)).strip().decode("utf-8")
    except (subprocess.CalledProcessError, OSError):
        print_warning("Couldn't parse CXX environment variable to infer compiler version.")
        return False
    return banner.startswith("Apple")


def _version_pattern(after, names, tail=""):
    """A regex for `1.2.3` after the text `after`, naming each number. Later numbers are optional."""
    first, *rest = names
    optional = "".join(rf"(?:\.(?P<{name}>\d*))?" for name in rest)
    return rf"(?:(?<={after})|(?<=\) )|(?<=^))(?P<{first}>\d+){optional}{tail}"


# What may follow the numbers: `-metadata`, `+metadata` and a build date.
_VERSION_TAIL = (
    r"(?:-(?P<metadata1>[0-9a-zA-Z-]*))?"
    r"(?:\+(?P<metadata2>[0-9a-zA-Z-]*))?"
    r"(?: (?P<date>[0-9]{8}|[0-9]{6})(?![0-9a-zA-Z]))?"
)
_SEMANTIC_KEYS = ["major", "minor", "patch"]
_APPLE_KEYS = ["apple_major", "apple_minor", "apple_patch1", "apple_patch2", "apple_patch3"]


def _read_cxx_version(env, found):
    # `-dumpversion` is no use: some GCC distributions answer with the major number alone,
    # and old Clang answered 4.2.1.
    try:
        command = _version_command(env)
        banner = subprocess.check_output(command, shell=(os.name == "nt"), encoding="utf-8").strip()
    except (subprocess.CalledProcessError, OSError):
        print_warning("Couldn't parse CXX environment variable to infer compiler version.")
        return

    patterns = [
        _version_pattern("version ", _SEMANTIC_KEYS, _VERSION_TAIL),
        _version_pattern("clang-", _APPLE_KEYS),
    ]
    for pattern in patterns:
        match = re.search(pattern, banner)
        if match is not None:
            found.update({key: value for key, value in match.groupdict().items() if value is not None})
    for key in _SEMANTIC_KEYS + _APPLE_KEYS:
        found[key] = int(found[key]) if str(found[key] or "").isdigit() else -1


def _read_msvc_version(env, found):
    # `-latest` is the newest install, which is nearly always the one in use.
    command = [env["VSWHERE"], "-latest", "-prerelease", "-products", "*", "-utf8"]
    try:
        report = subprocess.check_output(command, encoding="utf-8").strip()
    except (subprocess.CalledProcessError, OSError):
        print_warning("Couldn't find vswhere to determine compiler version.")
        return

    for line in report.splitlines():
        key, _, value = line.partition(":")
        if key == "catalog_buildVersion":
            found["metadata1"] = value
        elif key == "catalog_productSemanticVersion":
            # The suffix is text such as `insiders+11116.177`.
            match = re.match(r" ([0-9]*).([0-9]*).([0-9]*)-?([a-z0-9.+]*)", value)
            if match is not None:
                found.update(major=int(match[1]), minor=int(match[2]), patch=int(match[3]), metadata2=match[4])


def get_compiler_version(env):
    """The compiler's version, read once per run.

    - major, minor, patch: the semantic version, -1 when unknown
    - metadata1, metadata2, date: extra text from the version banner
    - apple_major to apple_patch3: the build number of Apple Clang
    """
    global _compiler_version
    if _compiler_version is None:
        found = dict.fromkeys(_SEMANTIC_KEYS + _APPLE_KEYS, -1) | dict.fromkeys(["metadata1", "metadata2", "date"], "")
        if env.msvc and not using_clang(env):
            _read_msvc_version(env, found)
        else:
            _read_cxx_version(env, found)
        _compiler_version = found
    return _compiler_version


def _compiler_named(env, name):
    return name in os.path.basename(env["CC"])


def using_gcc(env):
    return _compiler_named(env, "gcc")


def using_clang(env):
    return _compiler_named(env, "clang")


def using_emcc(env):
    return _compiler_named(env, "emcc")


def _read_node_count(path):
    try:
        with open(path, "r", encoding="utf-8") as file:
            return int(file.readline())
    except OSError:
        return 0


class _ProgressMeter:
    """Counts built nodes and shows them as a share of the last build's total."""

    def __init__(self, count_path, wanted):
        self.count = 0
        self.total = _read_node_count(count_path)
        # A redirected stream would keep every update, so only a terminal gets them.
        self.display = bool(wanted and sys.stdout.isatty())
        if self.display and not self.total:
            print_info("Performing initial build, progress percentage unavailable!")
            self.display = False

    def __call__(self, node, *args, **kwargs):
        self.count += 1
        if self.display:
            percent = int(min(self.count * 100 / self.total, 100))
            sys.stdout.write(f"\r[{percent:3d}%] ")
            sys.stdout.flush()


def show_progress(env):
    # Ninja draws its own progress.
    if env["ninja"]:
        return

    from SCons.Script import Progress
    from SCons.Script.Main import GetBuildFailures

    count_path = base_folder / ".scons_node_count"
    meter = _ProgressMeter(count_path, env["progress"])
    Progress(meter)

    def save_node_count():
        # A failed or empty build would leave a total that is too low.
        if GetBuildFailures() or not meter.count:
            return
        with contextlib.suppress(OSError), open(count_path, "w", encoding="utf-8", newline="\n") as file:
            file.write(f"{meter.count}\n")

    atexit.register(save_node_count)


_SIZE_UNITS = ["bytes", "KiB", "MiB", "GiB", "TiB", "PiB", "EiB", "ZiB", "YiB"]


def convert_size(size_bytes: int) -> str:
    if size_bytes == 0:
        return "0 bytes"
    unit = math.floor(math.log(size_bytes, 1024))
    return f"{round(size_bytes / math.pow(1024, unit), 2)} {_SIZE_UNITS[unit]}"


def get_size(start_path: str = ".") -> int:
    walk = os.walk(start_path)
    return sum(os.path.getsize(os.path.join(folder, name)) for folder, _, names in walk for name in names)


def _cache_entries(cache_path):
    """Each cached file as `(path, size, last access)`, the access in whole seconds."""
    entries = []
    for path in glob.glob(os.path.join(cache_path, "*", "*")):
        try:
            size, accessed = os.stat(path)[6:8]
        except OSError:
            print_error(f'Failed to access cache file "{path}"; skipping.')
            continue
        entries.append((path, size, accessed))
    return entries


def _past_limit(entries, limit):
    """The files that no longer fit in `limit` bytes, keeping the most recently used."""
    newest_first = sorted(entries, key=lambda entry: entry[2], reverse=True)
    total = 0
    for index, (_, size, _) in enumerate(newest_first):
        total += size
        if total > limit:
            return [path for path, _, _ in newest_first[index:]]
    return []


def clean_cache(cache_path: str, cache_limit: int, verbose: bool) -> None:
    if not cache_limit:
        return

    removed = 0
    for path in _past_limit(_cache_entries(cache_path), cache_limit):
        try:
            os.remove(path)
            removed += 1
        except OSError:
            print_error(f'Failed to remove cache file "{path}"; skipping.')
    if verbose and removed:
        print_info(f"Purged {removed} file{'' if removed == 1 else 's'} from cache.")


def _cache_folder(env):
    if env["cache_path"]:
        return cast(str, env["cache_path"])
    folder = os.environ.get("SCONS_CACHE")
    if folder:
        print_warning("Environment variable `SCONS_CACHE` is deprecated; use `cache_path` argument instead.")
    return folder or ""


def _cache_limit(env):
    """The size the cache may grow to, in bytes. 0 is unlimited, as is a negative option."""
    gibibytes = 0.0
    if env["cache_limit"]:
        gibibytes = float(env["cache_limit"])
    elif os.environ.get("SCONS_CACHE_LIMIT"):
        print_warning("Environment variable `SCONS_CACHE_LIMIT` is deprecated; use `cache_limit` argument instead.")
        gibibytes = float(os.environ["SCONS_CACHE_LIMIT"]) / 1024  # This variable is in MiB.
    return max(0, int(gibibytes * 1024**3))


def prepare_cache(env) -> None:
    folder = _cache_folder(env)
    if not folder:
        return

    env.CacheDir(folder)
    print(f'SCons cache enabled... (path: "{folder}")')

    limit = _cache_limit(env)
    if env["verbose"]:
        capped = f" (limit: {convert_size(limit)})" if limit else ""
        print_info(f"Current cache size is {convert_size(get_size(folder))}{capped}")

    atexit.register(clean_cache, folder, limit, env["verbose"])


def prepare_purge(env):
    """On exit, delete the outputs of failed steps, so that none passes for up to date."""
    from SCons.Script.Main import GetBuildFailures

    def purge_flaky_files():
        kept = env["ninja_file"]
        for failure in GetBuildFailures():
            path = failure.node.path
            if os.path.isfile(path) and path != kept:
                os.remove(path)

    atexit.register(purge_flaky_files)


def prepare_timer():
    """Report on exit how long the build took."""
    import time

    def report(started):
        elapsed = time.time() - started
        clock = time.strftime("%H:%M:%S", time.gmtime(elapsed))
        print_info(f"Time elapsed: {clock}.{(elapsed % 1) * 100:02.0f}")

    atexit.register(report, time.time())


def dump(env):
    """Write the build environment to `.scons_env.json`, for debugging and outside tools."""
    with open(".scons_env.json", "w", encoding="utf-8", newline="\n") as file:
        file.write(env.Dump(format="json"))


# Visual Studio project generation, run by `scons vsproj=yes`.
#
# A platform joins the solution by having a `msvs.py`. Only the platform, target and arch of
# the current run get a `.props` file with build commands, defines and include folders, as only
# their environment is known. Run once per combination to fill in the rest. The run stops before
# compiling, so it works while the build is broken. `vsproj_gen_only=no` builds as well.

_VS_EXTENSIONS = {
    "headers": [".h", ".hh", ".hpp", ".hxx", ".inc", ".inl"],
    "sources": [".c", ".cc", ".cpp", ".cxx", ".m", ".mm", ".java"],
    "others": [".natvis", ".glsl", ".rc"],
}
# Each kind of file: its project item element, its filter folder and its template key.
_VS_KINDS = {
    "headers": ("ClInclude", "Header Files", "INCLUDES"),
    "sources": ("ClCompile", "Source Files", "COMPILES"),
    "others": ("None", "Other Files", "OTHERS"),
}
# Arguments of this run that the commands stored in the project set for themselves, or drop.
# Visual Studio cannot show the progress meter.
_VS_OWN_ARGUMENTS = {"vsproj", "vsproj_gen_only", "vsproj_props_only", "progress", "platform", "target", "arch"}
_UUID = r"[0-9a-fA-F]{8}\b-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-\b[0-9a-fA-F]{12}"


def _host_platform():
    if sys.platform.startswith(("linux", "dragonfly", "freebsd", "netbsd", "openbsd")):
        return "linuxbsd"
    return "macos" if sys.platform == "darwin" else "windows"


@contextlib.contextmanager
def _msvs_module(folder):
    """The `msvs.py` of one platform. They share a module name, so each is unloaded after use."""
    path = "./" + folder
    sys.path.insert(0, path)
    import msvs

    try:
        yield msvs
    finally:
        sys.path.remove(path)
        sys.modules.pop("msvs")


def _read_vs_platform(folder, env, found):
    # A platform whose `msvs.py` fails is left out, so it cannot stop the others.
    with _msvs_module(folder) as msvs, contextlib.suppress(Exception):
        name = os.path.basename(folder)
        platforms = msvs.get_platforms()
        config = {"platform": name, "targets": msvs.get_configurations()}
        config["arches"] = [(entry[0], entry[1]) for entry in platforms]
        found["platforms"].append(config)

        if env["platform"] == name:
            found["build_prefix"] = msvs.get_build_prefix(env)
            found["active"] = config
        if _host_platform() == name:
            found["host"] = config
            matching = (label for label, arch in config["arches"] if arch == found["host_arch"])
            found["host_arch"] = next(matching, found["host_arch"])


def _read_vs_platforms(env):
    """What the platforms offer. `active` is the one being built and `host` is this machine's."""
    found = {"platforms": [], "active": {}, "host": {}, "build_prefix": [], "host_arch": detect_arch()}
    for folder in sorted(glob.glob("platform/*")):
        if os.path.isdir(folder) and os.path.exists(folder + "/msvs.py"):
            _read_vs_platform(folder, env, found)
    return found


def _glob_with_folders(pattern, folders, node="."):
    """`glob_recursive`, also noting in `folders` each folder with a match and its parents."""
    from SCons import Node
    from SCons.Script import Glob

    found = []
    for child in Glob(str(node) + "/*", source=True):
        if type(child) is Node.FS.Dir:
            found += _glob_with_folders(pattern, folders, child)

    matches = Glob(str(node) + "/" + pattern, source=True)
    if matches and str(node) not in folders:
        parts = str(node).split("\\")
        for depth in range(1, len(parts) + 1):
            parent = "\\".join(parts[:depth])
            if parent not in folders:
                folders.append(parent)
    return found + matches


def _vs_tree():
    """`(files, folders)` of each kind across the source tree, as Windows paths."""
    tree = {}
    for kind, extensions in _VS_EXTENSIONS.items():
        folders = []
        matches = (file for extension in extensions for file in _glob_with_folders("*" + extension, folders))
        tree[kind] = ([str(file).replace("/", "\\") for file in matches], folders)
    return tree


def _built_files(root):
    """The paths of everything `root` is built from, walked through the dependency graph."""
    paths = set()
    seen = set()
    pending = [root]
    while pending:
        for child in pending.pop().children():
            if id(child) not in seen:
                seen.add(id(child))
                pending.append(child)
                paths.add(getattr(child, "path", ""))
    return paths


def _fill_template(name, values):
    """`dist/msvs/<name>.template` with each `%%KEY%%` replaced."""
    with open(f"dist/msvs/{name}.template", "r", encoding="utf-8") as file:
        text = file.read()
    for key, value in values.items():
        text = text.replace(f"%%{key}%%", value)
    return text


def _write_crlf(path, text):
    with open(path, "w", encoding="utf-8", newline="\r\n") as file:
        file.write(text)


def _filters_current(path, checksum):
    if not os.path.exists(path):
        return False
    with open(path, "r", encoding="utf-8") as file:
        match = re.search(r"(?ms)^<!-- CHECKSUM$.([0-9a-f]{32})", file.read())
    return match is not None and match[1] == checksum


def _write_vs_filters(project_name, tree):
    path = f"{project_name}.vcxproj.filters"
    names = sorted(name for files, folders in tree.values() for name in files + folders)
    checksum = hashlib.md5(json.dumps(names).encode("utf-8")).hexdigest()
    # An unchanged tree keeps the file and its UUIDs, so Visual Studio sees no change.
    if _filters_current(path, checksum):
        return

    print(f"Regenerating {path}")
    values = {f"UUID{index}": str(uuid.uuid4()) for index in range(1, 10)}
    values["FILTERS"] = "".join(
        f'<Filter Include="{title}\\{folder}"><UniqueIdentifier>{{{uuid.uuid4()}}}</UniqueIdentifier></Filter>\n'
        for kind, (_, title, _) in _VS_KINDS.items()
        for folder in tree[kind][1]
    )
    for kind, (tag, title, key) in _VS_KINDS.items():
        values[key] = "".join(
            f'<{tag} Include="{file}"><Filter>{title}\\{os.path.dirname(file)}</Filter></{tag}>\n'
            for file in tree[kind][0]
        )
    values["HASH"] = checksum
    _write_crlf(path, _fill_template("vcxproj.filters", values))


def _item_group(file):
    """The name of the property that lists the built files of `file`'s folder."""
    return os.path.dirname(file).replace("\\", "_")


def _vs_items(tree):
    """The project item of every file. Each is hidden unless its folder's list names it."""
    lines = []
    for kind, (tag, _, _) in _VS_KINDS.items():
        for file in tree[kind][0]:
            listed = f"$(ActiveProjectItemList_{_item_group(file)}.Contains(';{file};'))"
            lines += [
                f'<{tag} Include="{file}">',
                f'  <ExcludedFromBuild Condition="!{listed}">true</ExcludedFromBuild>',
                f"</{tag}>",
            ]
    return lines


def _active_lists(tree, built):
    """One property per folder, naming the files in it that the current build compiles."""
    groups = {}
    for kind in _VS_KINDS:
        for file in tree[kind][0]:
            if file in built:
                groups.setdefault(_item_group(file), []).append(file)
    return [
        f"<ActiveProjectItemList_{name}>;{';'.join(files)};</ActiveProjectItemList_{name}>"
        for name, files in groups.items()
    ]


def _vs_commands(env, prefix, extra_arguments, project_name):
    """The command lines Visual Studio runs to build, rebuild and clean."""
    common = [
        # MSBuild would read the trailing backslash of `$(ProjectDir)` as escaping the closing quote.
        "--directory=&quot;$(ProjectDir.TrimEnd(&apos;\\&apos;))&quot;",
        "--file=SConstruct",
        "progress=no",
        f"platform={env['platform']}",
        f"target={env['target']}",
        f"arch={env['arch']}",
    ]
    common += [f"{key}={value}" for key, value in extra_arguments.items()]
    rebuild = ["vsproj=yes", "vsproj_props_only=yes", "vsproj_gen_only=no", f"vsproj_name={project_name}"]

    arguments = {"BUILD": common, "REBUILD": rebuild + common, "CLEAN": ["--clean"] + common}
    return {
        key: "echo Starting SCons &amp; " + " ".join(prefix + ["scons"] + words) for key, words in arguments.items()
    }


def _define_text(define):
    if type(define) in [tuple, list]:
        return define[0] if len(define) == 1 else f"{define[0]}={define[1]}"
    return define


def _write_vs_props(env, active, values, project_name):
    """The `.props` file of the current platform, target and arch."""
    # `modules_enabled.gen.h` is written by a build, and only for the last platform built. So
    # Visual Studio gets the define of each module here.
    env.Append(VSHINT_DEFINES=[f"MODULE_{module.upper()}_ENABLED" for module in env.module_list])

    matching = (f"{env['target']}|{label}" for label, arch in active["arches"] if arch == env["arch"])
    values["CONDITION"] = f"'$(OrblitConfiguration)|$(OrblitPlatform)'=='{next(matching, '')}'"
    values["EXTRA_ITEMS"] = ""
    values["OUTPUT"] = os.path.join("bin", f"orblit{env['PROGSUFFIX']}")
    defines = list(env["CPPDEFINES"]) + list(env.get("VSHINT_DEFINES", []))
    values["DEFINES"] = ";".join(_define_text(define) for define in defines)
    includes = [*env["CPPPATH"], *env.get("VSHINT_INCLUDES", []), *get_default_include_paths(env)]
    values["INCLUDES"] = ";".join(str(folder) for folder in includes)
    values["OPTIONS"] = " ".join(env.subst(flags) for flags in ["$CCFLAGS", "$CXXFLAGS", "$VSHINT_OPTIONS"])

    path = f"{project_name}.{env['platform']}.{env['target']}.{env['arch']}.generated.props"
    _write_crlf(path, _fill_template("props", values))


def _solution_uuids(project_name):
    """The project and solution UUIDs of the solution on disk, or new ones."""
    project = str(uuid.uuid4())
    solution = str(uuid.uuid4())
    path = f"{project_name}.sln"
    if not os.path.exists(path):
        return project, solution

    with open(path, "r", encoding="utf-8") as file:
        for line in file.read().splitlines():
            if line.startswith('Project("{8BC9CEB8-8B4A-11D0-8D11-00A0C91BC942}")'):
                project = re.search(r"\"{(\b" + _UUID + r"\b)}\"$", line)[1]
            elif line.strip().startswith("SolutionGuid ="):
                solution = re.search(r"{(\b" + _UUID + r"\b)}", line)[1]
                break
    return project, solution


def _add_configuration(lines, configuration, label):
    lines["configurations"] += [
        f'<ProjectConfiguration Include="{configuration}|{label}">',
        f"  <Configuration>{configuration}</Configuration>",
        f"  <Platform>{label}</Platform>",
        "</ProjectConfiguration>",
    ]
    lines["properties"] += [
        f"<PropertyGroup Condition=\"'$(Configuration)|$(Platform)'=='{configuration}|{label}'\">",
        f"  <OrblitConfiguration>{configuration}</OrblitConfiguration>",
        f"  <OrblitPlatform>{label}</OrblitPlatform>",
        "</PropertyGroup>",
    ]


def _props_import(name):
    path = f"$(MSBuildProjectDirectory)\\{name}"
    return f'<Import Project="{path}" Condition="Exists(\'{path}\')"/>'


def _add_arch_entries(lines, config, entry, ids):
    """The entries of one arch of one platform. `entry` is its `(Visual Studio name, arch)`."""
    label, arch = entry
    project_name, project_uuid, host_arch = ids
    # Visual Studio wants every configuration on every platform. A platform with no editor
    # gets an `editor` entry that points at the host's and never builds.
    if "editor" not in config["targets"]:
        lines["section1"].append(f"editor|{label} = editor|{label}")
        lines["section2"].append(f"{{{project_uuid}}}.editor|{label}.ActiveCfg = editor|{host_arch}")
        _add_configuration(lines, "editor", label)

    solution_label = label
    for target in config["targets"]:
        # 32-bit Windows is `Win32` to the project and `x86` to the solution.
        if config["platform"] == "windows" and target == "editor" and arch == "x86_32":
            solution_label = "x86"
        _add_configuration(lines, target, label)
        lines["imports"].append(_props_import(f"{project_name}.{config['platform']}.{target}.{arch}.generated.props"))
        solution_entry = f"{target}|{solution_label}"
        lines["section1"].append(f"{solution_entry} = {solution_entry}")
        lines["section2"] += [
            f"{{{project_uuid}}}.{solution_entry}.ActiveCfg = {target}|{label}",
            f"{{{project_uuid}}}.{solution_entry}.Build.0 = {target}|{label}",
        ]


def _vs_entries(found, project_name, project_uuid):
    """The lines that each configuration adds to the project and the solution."""
    lines = {"configurations": [], "imports": [], "properties": [], "section1": [], "section2": []}
    ids = (project_name, project_uuid, found["host_arch"])
    for config in found["platforms"]:
        # A solution tells builds apart by configuration and platform name alone, here target
        # and arch. So only one OS can own `editor|x64`, and it is the host.
        if "editor" in config["targets"] and config["platform"] != found["host"].get("platform"):
            continue
        for entry in config["arches"]:
            _add_arch_entries(lines, config, entry, ids)

    # Imported last, so a user's own file can override anything above it.
    lines["imports"].append(_props_import(f"{project_name}.vs.user.props"))
    return lines


def _write_vs_solution(project_name, lines, items, uuids):
    project_uuid, solution_uuid = uuids
    project = {
        "UUID": project_uuid,
        "CONFS": "\n    ".join(lines["configurations"]),
        "IMPORTS": "\n  ".join(lines["imports"]),
        "DEFAULT_ITEMS": "\n    ".join(items),
        "PROPERTIES": "\n  ".join(lines["properties"]),
    }
    _write_crlf(f"{project_name}.vcxproj", _fill_template("vcxproj", project))
    solution = {
        "NAME": project_name,
        "UUID": project_uuid,
        "SLNUUID": solution_uuid,
        "SECTION1": "\n\t\t".join(sorted(lines["section1"])),
        "SECTION2": "\n\t\t".join(sorted(lines["section2"])),
    }
    _write_crlf(f"{project_name}.sln", _fill_template("sln", solution))


def _vs_flag(arguments, name, default):
    """A yes or no argument. Text that SCons cannot read as one gives `default`."""
    from SCons.Variables.BoolVariable import _text2bool

    try:
        return _text2bool(arguments[name])
    except (KeyError, ValueError, AttributeError):
        return default


def generate_vs_project(env, original_args, project_name="orblit"):
    """Write the Visual Studio solution, project, filters and current `.props` file."""
    extra_arguments = {key: value for key, value in original_args.items() if key not in _VS_OWN_ARGUMENTS}
    found = _read_vs_platforms(env)
    tree = _vs_tree()
    _write_vs_filters(project_name, tree)

    built = _built_files(env.File(f"#bin/orblit{env['PROGSUFFIX']}"))
    if found["active"]:
        values = _vs_commands(env, found["build_prefix"], extra_arguments, project_name)
        values["PROPERTIES"] = "\n    ".join(_active_lists(tree, built))
        _write_vs_props(env, found["active"], values, project_name)

    uuids = _solution_uuids(project_name)
    lines = _vs_entries(found, project_name, uuids[0])
    # Rewriting only the `.props` file leaves the user's changes to the solution alone.
    if not _vs_flag(original_args, "vsproj_props_only", False):
        _write_vs_solution(project_name, lines, _vs_items(tree), uuids)

    if _vs_flag(original_args, "vsproj_gen_only", True):
        sys.exit()


_GUARDED_EXTENSIONS = (".h", ".hh", ".hpp", ".hxx", ".inc")
_COPYRIGHT_WIDTH = 70


def generate_copyright_header(filename: str) -> str:
    name = os.path.basename(filename).ljust(_COPYRIGHT_WIDTH)
    if len(name) > _COPYRIGHT_WIDTH:
        print_warning(f'Filename "{name}" too large for copyright header.')
    return f"/{'*' * 74}/\n/*  {name}*/\n"


@contextlib.contextmanager
def generated_wrapper(path: str, guard: bool | None = None) -> Generator[TextIO, None, None]:
    """Create a generated source file and yield a buffer for its body.

    The header, the warning and `#pragma once` are added around the body. An `.out` file is
    a test's expected output, so it gets the body alone. `guard` defaults to True for headers.
    """
    with open(path, "wt", encoding="utf-8", newline="\n") as file:
        if not path.endswith(".out"):
            file.write(generate_copyright_header(path))
            file.write("\n/* THIS FILE IS GENERATED. EDITS WILL BE LOST. */\n\n")
            if path.endswith(_GUARDED_EXTENSIONS) if guard is None else guard:
                file.write("#pragma once\n\n")

        with StringIO(newline="\n") as body:
            yield body
            file.write(body.getvalue().strip() or "/* NO CONTENT */")

        file.write("\n")


def get_buffer(path: str) -> bytes:
    with open(path, "rb") as file:
        return file.read()


def _compress_zstandard(buffer, level, long_distance):
    try:
        import zstandard
    except ImportError:
        print_error("This Python has no zstd support. Install the `zstandard` module.")
        sys.exit(255)
    parameters = zstandard.ZstdCompressionParameters.from_level(level, enable_ldm=long_distance)
    return zstandard.ZstdCompressor(compression_params=parameters).compress(buffer)


def compress_buffer_zstd(buffer: bytes, env):
    """`buffer` compressed with zstd, harder for a production build."""
    level = 20 if env["production"] else 7
    # Long distance matching shrinks the editor translations at low levels, for about 30% more
    # time to decompress. It does not help at high levels.
    long_distance = not (env["production"] or env.dev_build)
    try:
        from compression import zstd
    except ImportError:
        # Python before 3.14, or a 3.14 built without zstd, as on Alpine.
        return _compress_zstandard(buffer, level, long_distance)
    parameter = zstd.CompressionParameter
    options = {parameter.compression_level: level, parameter.enable_long_distance_matching: long_distance}
    return zstd.compress(buffer, options=options)


def compress_buffer(buffer: bytes) -> bytes:
    # The best ratio. The build pays for it once.
    return zlib.compress(buffer, zlib.Z_BEST_COMPRESSION)


def format_buffer(buffer: bytes, indent: int = 0, width: int = 120) -> str:
    """The bytes as a comma separated list, wrapped to `width` at a depth of `indent` tabs."""
    # A tab counts as four columns, and each line keeps room for its last number.
    columns = width - (indent * 4) - 6
    numbers = ", ".join(map(str, buffer))
    return re.sub(f"(.{{{columns}}},) (?:, )?", "\\g<1>\n" + "\t" * indent, numbers)


def make_fonts_header(target, source, env):
    """Embed each font as a byte array. FreeType reads from that memory, so it is not compressed."""
    with generated_wrapper(str(target[0])) as file:
        for path in map(str, source):
            data = get_buffer(path)
            symbol = "_font_" + os.path.splitext(os.path.basename(path))[0]
            file.write(f"inline constexpr int {symbol}_size = {len(data)};\n")
            file.write(f"inline constexpr unsigned char {symbol}[] = {{\n\t{format_buffer(data, 1)}\n}};\n\n")


# `'` needs no escape, because the literals these go into are in double quotes.
_C_ESCAPES = str.maketrans({
    "\\": "\\\\",
    "\a": "\\a",
    "\b": "\\b",
    "\f": "\\f",
    "\n": "\\n",
    "\r": "\\r",
    "\t": "\\t",
    "\v": "\\v",
    '"': '\\"',
})
# MSVC limits the length of one string literal, so longer text is split.
_MAX_LITERAL = 16 * 1024


def to_escaped_cstring(value: str) -> str:
    return value.translate(_C_ESCAPES)


def _literal_length(data, start):
    """How many bytes go into the full size literal that begins at `start`."""
    # A split between paragraphs keeps the generated file readable.
    paragraph = data[start : start + _MAX_LITERAL].rfind(b"\n\n")
    if paragraph != -1:
        return paragraph + 1

    end = start + _MAX_LITERAL
    # A UTF-8 continuation byte is 10xxxxxx. A cut just before one would split a character.
    while end < len(data) and data[end] & 0xC0 == 0x80:
        end -= 1
    return end - start


def to_raw_cstring(value: str | list[str]) -> str:
    if isinstance(value, list):
        value = "\n".join(value) + "\n"
    data = value.encode()

    literals = []
    start = 0
    while start <= len(data):
        length = _MAX_LITERAL
        if len(data) - start >= _MAX_LITERAL:
            length = _literal_length(data, start)
        literals.append(f'R"<!>({data[start : start + length].decode()})<!>"')
        start += length

    if len(literals) == 1:
        return literals[0]
    # The parentheses stop clang warning about joined literals.
    return f"({' '.join(literals)})"


def get_default_include_paths(env):
    """The system include folders, as the compiler reports them."""
    if env.msvc:
        return []
    main_path = os.path.join(env.Dir("#main").abspath, "main.cpp")
    command = [env.subst("$CXX"), main_path, "-x", "c++", "-v"]
    output = subprocess.run(command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True).stdout
    match = re.search(r"#include <\.\.\.> search starts here:([\S\s]*)End of search list.", output)
    if not match:
        print_warning("Failed to find the include paths in the compiler output.")
        return []
    return [line.strip() for line in match[1].strip().splitlines()]
