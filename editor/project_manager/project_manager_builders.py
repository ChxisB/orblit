"""Functions used to generate source files during build time"""

import os

import methods


def make_launcher_art(target, source, env):
    buffer = methods.get_buffer(str(source[0]))
    with methods.generated_wrapper(str(target[0])) as file:
        file.write(f"""\
inline constexpr const unsigned char launcher_art_jpg[] = {{
	{methods.format_buffer(buffer, 1)}
}};
""")


def make_demo_files(target, source, env):
    entries = []
    with methods.generated_wrapper(str(target[0])) as file:
        file.write("""\
struct DemoFile {
	const char *path;
	const unsigned char *packed;
	int packed_size;
	int size;
};

""")
        for index, node in enumerate(source):
            buffer = methods.get_buffer(str(node))
            packed = methods.compress_buffer(buffer)
            path = os.path.relpath(node.abspath, env.Dir("#demos").abspath).replace("\\", "/")
            file.write(f"""\
inline constexpr const unsigned char demo_file_{index}[] = {{
	{methods.format_buffer(packed, 1)}
}};
""")
            entries.append(f'\t{{ "{path}", demo_file_{index}, {len(packed)}, {len(buffer)} }},')
        file.write("\ninline constexpr DemoFile demo_files[] = {\n" + "\n".join(entries) + "\n};\n")
