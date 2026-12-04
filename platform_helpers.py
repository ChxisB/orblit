import os
import platform
import shutil
import subprocess
import sys

import methods

# multiprocessing clashes with SCons over cPickle, so no script can use it.


# Every CPU architecture the engine builds for.
architectures = ["x86_32", "x86_64", "arm32", "arm64", "rv64", "ppc64", "wasm32", "loongarch64"]
architecture_aliases = {
    "x86": "x86_32",
    "x64": "x86_64",
    "amd64": "x86_64",
    "armv7": "arm32",
    "armv8": "arm64",
    "arm64v8": "arm64",
    "aarch64": "arm64",
    "rv": "rv64",
    "riscv": "rv64",
    "riscv64": "rv64",
    "ppc64le": "ppc64",
    "loong64": "loongarch64",
}

# Releases of AccessKit that ship no version file, told apart by the SHA-1 of accesskit.h.
_ACCESSKIT_HEADER_VERSIONS = {
    "300e20f908da029fc1e3ffa37bc0d2e06adc4334": "0.23.1",
    "02f692f8282c37156092913a3da136825c14d029": "0.22.3",
}

# The target triple suffix swiftc takes for each Apple platform.
_SWIFT_TARGETS = {
    "macos": "macosx10.9",
    "ios": "ios15.0",  # SwiftUI's lifecycle needs iOS 15.0.
    "iossimulator": "ios15.0-simulator",
    "visionos": "xros26.0",
    "visionossimulator": "xros26.0-simulator",
}


def detect_arch():
    host = platform.machine().lower()
    if host in architectures:
        return host
    if host in architecture_aliases:
        return architecture_aliases[host]
    if "86" in host:
        # x86, i386, i486, i586 and i686 all name the same instruction set.
        return "x86_32"
    methods.print_warning(f'Unsupported CPU architecture: "{host}". Falling back to x86_64.')
    return "x86_64"


def validate_arch(arch, platform_name, supported_arches):
    if arch not in supported_arches:
        supported = ", ".join(supported_arches)
        methods.print_error(
            f'Unsupported CPU architecture "{arch}" for {platform_name}. Supported architectures are: {supported}.'
        )
        sys.exit(255)


def get_build_version(short):
    import version

    number = f"{version.major}.{version.minor}"
    if version.patch > 0:
        number += f".{version.patch}"
    if short:
        return number
    status = os.getenv("ORBLIT_VERSION_STATUS", version.status)
    return f"{number}.{status}.{os.getenv('BUILD_NAME', 'custom_build')}"


def version_numbers(text):
    """Split "1.3.231.0" into numbers to compare. A part that is not a number counts as 0."""

    def number(part):
        try:
            return int(part)
        except ValueError:
            return 0

    return [number(part) for part in text.split(".")]


def build_deps_folder(app_data):
    """Return where the dependency install scripts put their downloads."""
    if app_data:
        return os.path.join(app_data, "Orblit", "build_deps")
    return os.path.join(str(methods.base_folder), "bin", "build_deps")


def add_lto_flags(env):
    """Compile and link with the link time optimization the `lto` option names."""
    if env["lto"] == "none":
        return
    flag = "-flto=thin" if env["lto"] == "thin" else "-flto"
    env.Append(CCFLAGS=[flag])
    env.Append(LINKFLAGS=[flag])


def require_llvm_for_thin_lto(env, report):
    if env["lto"] == "thin" and not env["use_llvm"]:
        report("ThinLTO is only compatible with LLVM, use `use_llvm=yes` or `lto=full`.")
        sys.exit(255)


def missing_driver_message(subject, option, python="python", gap="\n"):
    """Tell how to install what `install_<option>.py` downloads, or how to build without it."""
    script = os.path.join("dist", "scripts", f"install_{option}.py")
    return (
        f"The {subject} requires dependencies to be installed.\n"
        f"You can install them by running `{python} {script}`.\n"
        f"{gap}Alternatively, disable this driver by compiling with `{option}=no` explicitly."
    )


