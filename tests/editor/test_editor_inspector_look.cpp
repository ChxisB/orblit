/**************************************************************************/
/*  test_editor_inspector_look.cpp                                        */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_editor_inspector_look)

#ifdef TOOLS_ENABLED

#include "core/config/project_settings.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "editor/file_system/editor_paths.h"
#include "editor/inspector/editor_inspector.h"
#include "editor/inspector/editor_properties.h"
#include "editor/inspector/editor_property_name_processor.h"
#include "editor/settings/editor_settings.h"
#include "editor/widgets/editor_color_capsule.h"
#include "editor/widgets/editor_spin_slider.h"
#include "scene/resources/camera_attributes.h"
#include "scene/resources/environment.h"
#include "scene/resources/physics_material.h"
#include "scene/resources/spatial/box_shape_spatial.h"
#include "scene/resources/style_box_flat.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "scene/ui/check_button.h"
#include "scene/ui/flow_container.h"
#include "scene/ui/label.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/panel_container.h"
#include "tests/click_helpers.h"

namespace TestEditorInspectorLook {

// The editor keeps one of these to spell class and property names.
struct Names {
	EditorPropertyNameProcessor *processor = heap_new(EditorPropertyNameProcessor);
	~Names() { heap_delete(processor); }
};

// An inspector with the editor's own rows, showing one object.
class Inspected {
	const Names names;
	Ref<EditorInspectorDefaultPlugin> rows;

public:
	EditorInspector *inspector = nullptr;

	explicit Inspected(Object *in_object) {
		rows.instantiate();
		EditorInspector::add_inspector_plugin(rows);
		inspector = EditorInspector::create_default_inspector();
		// The class reference is not loaded in a test run.
		inspector->set_use_doc_hints(false);
		// The script row needs the running editor.
		inspector->set_hide_script(true);
		inspector->set_size(Size2(360, 800));
		Stage::get_singleton()->get_root()->add_child(inspector);
		inspector->edit(in_object);
		MessageQueue::get_singleton()->flush();
	}

	~Inspected() {
		inspector->edit(nullptr);
		heap_delete(inspector);
		EditorInspector::remove_inspector_plugin(rows);
	}

	EditorInspectorCategory *card(const String &in_title) const {
		return TestClicks::find_where<EditorInspectorCategory>(inspector, [&in_title](const EditorInspectorCategory *in_category) { return in_category->get_title() == in_title; });
	}

	EditorProperty *row(const String &in_property) const {
		return TestClicks::find_where<EditorProperty>(inspector, [&in_property](const EditorProperty *in_row) { return String(in_row->get_edited_property()) == in_property; });
	}

