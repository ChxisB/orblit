"""Functions used to generate source files during build time"""

import methods


def make_launcher_art(target, source, env):
    buffer = methods.get_buffer(str(source[0]))
    with methods.generated_wrapper(str(target[0])) as file:
        file.write(f"""\
inline constexpr const unsigned char launcher_art_jpg[] = {{
	{methods.format_buffer(buffer, 1)}
}};
""")
