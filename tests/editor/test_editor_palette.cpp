/**************************************************************************/
/*  test_editor_palette.cpp                                               */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_editor_palette)

#ifdef TOOLS_ENABLED

#include "editor/themes/editor_palette.h"

namespace TestEditorPalette {

TEST_CASE("[Editor][EditorPalette] The four palettes are found by name") {
	for (const char *name : { "Ember", "Graphite", "Orchid", "Tide" }) {
		const EditorPalette *palette = EditorPalette::find(name);
		REQUIRE(palette != nullptr);
		CHECK(palette->name == name);
	}
}

TEST_CASE("[Editor][EditorPalette] Ember is orange on warm black") {
	const EditorPalette *palette = EditorPalette::find("Ember");
	REQUIRE(palette != nullptr);
	CHECK(palette->accent == Color::hex(0xFF7A00FF));
	CHECK(palette->window == Color::hex(0x0C0908FF));
	CHECK(palette->panel == Color::hex(0x17120FFF));
}

TEST_CASE("[Editor][EditorPalette] A name that is not a palette gives none") {
	CHECK(EditorPalette::find("Default") == nullptr);
	CHECK(EditorPalette::find("ember") == nullptr);
	CHECK(EditorPalette::find("") == nullptr);
}

TEST_CASE("[Editor][EditorPalette] Every surface is lighter than the one below it") {
	for (const char *name : { "Ember", "Graphite", "Orchid", "Tide" }) {
		const EditorPalette *palette = EditorPalette::find(name);
		REQUIRE(palette != nullptr);
		CHECK(palette->window.get_luminance() < palette->field.get_luminance());
		CHECK(palette->field.get_luminance() < palette->panel.get_luminance());
		CHECK(palette->panel.get_luminance() < palette->raised.get_luminance());
		CHECK(palette->raised.get_luminance() < palette->lifted.get_luminance());
	}
}

} // namespace TestEditorPalette

#endif // TOOLS_ENABLED