def try_add_accesskit(env, report, python="python", gap="\n"):
    """Add the AccessKit headers. Without a usable SDK, turn the option off and return False."""
    sdk = env["accesskit_sdk_path"]
    if not os.path.exists(sdk):
        report(missing_driver_message("screen reader support driver", "accesskit", python, gap))
    elif check_accesskit_version(sdk):
        env.Prepend(CPPPATH=[sdk + "/include"])
        env.Append(CPPDEFINES=["ACCESSKIT_ENABLED"])
        return True
    env["accesskit"] = False
    return False


def try_add_angle(env, variant, python="python"):
    """Add the ANGLE headers and return the library folder. Without one, turn the option off."""
    folder = env["angle_libs"] + "-" + env["arch"] + "-" + variant
    if not os.path.exists(folder):
        folder = env["angle_libs"]
    if not os.path.exists(folder):
        methods.print_warning(missing_driver_message("ANGLE rendering driver", "angle", python))
        env["angle"] = False
        return ""
    env.Prepend(CPPPATH=["#plugins/angle/include"])
    env.AppendUnique(CPPDEFINES=["ANGLE_ENABLED", "EGL_STATIC"])
    return folder


def lipo(prefix, suffix):
    """Join the per architecture binaries. Returns the binary to ship, or "" when none exist."""
    from pathlib import Path

    names = [f"{prefix}.{arch}{suffix}" for arch in architectures]
    found = [name for name in names if Path(name).is_file()]
    if len(found) < 2:
        return found[0] if found else ""
    target = prefix + ".fat" + suffix
    subprocess.run(["lipo", "-create", *found, "-output", target])
    return target


def _installed_accesskit_version(path):
    version_file = os.path.join(path, "version")
    if os.path.exists(version_file):
        with open(version_file) as file:
            return file.read()

    import hashlib

    with open(os.path.join(path, "include", "accesskit.h"), "rb") as header:
        digest = hashlib.sha1(header.read()).hexdigest()
    return _ACCESSKIT_HEADER_VERSIONS.get(digest, "0.21.3")


def check_accesskit_version(path, req_ver="0.23.1"):
    """Return False for a downloaded AccessKit of another version. A hand installed one is trusted."""
    downloaded = os.path.join(build_deps_folder(os.getenv("LOCALAPPDATA")), "accesskit")
    if os.path.abspath(path) != downloaded:
        return True
    found = _installed_accesskit_version(path)
    if version_numbers(found) == version_numbers(req_ver):
        return True
    methods.print_warning(
        f"Incompatible AccessKit version detected. Version required {req_ver}, version found {found}.\n"
        f"You can install required version by running `python3 {os.path.join('dist', 'scripts', 'install_accesskit.py')}`.\n"
        "\nAlternatively, disable this driver by compiling with `accesskit=no` explicitly."
    )
    return False


def get_mvk_sdk_path(osname):
    """Return the newest MoltenVK framework under ~/VulkanSDK, or that folder when none fits."""
    root = os.path.expanduser("~/VulkanSDK")
    if not os.path.exists(root):
        return ""
    newest, found = version_numbers("0.0.0.0"), root
    for entry in os.listdir(root):
        sdk = os.path.join(root, entry)
        numbers = version_numbers(entry)
        if not os.path.isdir(sdk) or numbers <= newest or numbers < version_numbers("1.3.231.0"):
            continue
        # The framework moved in a later SDK, so that location is tried first.
        for layout in ["macOS/lib/MoltenVK.xcframework", "MoltenVK/MoltenVK.xcframework"]:
            framework = os.path.join(sdk, layout)
            if os.path.isfile(os.path.join(framework, osname, "libMoltenVK.a")):
                newest, found = numbers, framework
                break
    return found


def detect_mvk(env, osname):
    """Return the first MoltenVK framework holding a library for `osname`, or ""."""
    candidates = [
        get_mvk_sdk_path(osname),
        "/opt/homebrew/Frameworks/MoltenVK.xcframework",
        "/usr/local/homebrew/Frameworks/MoltenVK.xcframework",
        "/opt/local/Frameworks/MoltenVK.xcframework",
    ]
    if env["vulkan_sdk_path"] != "":
        sdk = os.path.expanduser(env["vulkan_sdk_path"])
        layouts = ["MoltenVK/MoltenVK.xcframework", "macOS/lib/MoltenVK.xcframework"]
        candidates = [os.path.join(sdk, layout) for layout in layouts] + [sdk] + candidates

    for candidate in candidates:
        if candidate and os.path.isfile(os.path.join(candidate, f"{osname}/libMoltenVK.a")):
            print(f"MoltenVK found at: {candidate}")
            return candidate
    return ""


