"""Functions used to generate source files during build time"""

import os
import re

import methods

LUCIDE_SIZE_ATTRS = 'width="24" height="24"'


def _read_text(path):
    with open(path, encoding="utf-8", newline="\n") as file:
        return file.read()


def _lucide_svg(path, tint):
    # Lucide files draw on a 24 pixel grid with currentColor. The editor's own icons are 16 pixels
    # and carry a fixed colour that the theme maps, so the file is resized and given its tint here.
    text = re.sub(r"\s+", " ", re.sub(r"<!--.*?-->", "", _read_text(path), flags=re.S)).strip()
    if LUCIDE_SIZE_ATTRS not in text:
        raise ValueError(f"{path} does not have a 24 pixel size.")
    return text.replace("currentColor", tint).replace(LUCIDE_SIZE_ATTRS, 'width="16" height="16"', 1)


def _lucide_icons(map_path):
    lucide_dir = os.path.join(os.path.dirname(map_path), "lucide")
    icons = {}
    for line in _read_text(map_path).splitlines():
        if line and not line.startswith("#"):
            name, lucide, tint = line.split()
            icons[name] = _lucide_svg(os.path.join(lucide_dir, f"{lucide}.svg"), tint)
    return icons


# See also `scene/theme/icons/default_theme_icons_builders.py`.
def make_editor_icons_action(target, source, env):
    paths = [str(path) for path in source]
    map_path = next(path for path in paths if path.endswith(".txt"))

    icons = {os.path.splitext(os.path.basename(path))[0]: _read_text(path) for path in paths if path != map_path}
    for name, svg in _lucide_icons(map_path).items():
        if name in icons:
            raise ValueError(f"{name} is both a drawn icon and a Lucide icon.")
        icons[name] = svg

    icons_names = []
    icons_raw = []
    icons_med = []
    icons_big = []

    for idx, name in enumerate(sorted(icons)):
        icons_raw.append(methods.to_raw_cstring(icons[name]))
        icons_names.append(f'"{name}"')

        if name.endswith("MediumThumb"):
            icons_med.append(str(idx))
        elif name.endswith(("BigThumb", "OrblitFile")):
            icons_big.append(str(idx))

    icons_names_str = ",\n\t".join(icons_names)
    icons_raw_str = ",\n\t".join(icons_raw)

    with methods.generated_wrapper(str(target[0])) as file:
        file.write(f"""\
inline constexpr int editor_icons_count = {len(icons_names)};
inline constexpr const char *editor_icons_sources[] = {{
	{icons_raw_str}
}};

inline constexpr const char *editor_icons_names[] = {{
	{icons_names_str}
}};

inline constexpr int editor_md_thumbs_count = {len(icons_med)};
inline constexpr int editor_md_thumbs_indices[] = {{ {", ".join(icons_med)} }};

inline constexpr int editor_bg_thumbs_count = {len(icons_big)};
inline constexpr int editor_bg_thumbs_indices[] = {{ {", ".join(icons_big)} }};
""")
