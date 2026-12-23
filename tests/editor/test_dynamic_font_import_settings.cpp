/**************************************************************************/
/*  test_dynamic_font_import_settings.cpp                                 */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_dynamic_font_import_settings)

#ifdef TOOLS_ENABLED

#include "editor/import/dynamic_font_import_settings.h"
#include "systems/text/text_system.h"

namespace TestDynamicFontImportSettings {

TEST_CASE("[Editor] Comparing font configurations leaves both unchanged") {
	Ref<DynamicFontImportSettingsData> plain;
	plain.instantiate();
	Ref<DynamicFontImportSettingsData> sized;
	sized.instantiate();
	sized->set("size", 20);

	CHECK_FALSE(sized->has_same_settings(**plain));
	CHECK_FALSE(plain->has_same_settings(**sized));

	// The comparison once stored an empty size, which was then saved as size 0.
	const Dictionary saved = plain->to_preload_config("Plain");
	CHECK(Vector2i(saved["size"]) == Vector2i(16, 0));
	CHECK(saved.size() == 4);

	plain->set("size", 20);
	CHECK(plain->has_same_settings(**sized));
}

TEST_CASE("[Editor] A font configuration saves its two sizes as one vector") {
	Ref<DynamicFontImportSettingsData> data;
	data.instantiate();
	data->set("size", 24);
	data->set("outline_size", 2);
	data->set("variation_embolden", 0.5);

	const Dictionary saved = data->to_preload_config("Title");
	CHECK(String(saved["name"]) == "Title");
	CHECK(Vector2i(saved["size"]) == Vector2i(24, 2));
	CHECK_FALSE(saved.has("outline_size"));
	CHECK(double(saved["variation_embolden"]) == 0.5);
}

TEST_CASE("[Editor] Pixel font outlines have only straight, axis aligned edges") {
	const real_t on = TextSystem::CONTOUR_CURVE_TAG_ON;
	const PackedInt32Array one_contour = { 3 };

	const PackedVector3Array square = { Vector3(0, 0, on), Vector3(1, 0, on), Vector3(1, 1, on), Vector3(0, 1, on) };
	CHECK(DynamicFontImportSettingsDialog::is_pixel_outline(square, one_contour));

	const PackedVector3Array slanted = { Vector3(0, 0, on), Vector3(1, 0, on), Vector3(2, 1, on), Vector3(0, 1, on) };
	CHECK_FALSE(DynamicFontImportSettingsDialog::is_pixel_outline(slanted, one_contour));

	PackedVector3Array curved = square;
	curved.write[2].z = TextSystem::CONTOUR_CURVE_TAG_OFF_CONIC;
	CHECK_FALSE(DynamicFontImportSettingsDialog::is_pixel_outline(curved, one_contour));

	CHECK(DynamicFontImportSettingsDialog::is_pixel_outline(PackedVector3Array(), PackedInt32Array()));
}

} // namespace TestDynamicFontImportSettings

#endif // TOOLS_ENABLED