	bool has_row(const String &in_property) const {
		return row(in_property) != nullptr;
	}
};

static void press_action(Control *in_control, const StringName &in_action) {
	Ref<InputEventAction> action;
	action.instantiate();
	action->set_action(in_action);
	action->set_pressed(true);
	in_control->gui_input(action);
}

TEST_CASE("[Editor] A class card is titled in plain words") {
	const Names names;
	CHECK(EditorInspectorCategory::get_plain_name("OmniLight3D") == "Lamp");
	CHECK(EditorInspectorCategory::get_plain_name("VisualInstance3D") == "Appearance");
	CHECK(EditorInspectorCategory::get_plain_name("Entity3D") == "Position and visibility");
	CHECK(EditorInspectorCategory::get_plain_name("PhysicsMaterial") == "Physics material");
	CHECK(EditorInspectorCategory::get_plain_name("CSGBox3D") == "Block-out box");
	CHECK(EditorInspectorCategory::get_plain_name("GPUParticlesAttractor3D") == "GPU particles attractor");
}

TEST_CASE("[Editor] Each class has its own card with a plain title and the class name") {
	Ref<PhysicsMaterial> material;
	material.instantiate();
	const Inspected shown(material.ptr());

	EditorInspectorCategory *card = shown.card("Physics material");
	REQUIRE(card != nullptr);
	CHECK(card->get_class_text() == "PhysicsMaterial");
	CHECK(Object::cast_to<PanelContainer>(card->get_parent()->get_parent()) != nullptr);
}

TEST_CASE("[Editor] A class card counts the settings changed from their defaults") {
	Ref<PhysicsMaterial> material;
	material.instantiate();
	material->set_bounce(0.5);
	const Inspected shown(material.ptr());

	EditorInspectorCategory *card = shown.card("Physics material");
	REQUIRE(card != nullptr);
	CHECK(card->get_changed_count() == 1);

	material->set_friction(0.25);
	CHECK(card->get_changed_count() == 2);
}

TEST_CASE("[Editor] The Changed filter leaves only the settings that were changed") {
	Ref<PhysicsMaterial> material;
	material.instantiate();
	material->set_bounce(0.5);
	const Inspected shown(material.ptr());
	REQUIRE(shown.has_row("friction"));

	shown.inspector->set_show_only_changed(true);
	CHECK(shown.has_row("bounce"));
	CHECK_FALSE(shown.has_row("friction"));
	CHECK(shown.card("Resource") == nullptr);

	shown.inspector->set_show_only_changed(false);
	CHECK(shown.has_row("friction"));
}

TEST_CASE("[Editor] A folded card hides its rows and keeps its title") {
	Ref<PhysicsMaterial> material;
	material.instantiate();
	const Inspected shown(material.ptr());

	EditorInspectorCategory *card = shown.card("Physics material");
	REQUIRE(card != nullptr);
	Control *rows = Object::cast_to<Control>(card->get_parent()->get_child(card->get_index() + 1));
	REQUIRE(rows != nullptr);
	CHECK(rows->is_visible());

	card->set_folded(true);
	CHECK_FALSE(rows->is_visible());
	CHECK(card->is_visible());

	shown.inspector->update_tree();
	card = shown.card("Physics material");
	REQUIRE(card != nullptr);
	CHECK(card->is_folded());
	card->set_folded(false);
}

TEST_CASE("[Editor] A card head folds from the keyboard") {
	Ref<PhysicsMaterial> material;
	material.instantiate();
	const Inspected shown(material.ptr());

	EditorInspectorCategory *card = shown.card("Physics material");
	REQUIRE(card != nullptr);
	CHECK(card->get_focus_mode() == Control::FOCUS_ALL);

	press_action(card, "ui_accept");
	CHECK(card->is_folded());
	press_action(card, "ui_accept");
	CHECK_FALSE(card->is_folded());
}

TEST_CASE("[Editor] Expand All opens folded cards and Collapse All leaves them open") {
	Ref<PhysicsMaterial> material;
	material.instantiate();
	const Inspected shown(material.ptr());
	EditorInspectorCategory *card = shown.card("Physics material");
	REQUIRE(card != nullptr);

	shown.inspector->collapse_all_folding();
	CHECK_FALSE(card->is_folded());

	card->set_folded(true);
	shown.inspector->expand_all_folding();
	CHECK_FALSE(card->is_folded());
}

TEST_CASE("[Editor] Expand Non-Default opens only the cards with changes") {
	Ref<PhysicsMaterial> material;
	material.instantiate();
	const Inspected shown(material.ptr());
	EditorInspectorCategory *card = shown.card("Physics material");
	REQUIRE(card != nullptr);
	card->set_folded(true);

	shown.inspector->expand_revertable();
	CHECK(card->is_folded());

	material->set_bounce(0.5);
	shown.inspector->expand_revertable();
	CHECK_FALSE(card->is_folded());
}

// A group with an on/off switch over one setting.
class Glow final : public Object {
	ORBLIT_CLASS(Glow, Object);

	bool enabled = false;
	float amount = 1.0;

protected:
	void _get_property_list(List<PropertyInfo> *r_properties) const {
		r_properties->push_back(PropertyInfo(Variant::NIL, "Glow", PROPERTY_HINT_NONE, "glow_", PROPERTY_USAGE_GROUP));
		r_properties->push_back(PropertyInfo(Variant::BOOL, "glow_enabled", PROPERTY_HINT_GROUP_ENABLE));
		r_properties->push_back(PropertyInfo(Variant::FLOAT, "glow_amount"));
	}

	bool _set(const StringName &in_name, const Variant &in_value) {
		if (in_name == StringName("glow_enabled")) {
			enabled = in_value;
		} else if (in_name == StringName("glow_amount")) {
			amount = in_value;
		} else {
			return false;
		}
		return true;
	}

