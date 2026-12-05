/**************************************************************************/
/*  test_editor_icons.cpp                                                 */
/**************************************************************************/

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_editor_icons)

#ifdef TOOLS_ENABLED

#include "core/io/image.h"
#include "editor/themes/editor_icons.gen.h"

#include "modules/image_formats/svg/image_loader_svg.h"

namespace TestEditorIcons {

static bool has_visible_pixel(const Ref<Image> &in_image_arg) {
	for (int y = 0; y < in_image_arg->get_height(); y++) {
		for (int x = 0; x < in_image_arg->get_width(); x++) {
			if (in_image_arg->get_pixel(x, y).a > 0.0f) {
				return true;
			}
		}
	}
	return false;
}

TEST_CASE("[Editor][Icons] Every icon renders something") {
	for (int i = 0; i < editor_icons_count; i++) {
		Ref<Image> image;
		image.instantiate();
		const Error err = ImageLoaderSVG::create_image_from_string(image, editor_icons_sources[i], 1.0f, false, HashMap<Color, Color>());
		INFO(editor_icons_names[i]);
		CHECK(err == OK);
		CHECK(has_visible_pixel(image));
	}
}

TEST_CASE("[Editor][Icons] A Lucide icon is 16 pixels and keeps no currentColor") {
	int lucide_count = 0;
	for (int i = 0; i < editor_icons_count; i++) {
		const String source = editor_icons_sources[i];
		if (!source.contains("lucide-")) {
			continue;
		}
		lucide_count++;
		Ref<Image> image;
		image.instantiate();
		ImageLoaderSVG::create_image_from_string(image, source, 1.0f, false, HashMap<Color, Color>());
		INFO(editor_icons_names[i]);
		CHECK(image->get_width() == 16);
		CHECK(image->get_height() == 16);
		CHECK_FALSE(source.contains("currentColor"));
	}
	CHECK(lucide_count > 900);
}

} // namespace TestEditorIcons

#endif
