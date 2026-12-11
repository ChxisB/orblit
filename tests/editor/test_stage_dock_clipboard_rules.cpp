/**************************************************************************/
/*  test_stage_dock_clipboard_rules.cpp                                   */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_stage_dock_clipboard_rules)

#ifdef TOOLS_ENABLED

#include "core/config/engine.h"
#include "editor/docks/stage_dock_clipboard_rules.h"
#include "scene/planar/entity_planar.h"
#include "scene/resources/gradient.h"
#include "scene/resources/gradient_texture.h"
#include "scene/resources/theme.h"
#include "scene/spatial/entity_spatial.h"
#include "scene/ui/control.h"

namespace TestStageDockClipboardRules {

using namespace StageClipboardRules;

TEST_CASE("[Stage][Editor] A resource graph copy reaches nested built-in resources") {
	Ref<Gradient> gradient = heap_new(Gradient);
	Ref<GradientTexture1D> texture = heap_new(GradientTexture1D);
	texture->set_gradient(gradient);

	ResourceRemap remap;
	remap_resource_graph(texture, remap);

	CHECK(remap.size() == 2);
	REQUIRE(remap.has(texture));
	REQUIRE(remap.has(gradient));
	CHECK(remap[texture] != texture);
	CHECK(remap[gradient] != gradient);
}

TEST_CASE("[Stage][Editor] A resource graph copy leaves external resources shared") {
	Ref<Gradient> gradient = heap_new(Gradient);
	gradient->set_path("res://external_gradient.tres");
	Ref<GradientTexture1D> texture = heap_new(GradientTexture1D);
	texture->set_gradient(gradient);

	ResourceRemap remap;
	remap_resource_graph(texture, remap);

	CHECK(remap.size() == 1);
	CHECK_FALSE(remap.has(gradient));
}

// The default value lookup asks the editor for the edited scene while the editor hint is on.
// No editor runs in a test, so the hint is off for the length of a case.
struct EditorHintOff {
	const bool previous = Engine::get_singleton()->is_editor_hint();

	EditorHintOff() { Engine::get_singleton()->set_editor_hint(false); }
	~EditorHintOff() { Engine::get_singleton()->set_editor_hint(previous); }
};

TEST_CASE("[Stage][Editor] Changed resources of an entity are copied, defaults stay shared") {
	EditorHintOff hint;
	Control *control = heap_new(Control);
	Ref<Theme> theme = heap_new(Theme);
	control->set_theme(theme);

	ResourceRemap remap;
	remap_changed_resources(control, remap);
	CHECK(remap.has(theme));

	Control *plain = heap_new(Control);
	ResourceRemap untouched;
	remap_changed_resources(plain, untouched);
	CHECK(untouched.is_empty());

	heap_delete(control);
	heap_delete(plain);
}

TEST_CASE("[Stage][Editor] Pasting a scene into itself is detected by its file path") {
	Entity *root = heap_new(Entity);
	Entity *same = heap_new(Entity);
	Entity *other = heap_new(Entity);
	same->set_scene_file_path("res://level.scn");
	other->set_scene_file_path("res://other.scn");

	List<Entity *> clipboard;
	clipboard.push_back(other);
	CHECK_FALSE(would_nest_scene(root, clipboard));

	root->set_scene_file_path("res://level.scn");
	CHECK_FALSE(would_nest_scene(root, clipboard));

	clipboard.push_back(same);
	CHECK(would_nest_scene(root, clipboard));
	CHECK_FALSE(would_nest_scene(nullptr, clipboard));

	heap_delete(root);
	heap_delete(same);
	heap_delete(other);
}

TEST_CASE("[Stage][Editor] A replacement takes over the 3D transform") {
	Entity3D *from = heap_new(Entity3D);
	Entity3D *to = heap_new(Entity3D);
	const Transform3D moved(Basis(Vector3(0, 1, 0), 0.5), Vector3(1, 2, 3));
	from->set_transform(moved);

	carry_transform(from, to);
	CHECK(to->get_transform().is_equal_approx(moved));

	heap_delete(from);
	heap_delete(to);
}

TEST_CASE("[Stage][Editor] A replacement takes over the 2D transform") {
	Entity2D *from = heap_new(Entity2D);
	Entity2D *to = heap_new(Entity2D);
	from->set_position(Vector2(4, 5));
	from->set_rotation(0.25);
	from->set_scale(Size2(2, 3));

	carry_transform(from, to);
	CHECK(to->get_position().is_equal_approx(Vector2(4, 5)));
	CHECK(Math::is_equal_approx(to->get_rotation(), real_t(0.25)));
	CHECK(to->get_scale().is_equal_approx(Size2(2, 3)));

	heap_delete(from);
	heap_delete(to);
}

TEST_CASE("[Stage][Editor] A 2D entity hands its transform to a control") {
	Entity2D *from = heap_new(Entity2D);
	Control *to = heap_new(Control);
	from->set_position(Vector2(7, 8));

	carry_transform(from, to);
	CHECK(to->get_position().is_equal_approx(Vector2(7, 8)));

	heap_delete(from);
	heap_delete(to);
}

TEST_CASE("[Stage][Editor] A 2D and a 3D entity do not exchange transforms") {
	Entity2D *from = heap_new(Entity2D);
	Entity3D *to = heap_new(Entity3D);
	from->set_position(Vector2(7, 8));

	carry_transform(from, to);
	CHECK(to->get_transform().is_equal_approx(Transform3D()));

	heap_delete(from);
	heap_delete(to);
}

TEST_CASE("[Stage][Editor] A placement carries position, rotation and scale in 2D") {
	Entity2D *from = heap_new(Entity2D);
	Entity2D *to = heap_new(Entity2D);
	from->set_position(Vector2(3, 4));
	from->set_rotation(1.0);
	from->set_scale(Size2(5, 6));

	carry_placement(from, to);
	CHECK(to->get_position().is_equal_approx(Vector2(3, 4)));
	CHECK(Math::is_equal_approx(to->get_rotation(), real_t(1.0)));
	CHECK(to->get_scale().is_equal_approx(Size2(5, 6)));

	heap_delete(from);
	heap_delete(to);
}

TEST_CASE("[Stage][Editor] A placement carries position, rotation and scale in 3D") {
	Entity3D *from = heap_new(Entity3D);
	Entity3D *to = heap_new(Entity3D);
	from->set_position(Vector3(1, 2, 3));
	from->set_rotation(Vector3(0.1, 0.2, 0.3));
	from->set_scale(Vector3(2, 2, 2));

	carry_placement(from, to);
	CHECK(to->get_position().is_equal_approx(Vector3(1, 2, 3)));
	CHECK(to->get_rotation().is_equal_approx(Vector3(0.1, 0.2, 0.3)));
	CHECK(to->get_scale().is_equal_approx(Vector3(2, 2, 2)));

	heap_delete(from);
	heap_delete(to);
}

TEST_CASE("[Stage][Editor] A placement is not carried between 2D and 3D") {
	Entity2D *from = heap_new(Entity2D);
	Entity3D *to = heap_new(Entity3D);
	from->set_position(Vector2(9, 9));

	carry_placement(from, to);
	CHECK(to->get_position().is_equal_approx(Vector3()));

	heap_delete(from);
	heap_delete(to);
}

} // namespace TestStageDockClipboardRules

#endif // TOOLS_ENABLED