	bool _get(const StringName &in_name, Variant &r_value) const {
		if (in_name == StringName("glow_enabled")) {
			r_value = enabled;
		} else if (in_name == StringName("glow_amount")) {
			r_value = amount;
		} else {
			return false;
		}
		return true;
	}

	bool _property_can_revert(const StringName &in_name) const {
		return String(in_name).begins_with("glow_");
	}

	bool _property_get_revert(const StringName &in_name, Variant &r_value) const {
		if (in_name == StringName("glow_enabled")) {
			r_value = false;
			return true;
		}
		r_value = 1.0;
		return in_name == StringName("glow_amount");
	}
};

static const EditorInspectorSection *glow_group(const EditorInspector *in_inspector) {
	return TestClicks::find_where<EditorInspectorSection>(in_inspector, [](const EditorInspectorSection *in_section) { return in_section->get_label() == "Glow"; });
}

TEST_CASE("[Editor] The Changed filter keeps a group's switch with its changed settings") {
	Glow *glow = heap_new(Glow);
	{
		const Inspected shown(glow);
		shown.inspector->set_show_only_changed(true);
		CHECK(glow_group(shown.inspector) == nullptr);

		glow->set("glow_amount", 2.0);
		shown.inspector->update_tree();
		const EditorInspectorSection *group = glow_group(shown.inspector);
		REQUIRE(group != nullptr);
		CHECK(group->is_checkable());
	}
	heap_delete(glow);
}

TEST_CASE("[Editor] A bool row is a switch that sets the value") {
	Ref<PhysicsMaterial> material;
	material.instantiate();
	const Inspected shown(material.ptr());
	REQUIRE(shown.has_row("rough"));

	CheckButton *toggle = TestClicks::find_first<CheckButton>(shown.row("rough"));
	REQUIRE(toggle != nullptr);
	CHECK(toggle->get_text().is_empty());

	toggle->set_pressed(true);
	toggle->emit_signal("pressed");
	CHECK(material->is_rough());
}

TEST_CASE("[Editor] A colour row shows the colour's hex code") {
	Ref<StyleBoxFlat> box;
	box.instantiate();
	box->set_bg_color(Color::hex(0xffb45eff));
	const Inspected shown(box.ptr());
	REQUIRE(shown.has_row("bg_color"));

	EditorColorCapsule *capsule = TestClicks::find_first<EditorColorCapsule>(shown.row("bg_color"));
	REQUIRE(capsule != nullptr);
	CHECK(capsule->get_hex() == "#FFB45E");

	box->set_bg_color(Color::hex(0x20406080));
	shown.row("bg_color")->update_property();
	CHECK(capsule->get_hex() == "#20406080");
}

TEST_CASE("[Editor] A vector row keeps one field per axis, each letter on a chip") {
	Ref<BoxShape3D> shape;
	shape.instantiate();
	const Inspected shown(shape.ptr());
	REQUIRE(shown.has_row("size"));

	for (const char *axis : { "x", "y", "z" }) {
		EditorSpinSlider *field = TestClicks::find_where<EditorSpinSlider>(shown.row("size"), [axis](const EditorSpinSlider *in_field) { return in_field->get_label() == axis; });
		REQUIRE(field != nullptr);
		CHECK(field->has_label_chip());
	}
}

TEST_CASE("[Editor] The foot of the Inspector offers a note") {
	Ref<PhysicsMaterial> material;
	material.instantiate();
	const Inspected shown(material.ptr());

	CHECK(TestClicks::find_button(shown.inspector, "Note") != nullptr);
}

// Names one render layer for as long as a test runs.
class NamedLayer {
	const String setting = "layer_names/spatial_render/layer_3";
	const Variant before = ProjectSettings::get_singleton()->get_setting(setting, "");

public:
	explicit NamedLayer(const String &in_name) { ProjectSettings::get_singleton()->set_setting(setting, in_name); }
	~NamedLayer() { ProjectSettings::get_singleton()->set_setting(setting, before); }
};

// A 3D render layer row on its own, keeping its value on a plain object. A row
// that edits an entity needs the running editor.
class LayerRow {
	Object *holder = heap_new(Object);

public:
	EditorPropertyLayers *row = heap_new(EditorPropertyLayers);

