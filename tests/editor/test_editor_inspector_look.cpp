/**************************************************************************/
/*  test_editor_inspector_look.cpp                                        */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_editor_inspector_look)

#ifdef TOOLS_ENABLED

#include "editor/inspector/editor_inspector.h"
#include "editor/inspector/editor_properties.h"
#include "editor/inspector/editor_property_name_processor.h"
#include "editor/widgets/editor_color_capsule.h"
#include "editor/widgets/editor_spin_slider.h"
#include "scene/resources/physics_material.h"
#include "scene/resources/spatial/box_shape_spatial.h"
#include "scene/resources/style_box_flat.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "scene/ui/check_button.h"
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

} // namespace TestEditorInspectorLook

#endif // TOOLS_ENABLED
