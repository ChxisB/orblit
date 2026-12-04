"""Writes the unity build sources: files that `#include` a whole folder of `.cpp` files each."""

import glob
import math
import os
from pathlib import Path

from methods import print_error

base_folder_path = str(Path(__file__).parent) + "/"
_scu_folders = set[str]()
_max_includes_per_scu = 1024


def _find_sources(folder, sub_folders, extension):
    """`(file stem, #include line)` of each hand written source in `folder` and `sub_folders`."""
    found = []
    for sub_folder in ["", *sub_folders]:
        path = f"{base_folder_path}{folder}/{sub_folder}"
        if not os.path.isdir(path):
            print_error(f'SCU: "{path}" not found.')
            continue
        prefix = f"{folder}/{sub_folder}/" if sub_folder else f"{folder}/"
        for name in glob.glob("*." + extension, root_dir=path):
            if not name.endswith(".gen.cpp"):
                found.append((Path(name).stem, f'#include "{prefix}{name}"'))
    return found


def _split(lines, limit):
    """`lines` in as few equal runs of `limit` or less as hold them. Always at least one run."""
    count = max(math.ceil(len(lines) / limit), 1)
    size = max(math.ceil(len(lines) / count), 1)
    runs = [lines[index * size : (index + 1) * size] for index in range(count - 1)]
    return runs + [lines[(count - 1) * size :]]


def _numbered(prefix, index, extension):
    number = f"_{index}" if index else ""
    return Path(f"{prefix}{number}.gen.{extension}")


def _write_units(output_folder, units, extension):
    """Write each unit of `{path: text}` and delete the other units of the folder."""
    for path, text in units.items():
        # An unchanged file keeps its time stamp.
        if not path.exists() or path.read_text(encoding="utf-8") != text:
            path.write_text(text, encoding="utf-8")

    # A unit left over from an earlier run would be compiled again.
    for path in glob.glob(f"{output_folder}/*.{extension}"):
        if Path(path) not in units:
            os.remove(path)


def process_folder(folders, sought_exceptions=(), includes_per_scu=0, extension="cpp"):
    """Merge the sources of one section into the units in `<first folder>/.scu`.

    `folders` is the section's folder, which names the units, then any sub folders to add.
    A file stem in `sought_exceptions` gets a unit of its own, for a source whose names
    clash with another's. `includes_per_scu` lowers the number of files in a unit, which
    trades build time for less memory in each compiler process.
    """
    main_folder = folders[0]
    # `add_source_files` builds a folder from its units when the folder is listed here.
    _scu_folders.add(main_folder)

    found = _find_sources(main_folder, folders[1:], extension)
    shared = sorted(line for stem, line in found if stem not in sought_exceptions)
    alone = [line for stem, line in found if stem in sought_exceptions]

    output_folder = os.path.abspath(f"{base_folder_path}{main_folder}/.scu")
    Path(output_folder).mkdir(exist_ok=True)
    prefix = f"{output_folder}/scu_{main_folder.replace('/', '_')}"

    units = {}
    limit = min(includes_per_scu or _max_includes_per_scu, _max_includes_per_scu)
    for index, run in enumerate(_split(shared, limit)):
        units[_numbered(prefix, index, extension)] = "".join(line + "\n" for line in run)
    for index, line in enumerate(alone):
        units[_numbered(prefix + "_exception", index, extension)] = line + "\n"
    _write_units(output_folder, units, extension)