	explicit LayerRow(uint32_t in_value) {
		holder->set_meta("layers", in_value);
		row->set_object_and_property(holder, "metadata/layers");
		row->connect("property_changed", Callable(holder, "set").unbind(2));
		row->setup(EditorPropertyLayers::LAYER_RENDER_SPATIAL);
		Stage::get_singleton()->get_root()->add_child(row);
		row->update_property();
	}

	~LayerRow() {
		heap_delete(row);
		heap_delete(holder);
	}

	uint32_t value() const {
		return holder->get_meta("layers");
	}

	void show(uint32_t in_value) {
		holder->set_meta("layers", in_value);
		row->update_property();
	}
};

// What the chips of a layer row read, in order. The add button comes last and has no words.
static Vector<String> chip_texts(const Entity *in_row) {
	const HFlowContainer *chips = TestClicks::find_first<HFlowContainer>(in_row);
	Vector<String> texts;
	for (int i = 0; chips != nullptr && i < chips->get_child_count() - 1; i++) {
		texts.push_back(Object::cast_to<Button>(chips->get_child(i))->get_text());
	}
	return texts;
}

static void press_disc(EditorPropertyLayersGrid *in_grid, int in_layer) {
	Ref<InputEventMouseButton> button;
	button.instantiate();
	button->set_button_index(MouseButton::LEFT);
	button->set_position(in_grid->get_dot_rect(in_layer).get_center());
	button->set_pressed(true);
	in_grid->gui_input(button);
	button->set_pressed(false);
	in_grid->gui_input(button);
}

TEST_CASE("[Editor] A layer row names the layers that are on") {
	const NamedLayer lights("Lights");
	LayerRow shown(0b101);
	CHECK(chip_texts(shown.row) == Vector<String>({ "Default", "Lights" }));

	shown.show(0b111110);
	CHECK(chip_texts(shown.row) == Vector<String>({ "Layer 2", "Lights", "Layer 4", "Layer 5", "+1" }));

	shown.show(0);
	CHECK(chip_texts(shown.row).is_empty());
	CHECK(TestClicks::find_button(shown.row, "Add layer") != nullptr);
}

TEST_CASE("[Editor] A numbered disc sets and clears its layer") {
	const LayerRow shown(1);
	EditorPropertyLayersGrid *grid = TestClicks::find_first<EditorPropertyLayersGrid>(shown.row);
	REQUIRE(grid != nullptr);

	press_disc(grid, 11);
	CHECK(shown.value() == ((1u << 11) | 1u));
	CHECK(chip_texts(shown.row) == Vector<String>({ "Default", "Layer 12" }));

	press_disc(grid, 11);
	CHECK(shown.value() == 1u);
}

TEST_CASE("[Editor] The layer discs can be set from the keyboard") {
	const LayerRow shown(0);
	EditorPropertyLayersGrid *grid = TestClicks::find_first<EditorPropertyLayersGrid>(shown.row);
	REQUIRE(grid != nullptr);
	CHECK(grid->get_focus_mode() == Control::FOCUS_ALL);

	press_action(grid, "ui_accept");
	CHECK(shown.value() == 1u);

	press_action(grid, "ui_right");
	press_action(grid, "ui_accept");
	CHECK(shown.value() == 0b11u);

	// Render layers sit ten to a row, so one row down is ten layers on.
	press_action(grid, "ui_down");
	press_action(grid, "ui_accept");
	CHECK(shown.value() == ((1u << 11) | 0b11u));
}

TEST_CASE("[Editor] The keyboard cursor stays on its disc when the mouse leaves") {
	const LayerRow shown(0);
	EditorPropertyLayersGrid *grid = TestClicks::find_first<EditorPropertyLayersGrid>(shown.row);
	REQUIRE(grid != nullptr);
	grid->grab_focus();
	REQUIRE(grid->has_focus(true));

	press_action(grid, "ui_right");
	grid->notification(Control::NOTIFICATION_MOUSE_EXIT);
	press_action(grid, "ui_accept");
	CHECK(shown.value() == 0b10u);
}

TEST_CASE("[Editor] All and None change only the listed layers") {
	const LayerRow shown(0xffffffffu);
	Button *all = TestClicks::find_button(shown.row, "All");
	Button *none = TestClicks::find_button(shown.row, "None");
	REQUIRE(all != nullptr);
	REQUIRE(none != nullptr);

	// Every bit starts on. 3D rendering lists 20 of them.
	none->emit_signal("pressed");
	CHECK(shown.value() == 0xfff00000u);
	all->emit_signal("pressed");
	CHECK(shown.value() == 0xffffffffu);
}

// A camera's layer setting, listed under its class name. The inspector needs
// the running editor for a real camera.
class CameraSettings final : public Object {
	ORBLIT_CLASS(CameraSettings, Object);

protected:
	void _get_property_list(List<PropertyInfo> *r_properties) const {
		r_properties->push_back(PropertyInfo(Variant::NIL, "Camera3D", PROPERTY_HINT_NONE, "Camera3D", PROPERTY_USAGE_CATEGORY));
		r_properties->push_back(PropertyInfo(Variant::INT, "cull_mask", PROPERTY_HINT_LAYERS_3D_RENDER));
	}