def combine_libs_apple_embedded(target, source, env):
    tool = "${apple_target_triple}libtool" if "osxcross" in env else "libtool"
    inputs = " ".join(f'"{lib.srcnode().abspath}"' for lib in source)
    env.Execute(f'$APPLE_TOOLCHAIN_PATH/usr/bin/{tool} -static -o "{target[0].srcnode().abspath}" {inputs}')


def _copy_libraries_apple_embedded(env, platform, frameworks, module):
    """Join the per architecture libraries of one module and copy them into the Xcode project.

    `frameworks` holds the project folder, then the device and simulator slice names, then the
    release and debug build prefixes.
    """
    app_dir, device, simulator, release, debug = frameworks
    stem = env.Dir("#bin").abspath + "/liborblit" + module + "."
    # The suffix names the simulator when building for it, and lipo is given that part itself.
    suffix = env.extra_suffix.replace(".simulator", "")
    variants = [
        ("release", release, device, "", ""),
        ("debug", debug, device, "", ""),
        ("release", release, simulator, " (simulator)", ".simulator"),
        ("debug", debug, simulator, " (simulator)", ".simulator"),
    ]
    # Every join runs before the first copy.
    binaries = [lipo(stem + prefix, marker + suffix + ".a") for _, prefix, _, _, marker in variants]
    for binary, (kind, _, folder, label, _) in zip(binaries, variants):
        if binary == "":
            continue
        print(f' Copying "{platform}"{label} {kind} framework')
        framework = f"{app_dir}/liborblit{module}.{platform}.{kind}.xcframework"
        shutil.copy(binary, f"{framework}/{folder}/liborblit{module}.a")


def _bundle_names_apple_embedded(platform, env):
    """Return the zip name and the release and debug build prefixes."""
    tail = ".dev" if env.dev_build else ""
    if env["precision"] == "double":
        tail += ".double"
    return "orblit." + platform + tail, platform + ".template_release" + tail, platform + ".template_debug" + tail


def _remove_other_frameworks(app_dir, platform):
    for entry in os.listdir(app_dir):
        ours = entry.startswith(("liborblit.", "liborblit_")) and entry.endswith(".xcframework")
        parts = entry.split(".")
        if ours and len(parts) >= 3 and parts[1] != platform:
            shutil.rmtree(os.path.join(app_dir, entry))


def _copy_moltenvk_apple_embedded(env, app_dir):
    framework = detect_mvk(env, "ios-arm64")
    if framework == "":
        return
    bundled = app_dir + "/MoltenVK.xcframework"
    for folder in ["/ios-arm64", "/ios-arm64_x86_64-simulator"]:
        shutil.copytree(framework + folder, bundled + folder)
    shutil.copy(framework + "/Info.plist", bundled + "/Info.plist")


def _copy_accesskit_apple_embedded(env, app_dir):
    sdk = env.get("accesskit_sdk_path")
    if not sdk:
        return
    framework = os.path.join(sdk, "lib", "ios", "AccessKit.xcframework")
    if os.path.isdir(framework):
        shutil.copytree(framework, app_dir + "/AccessKit.xcframework")


# The platform builders call this with what SCons hands an action, so it takes more than four.
def generate_bundle_apple_embedded(platform, framework_dir, framework_dir_sim, use_mkv, target, source, env):
    """Zip the Xcode project template with this build's libraries in it."""
    app_prefix, rel_prefix, dbg_prefix = _bundle_names_apple_embedded(platform, env)
    app_dir = env.Dir("#bin/" + platform + "_xcode").abspath
    if os.path.exists(app_dir):
        shutil.rmtree(app_dir)
    shutil.copytree(env.Dir("#dist/apple_embedded_xcode").abspath, app_dir)

    frameworks = (app_dir, framework_dir, framework_dir_sim, rel_prefix, dbg_prefix)
    for module in [""] + list(env.get("MODULES_EXTERNAL", [])):
        _copy_libraries_apple_embedded(env, platform, frameworks, module)

    _remove_other_frameworks(app_dir, platform)
    if use_mkv:
        _copy_moltenvk_apple_embedded(env, app_dir)
    if env["accesskit"]:
        _copy_accesskit_apple_embedded(env, app_dir)

    extra_suffix = env.extra_suffix.replace(".simulator", "")
    zip_path = env.Dir("#bin/" + (app_prefix + extra_suffix).replace(".", "_")).abspath
    shutil.make_archive(zip_path, "zip", root_dir=app_dir)
    shutil.rmtree(app_dir)