def _process_all():
    process_folder(["core"])
    process_folder(["core/config"])
    process_folder(["core/crypto"])
    process_folder(["core/debugger"])
    process_folder(["core/error"])
    process_folder(["core/native_extension"])
    process_folder(["core/input"])
    process_folder(["core/io"])
    process_folder(["core/math"])
    process_folder(["core/object"])
    process_folder(["core/os"])
    process_folder(["core/profiling"])
    process_folder(["core/string"])
    process_folder(["core/containers"])
    process_folder(["core/variant"], ["variant_utility"])

    process_folder(["backends/unix"])
    process_folder(["backends/png"])

    process_folder(["backends/opengl"])
    process_folder(["backends/opengl/effects"])
    process_folder(["backends/opengl/storage"])

    process_folder(["backends/vulkan"])

    process_folder(["editor"], [], 32)
    process_folder(["editor/animation"])
    process_folder(["editor/audio"])
    process_folder(["editor/debugger"])
    process_folder(["editor/debugger/debug_adapter"])
    process_folder(["editor/doc"])
    process_folder(["editor/docks"], ["file_system_dock"])
    process_folder(["editor/export"])
    process_folder(["editor/export/shader_baker"])
    process_folder(["editor/file_system"])
    process_folder(["editor/widgets"])
    process_folder(["editor/import"])
    process_folder(["editor/import/spatial"])
    process_folder(["editor/inspector"], ["editor_resource_preview"])
    process_folder(["editor/plugins"])
    process_folder(["editor/project_manager"])
    process_folder(["editor/project_upgrade"])
    process_folder(["editor/run"])
    process_folder(["editor/scene"])
    process_folder(["editor/scene/planar"])
    process_folder(["editor/scene/planar/physics"])
    process_folder(["editor/scene/spatial"])
    process_folder(["editor/scene/spatial/gizmos"])
    process_folder(["editor/scene/ui"])
    process_folder(["editor/scene/texture"])
    process_folder(["editor/script"])
    process_folder(["editor/settings"])
    process_folder(["editor/shader"])
    process_folder(["editor/themes"])
    process_folder(["editor/translations"])
    process_folder(["editor/version_control"])

    process_folder(["platform/android/export"])
    process_folder(["platform/ios/export"])
    process_folder(["platform/linuxbsd/export"])
    process_folder(["platform/macos/export"])
    process_folder(["platform/web/export"])
    process_folder(["platform/windows/export"])

    process_folder(["modules/world/csg"])
    process_folder(["modules/texture_compression/betsy"])
    process_folder(["modules/model_formats/gltf"])
    process_folder(["modules/model_formats/gltf/structures"])
    process_folder(["modules/model_formats/gltf/editor"])
    process_folder(["modules/model_formats/gltf/extensions"])
    process_folder(["modules/model_formats/gltf/extensions/physics"])
    process_folder(["modules/physics/physics_planar"])
    process_folder(["modules/physics/physics_spatial"])
    process_folder(["modules/physics/physics_spatial/joints"])
    process_folder(["modules/world/gridmap"])
    process_folder(["modules/interactive_music"])
    process_folder(["modules/physics/jolt_physics"])
    process_folder(["modules/physics/jolt_physics/joints"])
    process_folder(["modules/physics/jolt_physics/objects"])
    process_folder(["modules/physics/jolt_physics/shapes"])
    process_folder(["modules/physics/jolt_physics/spaces"])
    process_folder(["modules/rendering/lightmapper_rendering_device"])
    process_folder(["modules/networking/mbedtls"])
    process_folder(["modules/scripting/csharp"])
    process_folder(["modules/networking/multiplayer"])
    process_folder(["modules/networking/multiplayer/editor"])
    process_folder(["modules/navigation/navigation_spatial"])
    process_folder(["modules/navigation/navigation_spatial/spatial"])
    process_folder(["modules/navigation/navigation_spatial/editor"])
    process_folder(["modules/navigation/navigation_planar"])
    process_folder(["modules/navigation/navigation_planar/planar"])
    process_folder(["modules/navigation/navigation_planar/editor"])
    process_folder(["modules/scripting/object_registry_profiler/editor"])
    process_folder(["modules/scripting/object_registry_profiler/editor/data_viewers"])
    process_folder(["modules/xr/openxr"], ["openxr_register"])
    process_folder(["modules/xr/openxr/action_map"])
    process_folder(["modules/xr/openxr/editor"])
    process_folder(
        ["modules/xr/openxr/extensions"],
        ["openxr_fb_update_swapchain_extension", "openxr_fb_foveation_extension"],
    )
    process_folder(["modules/xr/openxr/extensions/spatial_entities"])
    process_folder(["modules/xr/openxr/scene"])
    process_folder(["modules/world/tilemap"])
    process_folder(["modules/networking/webrtc"])
    process_folder(["modules/networking/websocket"])
    process_folder(["modules/xr/webxr"])

    process_folder(["scene/planar"])
    process_folder(["scene/planar/physics"])
    process_folder(["scene/planar/physics/joints"])
    process_folder(["scene/spatial"])
    process_folder(["scene/spatial/physics"])
    process_folder(["scene/spatial/physics/joints"])
    process_folder(["scene/spatial/xr"])
    process_folder(["scene/animation"])
    process_folder(["scene/debugger"])
    process_folder(["scene/ui"])
    process_folder(["scene/stage"])
    process_folder(["scene/resources"])
    process_folder(["scene/resources/planar"])
    process_folder(["scene/resources/planar/skeleton"])
    process_folder(["scene/resources/spatial"])
    process_folder(["scene/theme"])

    process_folder(["systems"])
    process_folder(["systems/audio"])
    process_folder(["systems/audio/effects"])
    process_folder(["systems/display"])
    process_folder(["systems/movie_writer"])
    process_folder(["systems/navigation_planar"])
    process_folder(["systems/navigation_spatial"])
    process_folder(["systems/rendering"])
    process_folder(["systems/rendering/dummy/storage"])
    process_folder(["systems/rendering/storage"])
    process_folder(["systems/rendering/renderer_rendering_device"])
    process_folder(["systems/rendering/renderer_rendering_device/effects"])
    process_folder(["systems/rendering/renderer_rendering_device/environment"])
    process_folder(["systems/rendering/renderer_rendering_device/storage_rendering_device"])
    process_folder(["systems/rendering/renderer_rendering_device/forward_clustered"])
    process_folder(["systems/rendering/renderer_rendering_device/forward_mobile"])
    process_folder(["systems/xr"])

    # Every tests folder joins one section, so the tests build in as few units as the limit allows.
    process_folder(
        [
            "tests",
            "/core",
            "/core/config",
            "/core/crypto",
            "/core/input",
            "/core/io",
            "/core/math",
            "/core/object",
            "/core/os",
            "/core/string",
            "/core/containers",
            "/core/threads",
            "/core/variant",
            "/editor",
            "/platform",
            "/scale",
            "/scene",
            "/startup",
            "/systems",
            "/systems/rendering",
        ],
        ["test_macros", "test_main"],
    )


def generate_scu_files(max_includes_per_scu):
    """Write every unit. Returns the folders that are built from them."""
    global _max_includes_per_scu
    _max_includes_per_scu = max_includes_per_scu

    print(f"SCU: Generating build files... (max includes per SCU: {_max_includes_per_scu})")

    if not all(os.path.isdir(base_folder_path + folder) for folder in ["core", "platform", "scene"]):
        raise RuntimeError("unity_build.py must be run from the orblit folder.")

    _process_all()
    return _scu_folders