	bool _get(const StringName &in_name, Variant &r_value) const {
		r_value = 1;
		return in_name == StringName("cull_mask");
	}
};

static const Label *find_words(const Entity *in_under, const String &in_words) {
	return TestClicks::find_where<Label>(in_under, [&in_words](const Label *in_label) { return in_label->get_text() == in_words; });
}

TEST_CASE("[Editor] A layer setting is titled in plain words over a note") {
	CameraSettings *camera = heap_new(CameraSettings);
	{
		const Inspected shown(camera);
		const EditorProperty *row = shown.row("cull_mask");
		REQUIRE(row != nullptr);
		CHECK(row->get_label() == "Sees");
		const Label *note = find_words(row, "The camera only shows things on these layers.");
		REQUIRE(note != nullptr);
		CHECK(note->is_visible());
	}
	heap_delete(camera);
}

TEST_CASE("[Editor] A search finds a setting by its script name and its plain one") {
	CameraSettings *camera = heap_new(CameraSettings);
	LineEdit *search = heap_new(LineEdit);
	{
		Inspected shown(camera);
		shown.inspector->register_text_enter(search);
		shown.inspector->set_use_filter(true);

		for (const char *words : { "cull_mask", "sees" }) {
			search->set_text(words);
			shown.inspector->update_tree();
			CHECK(shown.has_row("cull_mask"));
		}

		search->set_text("zzz");
		shown.inspector->update_tree();
		CHECK_FALSE(shown.has_row("cull_mask"));
	}
	heap_delete(search);
	heap_delete(camera);
}

// One setting under a group whose engine name is jargon.
class ShapeSettings final : public Object {
	ORBLIT_CLASS(ShapeSettings, Object);

protected:
	void _get_property_list(List<PropertyInfo> *r_properties) const {
		r_properties->push_back(PropertyInfo(Variant::NIL, "GeometryInstance3D", PROPERTY_HINT_NONE, "GeometryInstance3D", PROPERTY_USAGE_CATEGORY));
		r_properties->push_back(PropertyInfo(Variant::NIL, "Global Illumination", PROPERTY_HINT_NONE, "gi_", PROPERTY_USAGE_GROUP));
		r_properties->push_back(PropertyInfo(Variant::FLOAT, "gi_lightmap_texel_scale"));
	}