def _swift_compiler(env):
    if "SWIFT_COMPILER" in env and env["SWIFT_COMPILER"] != "":
        return env["SWIFT_COMPILER"]
    if "osxcross" in env:
        raise Exception("Swift compiler path is not set. Please set SWIFT_COMPILER.")
    return "$APPLE_TOOLCHAIN_PATH/usr/bin/swiftc"


def _add_swift_tuning_flags(env):
    if "osxcross" in env:
        env.Append(
            SWIFTCFLAGS=[
                "-resource-dir",
                "/root/Xcode.app/Contents/Developer/Toolchains/XcodeDefault.xctoolchain/usr/lib/swift",
                "-Xfrontend",
                "-enable-cross-import-overlays",
            ]
        )
    if env["debug_symbols"]:
        env.Append(SWIFTCFLAGS=["-g"])
    levels = {"speed": "-O", "speed_trace": "-O", "size": "-Osize", "debug": "-Onone", "none": "-Onone"}
    if env["optimize"] in levels:
        env.Append(SWIFTCFLAGS=[levels[env["optimize"]]])


def _swift_builder(env, header_path):
    """A builder that compiles all Swift sources into one object and the `@objc` header."""
    from SCons.Script import Action, Builder

    def generate_swift_action(source, target, env, for_signature):
        files = '"' + '" "'.join([file.abspath for file in source]) + '"'
        command = "$SWIFTC " + files + " -o $TARGET $SWIFTCFLAGS"
        message = env.get("SWIFTCOMSTR")
        if message is not None:
            return Action(command, cmdstr=message)
        return Action(command)

    def emit(target, source, env):
        # The object moves to the build folder. The header stays beside the Swift sources, so
        # ObjC++ in that folder finds it with a quoted `#import`.
        target, source = methods.redirect_emitter(target, source, env)
        return target + [env.File(header_path)], source

    return Builder(generator=generate_swift_action, suffix=env["OBJSUFFIX"], src_suffix=".swift", emitter=emit)


# Three SConscript files call this with their own platform, SDK and sources, so it takes six.
def setup_swift_builder(env, apple_platform, sdk_path, current_path, bridging_header_filename, all_swift_files):
    """Compile the Swift sources and emit the header ObjC++ imports them through."""
    if apple_platform not in _SWIFT_TARGETS:
        raise Exception("Invalid platform argument passed to setup_swift_builder")

    module_name = "orblit_swift_module"
    # `<module>-Swift.h` with `.gen.h`, so `*.gen.*` in `.gitignore` covers it.
    header_path = current_path + "/" + module_name + "-Swift.gen.h"
    env["SWIFTC"] = _swift_compiler(env)
    # The interop header is only written in whole module mode.
    env["SWIFTCFLAGS"] = [
        "-wmo",
        "-warnings-as-errors",
        "-cxx-interoperability-mode=default",
        "-emit-object",
        "-emit-objc-header-path",
        header_path,
        "-target",
        env["arch"] + "-apple-" + _SWIFT_TARGETS[apple_platform],
        "-sdk",
        sdk_path,
        "-import-objc-header",
        current_path + "/" + bridging_header_filename,
        "-swift-version",
        "6",
        "-parse-as-library",
        "-module-name",
        module_name,
        "-I./",  # Lets bridging headers include from anywhere in the tree.
        "-I./engine",  # C++ sources include from here, for example "backends/apple_embedded/...".
    ]
    _add_swift_tuning_flags(env)

    env.Append(BUILDERS={"SwiftModule": _swift_builder(env, header_path)})
    sources = [env.File(current_path + "/" + file) for file in all_swift_files]
    swift_module, objc_header = env.SwiftModule(current_path + "/" + module_name, sources)
    # ObjC++ that imports the header can then be ordered after its generation.
    env["SWIFT_OBJC_HEADER_TARGET"] = objc_header
    return [swift_module]
