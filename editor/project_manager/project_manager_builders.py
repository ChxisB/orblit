"""Functions used to generate source files during build time"""

from pathlib import Path

import methods


def make_launcher_art(target, source, env):
    buffer = methods.get_buffer(str(source[0]))
    with methods.generated_wrapper(str(target[0])) as file:
        file.write(f"""\
inline constexpr const unsigned char launcher_art_jpg[] = {{
	{methods.format_buffer(buffer, 1)}
}};
""")


def make_kit_art(target, source, env):
    kits = [(Path(str(node)).stem, methods.get_buffer(str(node))) for node in sorted(source, key=str)]
    arrays = ""
    rows = ""
    for repo, buffer in kits:
        name = f"kit_art_{repo.replace('-', '_')}_jpg"
        arrays += f"inline constexpr const unsigned char {name}[] = {{\n\t{methods.format_buffer(buffer, 1)}\n}};\n\n"
        rows += f'\t{{ "{repo}", {name}, sizeof({name}) }},\n'
    with methods.generated_wrapper(str(target[0])) as file:
        file.write(f"""\
struct KitArt {{
	const char *repo;
	const unsigned char *bytes;
	size_t size;
}};

{arrays}inline constexpr KitArt kit_art[] = {{
{rows}}};
""")