	bool _get(const StringName &in_name, Variant &r_value) const {
		r_value = 1.0;
		return in_name == StringName("gi_lightmap_texel_scale");
	}
};

static const EditorInspectorSection *find_heading(const EditorInspector *in_inspector, const String &in_words) {
	return TestClicks::find_where<EditorInspectorSection>(in_inspector, [&in_words](const EditorInspectorSection *in_section) { return in_section->get_label() == in_words; });
}

TEST_CASE("[Editor] A group heading is in plain words and a search finds it") {
	ShapeSettings *shape = heap_new(ShapeSettings);
	LineEdit *search = heap_new(LineEdit);
	{
		Inspected shown(shape);
		const EditorInspectorSection *heading = find_heading(shown.inspector, "Bounced Light");
		REQUIRE(heading != nullptr);
		CHECK(heading->get_tooltip_text() == "Global Illumination");
		REQUIRE(shown.has_row("gi_lightmap_texel_scale"));
		CHECK(shown.row("gi_lightmap_texel_scale")->get_label() == "Lightmap Detail");

		shown.inspector->register_text_enter(search);
		shown.inspector->set_use_filter(true);
		search->set_text("bounced");
		shown.inspector->update_tree();
		CHECK(shown.has_row("gi_lightmap_texel_scale"));
	}
	heap_delete(search);
	heap_delete(shape);
}

// A slot holding a resource whose own settings have plain names.
class WorldSlot final : public Object {
	ORBLIT_CLASS(WorldSlot, Object);

	Ref<Environment> environment;

protected:
	void _get_property_list(List<PropertyInfo> *r_properties) const {
		r_properties->push_back(PropertyInfo(Variant::OBJECT, "environment", PROPERTY_HINT_RESOURCE_TYPE, "Environment"));
	}

	bool _get(const StringName &in_name, Variant &r_value) const {
		r_value = environment;
		return in_name == StringName("environment");
	}

public:
	WorldSlot() { environment.instantiate(); }
};

// The real row for a resource needs the running editor. A bare one does here.
class BareRows final : public EditorInspectorPlugin {
	ORBLIT_CLASS(BareRows, EditorInspectorPlugin);

public:
	bool can_handle(Object *in_object) override { return true; }

	bool parse_property(Object *in_object, const Variant::Type in_type, const String &in_path, const PropertyHint in_hint, const String &in_hint_text, const BitField<PropertyUsageFlags> in_usage, const bool in_wide) override {
		add_property_editor(in_path, heap_new(EditorProperty));
		return true;
	}
};

TEST_CASE("[Editor] A search by plain words finds a setting inside a resource") {
	WorldSlot *world = heap_new(WorldSlot);
	LineEdit *search = heap_new(LineEdit);
	Ref<BareRows> bare;
	bare.instantiate();
	{
		// Added last, so it is asked before the editor's own rows.
		Inspected shown(nullptr);
		EditorInspector::add_inspector_plugin(bare);
		shown.inspector->edit(world);
		shown.inspector->register_text_enter(search);
		shown.inspector->set_use_filter(true);

		// A heading, then a setting, both in plain words.
		for (const char *words : { "crease shadows", "block light leaks" }) {
			search->set_text(words);
			shown.inspector->update_tree();
			CHECK_MESSAGE(shown.has_row("environment"), String(words));
		}

		search->set_text("zzz");
		shown.inspector->update_tree();
		CHECK_FALSE(shown.has_row("environment"));
		EditorInspector::remove_inspector_plugin(bare);
	}
	heap_delete(search);
	heap_delete(world);
}

// Puts one setting under Favorites for as long as a test runs. The editor saves
// favorites at once, under the folder the tests run from.
class Favorite {
	const String file = EditorPaths::get_singleton()->get_project_settings_dir().path_join("favorite_properties");
	const bool had_file = FileAccess::exists(file);
	const HashMap<String, PackedStringArray> before{ EditorSettings::get_singleton()->get_favorite_properties() };

public:
	Favorite(const String &in_class, const String &in_property) {
		HashMap<String, PackedStringArray> favorites(before);
		favorites[in_class].push_back(in_property);
		EditorSettings::get_singleton()->set_favorite_properties(favorites);
	}

	~Favorite() {
		EditorSettings::get_singleton()->set_favorite_properties(before);
		if (!had_file) {
			DirAccess::remove_absolute(file);
		}
	}
};

TEST_CASE("[Editor] A favorite sits under the same heading words") {
	const Favorite blur("CameraAttributesPractical", "dof_blur_amount");
	Ref<CameraAttributesPractical> camera;
	camera.instantiate();
	const Inspected shown(camera.ptr());

	CHECK(find_heading(shown.inspector, "Depth Of Field") != nullptr);
	CHECK(find_heading(shown.inspector, "DOF Blur") == nullptr);
}

} // namespace TestEditorInspectorLook

#endif // TOOLS_ENABLED
