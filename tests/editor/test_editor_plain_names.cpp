/**************************************************************************/
/*  test_editor_plain_names.cpp                                           */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_editor_plain_names)

#ifdef TOOLS_ENABLED

#include "core/containers/hash_set.h"
#include "core/object/class_registry.h"
#include "editor/inspector/editor_plain_names.h"
#include "editor/inspector/editor_property_name_processor.h"

namespace TestEditorPlainNames {

static bool has_setting(const StringName &in_class, const String &in_property) {
	List<PropertyInfo> properties;
	ClassRegistry::get_property_list(in_class, &properties, true);
	for (const PropertyInfo &property : properties) {
		if (property.name == in_property && (property.usage & PROPERTY_USAGE_EDITOR)) {
			return true;
		}
	}
	return false;
}

static bool has_group(const StringName &in_class, const String &in_group) {
	List<PropertyInfo> properties;
	ClassRegistry::get_property_list(in_class, &properties, true);
	for (const PropertyInfo &property : properties) {
		if ((property.usage & (PROPERTY_USAGE_GROUP | PROPERTY_USAGE_SUBGROUP)) && property.name == in_group) {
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

TEST_CASE("[Editor] The settings of things read in plain words") {
	CHECK(EditorPlainNames::get_property_name("Timer", "one_shot") == "Runs Once");
	CHECK(EditorPlainNames::get_property_name("Light3D", "light_energy") == "Brightness");
	CHECK(EditorPlainNames::get_property_name("RigidBody3D", "continuous_cd") == "Catch Fast Hits");
	CHECK(EditorPlainNames::get_property_name("Control", "mouse_filter") == "Clicks");
	CHECK(EditorPlainNames::get_group_name("GeometryInstance3D", "Global Illumination") == "Bounced Light");
	CHECK(EditorPlainNames::get_group_name("RigidBody2D", "Linear") == "Moving");
	CHECK(EditorPlainNames::get_group_name("Light3D", "Shadow").is_empty());
}

TEST_CASE("[Editor] Material and sky settings read in plain words") {
	CHECK(EditorPlainNames::get_group_name("BaseMaterial3D", "Albedo") == "Color");
	CHECK(EditorPlainNames::get_group_name("BaseMaterial3D", "ORM") == "Occlusion, Roughness, Metal");
	CHECK(EditorPlainNames::get_group_name("Environment", "SSAO") == "Crease Shadows");
	CHECK(EditorPlainNames::get_property_name("BaseMaterial3D", "cull_mode") == "Visible Sides");
	CHECK(EditorPlainNames::get_property_name("Environment", "glow_hdr_threshold") == "Glow Brighter Than");
	CHECK(EditorPlainNames::get_property_name("ProceduralSkyMaterial", "sun_angle_max") == "Sun Size");
}

TEST_CASE("[Editor] Settings paths say 3D and 2D") {
	EditorPropertyNameProcessor *names = heap_new(EditorPropertyNameProcessor);
	const EditorPropertyNameProcessor::Style shown = EditorPropertyNameProcessor::STYLE_CAPITALIZED;
	CHECK(names->process_name("spatial", shown, "editors/spatial/freelook") == "3D");
	CHECK(names->process_name("planar", shown, "rendering/planar/snap") == "2D");
	CHECK(names->process_name("spatial_render", shown) == "3D Render");
	CHECK(names->process_name("msaa_spatial", shown) == "MSAA 3D");
	CHECK(names->process_name("spatial", EditorPropertyNameProcessor::STYLE_RAW) == "spatial");
	// A whole part is renamed, never a word inside one.
	CHECK(names->process_name("spatial_entity", shown) == "Spatial Entity");
	// A script variable can be called either. It keeps its own name.
	CHECK(names->process_name("planar", shown, "planar") == "Planar");
	CHECK(names->process_name("spatial", shown) == "Spatial");
	heap_delete(names);
}

TEST_CASE("[Editor] Every plain heading is for a group the engine has") {
	CHECK(EditorPlainNames::get_group_rows().size() > 0);
	for (const EditorPlainNames::GroupRow &row : EditorPlainNames::get_group_rows()) {
		INFO(row.class_name, ".", row.group);
		CHECK(has_group(row.class_name, row.group));
	}
}

// Where the Inspector puts a setting and what it writes beside it.
class Headings final {
	String group;
	String group_prefix;
	String subgroup;
	String subgroup_prefix;

public:
	void enter(const PropertyInfo &in_heading) {
		const bool is_subgroup = in_heading.usage & PROPERTY_USAGE_SUBGROUP;
		(is_subgroup ? subgroup : group) = in_heading.name;
		(is_subgroup ? subgroup_prefix : group_prefix) = in_heading.hint_string.get_slicec(',', 0);
		if (!is_subgroup) {
			subgroup = String();
			subgroup_prefix = String();
		}
	}

	String describe(const StringName &in_class, const String &in_property) const {
		const String &prefix = subgroup.is_empty() ? group_prefix : subgroup_prefix;
		String path = in_property;
		String heading = subgroup.is_empty() ? group : group + " > " + subgroup;
		if (!prefix.is_empty() && !path.begins_with(prefix) && !prefix.begins_with(path)) {
			heading = String();
		}
		path = path.trim_prefix(prefix);
		const String plain = EditorPlainNames::get_property_name(in_class, in_property);
		const String folder = path.contains_char('/') ? path.get_base_dir() : String();
		return heading + " / " + folder + " / " + (plain.is_empty() ? path.get_file().capitalize() : plain);
	}
};

static void check_no_name_repeats(const StringName &in_class) {
	List<PropertyInfo> properties;
	ClassRegistry::get_property_list(in_class, &properties, true);
	Headings headings;
	HashSet<String> seen;
	for (const PropertyInfo &property : properties) {
		if (property.usage & (PROPERTY_USAGE_GROUP | PROPERTY_USAGE_SUBGROUP)) {
			headings.enter(property);
		} else if (property.usage & PROPERTY_USAGE_EDITOR) {
			const String shown = headings.describe(in_class, property.name);
			INFO(String(in_class), ": ", shown);
			CHECK_FALSE(seen.has(shown));
			seen.insert(shown);
		}
	}
}

TEST_CASE("[Editor] No two settings under one heading read the same") {
	HashSet<StringName> classes;
	for (const EditorPlainNames::PropertyRow &row : EditorPlainNames::get_property_rows()) {
		classes.insert(row.class_name);
	}
	for (const StringName &class_name : classes) {
		check_no_name_repeats(class_name);
	}
}

} // namespace TestEditorPlainNames

#endif // TOOLS_ENABLED
