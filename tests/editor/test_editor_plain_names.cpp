/**************************************************************************/
/*  test_editor_plain_names.cpp                                           */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_editor_plain_names)

#ifdef TOOLS_ENABLED

#include "core/object/class_registry.h"
#include "editor/inspector/editor_plain_names.h"

namespace TestEditorPlainNames {

static bool has_setting(const StringName &in_class, const String &in_property) {
	List<PropertyInfo> properties;
	ClassRegistry::get_property_list(in_class, &properties, true);
	for (const PropertyInfo &property : properties) {
		if (property.name == in_property) {
			return true;
		}
	}
	return false;
}

static bool picks_layers(PropertyHint in_hint) {
	const bool numbered = in_hint >= PROPERTY_HINT_LAYERS_2D_RENDER && in_hint <= PROPERTY_HINT_LAYERS_3D_NAVIGATION;
	return numbered || in_hint == PROPERTY_HINT_LAYERS_AVOIDANCE;
}

static void check_layer_settings_named(const StringName &in_class) {
	List<PropertyInfo> properties;
	ClassRegistry::get_property_list(in_class, &properties, true);
	for (const PropertyInfo &property : properties) {
		if (picks_layers(property.hint)) {
			INFO(String(in_class), ".", property.name);
			CHECK_FALSE(EditorPlainNames::get_property_name(in_class, property.name).is_empty());
		}
	}
}

TEST_CASE("[Editor] Every setting that picks numbered layers has a plain name") {
	LocalVector<StringName> classes;
	ClassRegistry::get_class_list(classes);
	for (const StringName &class_name : classes) {
		check_layer_settings_named(class_name);
	}
}

TEST_CASE("[Editor] The layer settings read in plain words") {
	CHECK(EditorPlainNames::get_property_name("VisualInstance3D", "layers") == "Visibility Layers");
	CHECK(EditorPlainNames::get_property_name("Camera3D", "cull_mask") == "Sees");
	CHECK(EditorPlainNames::get_property_name("Light3D", "light_cull_mask") == "Lights Up");
	CHECK(EditorPlainNames::get_property_name("CollisionObject3D", "collision_layer") == "Is On");
	CHECK(EditorPlainNames::get_property_name("CollisionObject3D", "collision_mask") == "Collides With");
	CHECK(EditorPlainNames::get_property_name("CollisionObject2D", "collision_mask") == "Collides With");
	CHECK(EditorPlainNames::get_property_name("Camera3D", "keep_aspect").is_empty());
	CHECK(EditorPlainNames::get_property_note("Camera3D", "keep_aspect").is_empty());
}

TEST_CASE("[Editor] Every plain name is for a setting the engine has") {
	CHECK(EditorPlainNames::get_property_rows().size() > 0);
	for (const EditorPlainNames::PropertyRow &row : EditorPlainNames::get_property_rows()) {
		INFO(row.class_name, ".", row.property);
		CHECK(has_setting(row.class_name, row.property));
	}
}

} // namespace TestEditorPlainNames

#endif // TOOLS_ENABLED
