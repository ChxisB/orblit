/**************************************************************************/
/*  test_control.cpp                                                      */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_control)

#include "core/input/input_map.h" // IWYU pragma: keep // SEND_GUI_ACTION looks up the action's first event in the input map.
#include "core/object/callable_mp.h"
#include "scene/planar/entity_planar.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "scene/ui/control.h"
#include "tests/display_system_mock.h"
#include "tests/signal_watcher.h"

namespace TestControl {

// Owns the entities a test creates and frees the newest first, so children go before their parents.
// Other scenes extend it, so it is not final.
class OwnedEntities {
	Vector<Entity *> created;

public:
	OwnedEntities() = default;
	// The destructor frees raw pointers, so copying is deleted and moves are not declared.
	OwnedEntities(const OwnedEntities &) = delete;
	OwnedEntities &operator=(const OwnedEntities &) = delete;
	~OwnedEntities() {
		for (int64_t i = created.size() - 1; i >= 0; i--) {
			heap_delete(created[i]);
		}
	}

	template <typename T>
	T *create() {
		T *entity = heap_new(T);
		created.push_back(entity);
		return entity;
	}

	template <typename T>
	T *attach(Entity *in_parent) {
		T *entity = create<T>();
		in_parent->add_child(entity);
		return entity;
	}
};

Window *stage_root() {
	return Stage::get_singleton()->get_root();
}

// A focus key and the matching way to link a control to its neighbor by hand.
struct FocusKey {
	const char *name;
	const char *action;
	void (Control::*set_link)(const EntityPath &);
};

const FocusKey focus_next = { "next", "ui_focus_next", &Control::set_focus_next };
const FocusKey focus_previous = { "previous", "ui_focus_prev", &Control::set_focus_previous };

void press(const FocusKey &in_key) {
	SEND_GUI_ACTION(in_key.action);
}

void link(Control *in_from, Control *in_to, const FocusKey &in_key) {
	(in_from->*in_key.set_link)(in_from->get_path_to(in_to));
}

// Links each control to the one after it and the last one back to the first.
void link_ring(const FocusKey &in_key, std::initializer_list<Control *> in_ring) {
	Control *const *members = in_ring.begin();
	const size_t count = in_ring.size();
	for (size_t i = 0; i < count; i++) {
		link(members[i], members[(i + 1) % count], in_key);
	}
}

// Grabbing focus prints an error when the control cannot take it, which the callers expect.
void grab_quietly(Control *in_control) {
	MUTE_ERROR_PRINTING;
	in_control->grab_focus();
	UNMUTE_ERROR_PRINTING;
}

struct Hop {
	FocusKey key;
	Control *lands_on;
};

// Presses each hop's key in turn and checks that focus follows.
void expect_hops(std::initializer_list<Hop> in_hops) {
	int step = 0;
	for (const Hop &hop : in_hops) {
		step++;
		press(hop.key);
		CHECK_MESSAGE(hop.lands_on->has_focus(), vformat("Pressing %s on step %d missed the expected control.", hop.key.name, step));
	}
}

// A focusable subject inside a plain entity, which sits under the stage root.
// TreeScene extends it, so it is not final.
struct FocusScene : OwnedEntities {
	Entity *plain_parent = attach<Entity>(stage_root());
	Control *subject = attach<Control>(plain_parent);

	Control *attach_focusable(Entity *in_parent, Control::FocusMode in_mode = Control::FOCUS_ALL) {
		Control *control = attach<Control>(in_parent);
		control->set_focus_mode(in_mode);
		return control;
	}

	void focus_subject(Control::FocusMode in_mode) {
		subject->set_focus_mode(in_mode);
		subject->grab_focus();
	}
};

// The subject owns two focusable children and a plain 2D child. Grandchildren are added on request.
struct TreeScene final : FocusScene {
	Control *first = attach_focusable(subject);
	Control *second = attach_focusable(subject);
	Entity2D *plain_2d = attach<Entity2D>(subject);
	Control *first_kids[3] = {};
	Control *second_kids[3] = {};
	Control *plain_kids[3] = {};

	TreeScene() {
		focus_subject(Control::FOCUS_ALL);
	}

	void add_grandchildren() {
		for (int i = 0; i < 3; i++) {
			first_kids[i] = attach_focusable(first);
			second_kids[i] = attach_focusable(second);
			plain_kids[i] = attach_focusable(plain_2d);
		}
	}
};

TEST_CASE("[Stage][Control] A control outside the stage still has a global transform") {
	OwnedEntities owned;
	Control *parent = owned.create<Control>();
	Control *child = owned.create<Control>();
	parent->add_child(child);

	parent->set_global_position(Point2(5, 3));
	CHECK(parent->get_global_position().is_equal_approx(Point2(5, 3)));
	CHECK(child->get_global_position().is_equal_approx(Point2(5, 3)));

	parent->set_scale(Vector2(2, 3));
	CHECK(parent->get_global_transform().is_equal_approx(Transform2D(0, Size2(2, 3), 0, Vector2(5, 3))));

	parent->set_scale(Vector2(1, 1));
	parent->set_rotation_degrees(90);
	CHECK(parent->get_global_transform().is_equal_approx(Transform2D(Math::PI / 2, Vector2(5, 3))));

	parent->set_pivot_offset(Vector2(2, 0));
	CHECK(parent->get_global_transform().is_equal_approx(Transform2D(Math::PI / 2, Vector2(7, 1))));
}

TEST_CASE("[Stage][Control] A control holds no focus until it grabs it") {
	FocusScene scene;
	CHECK_FALSE(scene.subject->has_focus());
}

TEST_CASE("[Stage][Control] A control without a focus mode cannot grab focus") {
	FocusScene scene;
	grab_quietly(scene.subject);
	CHECK_FALSE(scene.subject->has_focus());
}

TEST_CASE("[Stage][Control] Click and full focus modes can grab and release focus") {
	for (Control::FocusMode mode : { Control::FOCUS_CLICK, Control::FOCUS_ALL }) {
		FocusScene scene;
		scene.focus_subject(mode);
		CHECK_MESSAGE(scene.subject->has_focus(), vformat("Focus mode %d did not grab.", (int)mode));

		scene.subject->release_focus();
		CHECK_MESSAGE(!scene.subject->has_focus(), vformat("Focus mode %d did not release.", (int)mode));
	}
}

TEST_CASE("[Stage][Control] Grabbing focus takes it from the current holder") {
	FocusScene scene;
	scene.focus_subject(Control::FOCUS_ALL);
	Control *newcomer = scene.attach_focusable(stage_root());

	newcomer->grab_focus();

	CHECK(newcomer->has_focus());
	CHECK_FALSE(scene.subject->has_focus());
}

TEST_CASE("[Stage][Control] Hiding a control drops its focus and showing it does not restore it") {
	FocusScene scene;
	scene.focus_subject(Control::FOCUS_ALL);

	scene.subject->hide();
	CHECK_FALSE(scene.subject->has_focus());

	scene.subject->show();
	CHECK_FALSE(scene.subject->has_focus());
}

TEST_CASE("[Stage][Control] Hiding the parent drops the focus of its child") {
	FocusScene scene;
	Control *child = scene.attach_focusable(scene.subject);
	child->grab_focus();
	REQUIRE(child->has_focus());

	scene.subject->hide();
	CHECK_FALSE(child->has_focus());

	scene.subject->show();
	CHECK_FALSE(child->has_focus());
}

struct BehaviorRow {
	const char *title;
	Control::FocusMode mode;
	Control::FocusBehaviorRecursive behavior;
	bool can_grab;
};

const BehaviorRow behavior_rows[] = {
	{ "disabled blocks a control that has a focus mode", Control::FOCUS_ALL, Control::FOCUS_BEHAVIOR_DISABLED, false },
	{ "enabled cannot replace a missing focus mode", Control::FOCUS_NONE, Control::FOCUS_BEHAVIOR_ENABLED, false },
	{ "enabled lets a control with a focus mode grab", Control::FOCUS_ALL, Control::FOCUS_BEHAVIOR_ENABLED, true },
	{ "inherited lets a control with a focus mode grab", Control::FOCUS_ALL, Control::FOCUS_BEHAVIOR_INHERITED, true },
};

TEST_CASE("[Stage][Control] The recursive focus behavior gates grabbing on the control itself") {
	for (const BehaviorRow &row : behavior_rows) {
		FocusScene scene;
		scene.subject->set_focus_mode(row.mode);
		scene.subject->set_focus_behavior_recursive(row.behavior);

		grab_quietly(scene.subject);

		CHECK_MESSAGE(scene.subject->has_focus() == row.can_grab, row.title);
	}
}

struct ChildBehaviorRow {
	const char *title;
	Control::FocusBehaviorRecursive parent_behavior;
	Control::FocusBehaviorRecursive child_behavior;
	bool child_can_grab;
};

const ChildBehaviorRow child_behavior_rows[] = {
	{ "an inheriting child under an inheriting parent can grab", Control::FOCUS_BEHAVIOR_INHERITED, Control::FOCUS_BEHAVIOR_INHERITED, true },
	{ "an inheriting child under a disabled parent cannot grab", Control::FOCUS_BEHAVIOR_DISABLED, Control::FOCUS_BEHAVIOR_INHERITED, false },
	{ "an enabled child under a disabled parent can grab", Control::FOCUS_BEHAVIOR_DISABLED, Control::FOCUS_BEHAVIOR_ENABLED, true },
	{ "a disabled child under an enabled parent cannot grab", Control::FOCUS_BEHAVIOR_ENABLED, Control::FOCUS_BEHAVIOR_DISABLED, false },
};

TEST_CASE("[Stage][Control] The recursive focus behavior of a parent reaches its children") {
	for (const ChildBehaviorRow &row : child_behavior_rows) {
		FocusScene scene;
		Control *child = scene.attach_focusable(scene.subject);
		scene.subject->set_focus_mode(Control::FOCUS_ALL);
		scene.subject->set_focus_behavior_recursive(row.parent_behavior);
		child->set_focus_behavior_recursive(row.child_behavior);

		grab_quietly(child);

		CHECK_MESSAGE(child->has_focus() == row.child_can_grab, row.title);
	}
}

TEST_CASE("[Stage][Control] A lone control keeps its focus when next or previous is pressed") {
	for (Control::FocusMode mode : { Control::FOCUS_CLICK, Control::FOCUS_ALL }) {
		for (const FocusKey &key : { focus_next, focus_previous }) {
			FocusScene scene;
			scene.focus_subject(mode);

			press(key);

			CHECK_MESSAGE(scene.subject->has_focus(), vformat("Pressing %s with focus mode %d moved the focus.", key.name, (int)mode));
		}
	}
}

TEST_CASE("[Stage][Control] Next and previous cycle through controls under the stage root") {
	FocusScene scene;
	scene.focus_subject(Control::FOCUS_CLICK);
	Control *a = scene.attach_focusable(stage_root());
	Control *b = scene.attach_focusable(stage_root());
	Control *b_child = scene.attach_focusable(b);
	a->grab_focus();
	REQUIRE(a->has_focus());

	expect_hops({ { focus_next, b }, { focus_next, b_child }, { focus_next, a } });
	expect_hops({ { focus_previous, b_child }, { focus_previous, b }, { focus_previous, a } });
}

// A neighbor of the subject with its own mode, an optional manual link from the subject and a visibility.
struct SiblingRow {
	const char *title;
	Control::FocusMode mode;
	const FocusKey *link_from_subject;
	bool hidden;
	bool takes_focus_on_next;
	bool takes_focus_on_previous;
};

// The neighbor only takes focus when the manual link points the way of the key, it is shown and it has a focus mode.
const SiblingRow sibling_rows[] = {
	{ "focusable sibling without a link", Control::FOCUS_ALL, nullptr, false, false, false },
	{ "focusable sibling linked as next", Control::FOCUS_ALL, &focus_next, false, true, false },
	{ "focusable sibling linked as previous", Control::FOCUS_ALL, &focus_previous, false, false, true },
	{ "hidden sibling linked as next", Control::FOCUS_ALL, &focus_next, true, false, false },
	{ "hidden sibling linked as previous", Control::FOCUS_ALL, &focus_previous, true, false, false },
	{ "click-only sibling without a link", Control::FOCUS_CLICK, nullptr, false, false, false },
	{ "click-only sibling linked as next", Control::FOCUS_CLICK, &focus_next, false, true, false },
	{ "click-only sibling linked as previous", Control::FOCUS_CLICK, &focus_previous, false, false, true },
	{ "unfocusable sibling without a link", Control::FOCUS_NONE, nullptr, false, false, false },
	{ "unfocusable sibling linked as next", Control::FOCUS_NONE, &focus_next, false, false, false },
	{ "unfocusable sibling linked as previous", Control::FOCUS_NONE, &focus_previous, false, false, false },
};

struct SiblingLayout {
	const char *title;
	Control::FocusMode subject_mode;
	bool sibling_under_root;
};

const SiblingLayout sibling_layouts[] = {
	{ "click-only subject with a neighbor under its parent", Control::FOCUS_CLICK, false },
	{ "click-only subject with a neighbor under the root", Control::FOCUS_CLICK, true },
	{ "full-focus subject with a neighbor under its parent", Control::FOCUS_ALL, false },
	{ "full-focus subject with a neighbor under the root", Control::FOCUS_ALL, true },
};

void expect_sibling_outcome(const SiblingRow &in_row, const SiblingLayout &in_layout, const FocusKey &in_key, bool in_sibling_takes_focus) {
	FocusScene scene;
	scene.focus_subject(in_layout.subject_mode);
	Entity *sibling_parent = in_layout.sibling_under_root ? stage_root() : scene.plain_parent;
	Control *sibling = scene.attach_focusable(sibling_parent, in_row.mode);
	if (in_row.link_from_subject) {
		link(scene.subject, sibling, *in_row.link_from_subject);
	}
	if (in_row.hidden) {
		sibling->hide();
	}

	press(in_key);

	const String label = vformat("%s, %s, pressing %s", in_layout.title, in_row.title, in_key.name);
	CHECK_MESSAGE(sibling->has_focus() == in_sibling_takes_focus, label);
	CHECK_MESSAGE(scene.subject->has_focus() == !in_sibling_takes_focus, label);
}

TEST_CASE("[Stage][Control] Manual focus links decide whether a neighbor takes the focus") {
	for (const SiblingLayout &layout : sibling_layouts) {
		for (const SiblingRow &row : sibling_rows) {
			expect_sibling_outcome(row, layout, focus_next, row.takes_focus_on_next);
			expect_sibling_outcome(row, layout, focus_previous, row.takes_focus_on_previous);
		}
	}
}

TEST_CASE("[Stage][Control] Next walks the children in order and wraps around") {
	TreeScene tree;
	expect_hops({ { focus_next, tree.first }, { focus_next, tree.second }, { focus_next, tree.subject } });
}

TEST_CASE("[Stage][Control] Previous walks the children backwards and wraps around") {
	TreeScene tree;
	expect_hops({ { focus_previous, tree.second }, { focus_previous, tree.first }, { focus_previous, tree.subject } });
}

enum class Unreachable {
	HIDDEN,
	NO_FOCUS_MODE,
	CLICK_ONLY,
	TOP_LEVEL,
};

struct UnreachableRow {
	const char *title;
	Unreachable how;
};

const UnreachableRow unreachable_rows[] = {
	{ "hidden", Unreachable::HIDDEN },
	{ "without a focus mode", Unreachable::NO_FOCUS_MODE },
	{ "click-only", Unreachable::CLICK_ONLY },
	{ "top level", Unreachable::TOP_LEVEL },
};

void make_unreachable(Control *in_control, Unreachable in_how) {
	switch (in_how) {
		case Unreachable::HIDDEN:
			in_control->hide();
			break;
		case Unreachable::NO_FOCUS_MODE:
			in_control->set_focus_mode(Control::FOCUS_NONE);
			break;
		case Unreachable::CLICK_ONLY:
			in_control->set_focus_mode(Control::FOCUS_CLICK);
			break;
		case Unreachable::TOP_LEVEL:
			in_control->set_as_top_level(true);
			break;
	}
}

TEST_CASE("[Stage][Control] Next skips a child that tab focus cannot reach") {
	for (const UnreachableRow &row : unreachable_rows) {
		TreeScene tree;
		make_unreachable(tree.first, row.how);

		press(focus_next);

		CHECK_MESSAGE(!tree.first->has_focus(), row.title);
		CHECK_MESSAGE(tree.second->has_focus(), row.title);
	}
}

TEST_CASE("[Stage][Control] Previous skips a child that tab focus cannot reach") {
	for (const UnreachableRow &row : unreachable_rows) {
		TreeScene tree;
		make_unreachable(tree.second, row.how);

		press(focus_previous);

		CHECK_MESSAGE(!tree.second->has_focus(), row.title);
		CHECK_MESSAGE(tree.first->has_focus(), row.title);
	}
}

TEST_CASE("[Stage][Control] Next enters the children of a child and previous climbs back out") {
	TreeScene tree;
	tree.add_grandchildren();
	expect_hops({ { focus_next, tree.first }, { focus_next, tree.first_kids[0] }, { focus_previous, tree.first }, { focus_previous, tree.subject } });
}

TEST_CASE("[Stage][Control] Previous from the subject lands on the last control of the last child") {
	TreeScene tree;
	tree.add_grandchildren();
	expect_hops({ { focus_previous, tree.second_kids[2] } });
}

TEST_CASE("[Stage][Control] Tab focus ignores the children of a hidden child") {
	TreeScene tree;
	tree.add_grandchildren();
	tree.first->hide();
	expect_hops({ { focus_next, tree.second }, { focus_previous, tree.subject } });
}

TEST_CASE("[Stage][Control] A top-level child is not reached from outside its subtree") {
	TreeScene tree;
	tree.add_grandchildren();
	tree.first->set_as_top_level(true);
	expect_hops({ { focus_next, tree.second }, { focus_previous, tree.subject } });
}

TEST_CASE("[Stage][Control] Tab focus inside a top-level child walks that subtree") {
	TreeScene tree;
	tree.add_grandchildren();
	tree.first->set_as_top_level(true);
	tree.first->grab_focus();

	expect_hops({ { focus_next, tree.first_kids[0] }, { focus_previous, tree.first } });
	expect_hops({ { focus_previous, tree.first_kids[2] }, { focus_next, tree.first } });
}

// Forward links run subject, a child of the plain 2D child, a child of the second child and the first child, then back.
void arrange_forward_links(TreeScene &in_tree) {
	in_tree.add_grandchildren();
	in_tree.first->set_as_top_level(true);
	link_ring(focus_next, { in_tree.subject, in_tree.plain_kids[1], in_tree.second_kids[0], in_tree.first });
}

TEST_CASE("[Stage][Control] Manual next links set the forward order") {
	TreeScene tree;
	arrange_forward_links(tree);
	expect_hops({ { focus_next, tree.plain_kids[1] }, { focus_next, tree.second_kids[0] }, { focus_next, tree.first }, { focus_next, tree.subject } });
}

TEST_CASE("[Stage][Control] Manual next links leave the backward order alone") {
	TreeScene tree;
	arrange_forward_links(tree);
	expect_hops({ { focus_next, tree.plain_kids[1] }, { focus_previous, tree.plain_kids[1] } });
	expect_hops({ { focus_next, tree.second_kids[0] }, { focus_previous, tree.second } });
}

TEST_CASE("[Stage][Control] Previous from a control reached by a manual link follows the tree") {
	TreeScene tree;
	arrange_forward_links(tree);
	expect_hops({ { focus_next, tree.plain_kids[1] }, { focus_next, tree.second_kids[0] }, { focus_next, tree.first }, { focus_previous, tree.first_kids[2] } });
}

TEST_CASE("[Stage][Control] A manual next link into a hidden parent is ignored") {
	TreeScene tree;
	arrange_forward_links(tree);
	tree.plain_2d->hide();
	REQUIRE(tree.plain_kids[1]->is_visible());
	REQUIRE_FALSE(tree.plain_kids[1]->is_visible_in_stage());

	expect_hops({ { focus_next, tree.second } });
}

// Backward links run subject, a child of the first child, a child of the second child and a child of the plain 2D child, then back.
void arrange_backward_links(TreeScene &in_tree) {
	in_tree.add_grandchildren();
	in_tree.first->set_as_top_level(true);
	link_ring(focus_previous, { in_tree.subject, in_tree.first_kids[2], in_tree.second_kids[1], in_tree.plain_kids[0] });
}

TEST_CASE("[Stage][Control] Manual previous links set the backward order") {
	TreeScene tree;
	arrange_backward_links(tree);
	expect_hops({ { focus_previous, tree.first_kids[2] }, { focus_previous, tree.second_kids[1] }, { focus_previous, tree.plain_kids[0] }, { focus_previous, tree.subject } });
}

TEST_CASE("[Stage][Control] Manual previous links leave the forward order alone") {
	TreeScene tree;
	arrange_backward_links(tree);
	expect_hops({ { focus_previous, tree.first_kids[2] }, { focus_next, tree.first } });
	expect_hops({ { focus_previous, tree.first_kids[2] }, { focus_previous, tree.second_kids[1] }, { focus_next, tree.second_kids[2] } });
	expect_hops({ { focus_previous, tree.second_kids[1] }, { focus_previous, tree.plain_kids[0] }, { focus_next, tree.plain_kids[0] } });
}

TEST_CASE("[Stage][Control] A manual previous link into a hidden parent is ignored") {
	TreeScene tree;
	arrange_backward_links(tree);
	tree.first->hide();
	REQUIRE(tree.first_kids[2]->is_visible());
	REQUIRE_FALSE(tree.first_kids[2]->is_visible_in_stage());

	expect_hops({ { focus_previous, tree.second_kids[2] } });
}

struct Edges {
	float left;
	float top;
	float right;
	float bottom;
};

// The right and bottom edges go first, so the left and top edges never push an opposite anchor along.
void set_anchors(Control *in_control, const Edges &in_edges) {
	in_control->set_anchor(SIDE_RIGHT, in_edges.right);
	in_control->set_anchor(SIDE_BOTTOM, in_edges.bottom);
	in_control->set_anchor(SIDE_LEFT, in_edges.left);
	in_control->set_anchor(SIDE_TOP, in_edges.top);
}

void set_offsets(Control *in_control, const Edges &in_edges) {
	in_control->set_offset(SIDE_RIGHT, in_edges.right);
	in_control->set_offset(SIDE_BOTTOM, in_edges.bottom);
	in_control->set_offset(SIDE_LEFT, in_edges.left);
	in_control->set_offset(SIDE_TOP, in_edges.top);
}

void expect_rect(const Control *in_control, const Rect2 &in_expected, const char *in_why) {
	CHECK_MESSAGE(in_control->get_rect().is_equal_approx(in_expected), vformat("%s Got %s.", in_why, in_control->get_rect()));
}

// A child inside a 10 by 10 parent that sits under the stage root.
struct AnchorScene final : OwnedEntities {
	Control *parent = attach<Control>(stage_root());
	Control *child = attach<Control>(parent);

	AnchorScene() {
		parent->set_size(Size2(10, 10));
	}
};

TEST_CASE("[Stage][Control] Anchors alone place the edges at a share of the parent size") {
	AnchorScene scene;

	scene.child->set_anchor(SIDE_RIGHT, 0.75);
	scene.child->set_anchor(SIDE_BOTTOM, 0.1);
	expect_rect(scene.child, Rect2(Point2(0, 0), Size2(7.5, 1)), "The right and bottom anchors alone size the child from the origin.");

	scene.child->set_anchor(SIDE_LEFT, 0.5);
	scene.child->set_anchor(SIDE_TOP, 0.01);
	expect_rect(scene.child, Rect2(Point2(5, 0.1), Size2(2.5, 0.9)), "The child spans the gap between its four anchors.");
}

TEST_CASE("[Stage][Control] Offsets alone are plain distances from the parent origin") {
	AnchorScene scene;

	scene.child->set_offset(SIDE_RIGHT, 3.3);
	scene.child->set_offset(SIDE_BOTTOM, 2);
	expect_rect(scene.child, Rect2(Point2(0, 0), Size2(3.3, 2)), "The right and bottom offsets alone are the size.");

	scene.child->set_offset(SIDE_LEFT, 1);
	scene.child->set_offset(SIDE_TOP, 0.5);
	expect_rect(scene.child, Rect2(Point2(1, 0.5), Size2(2.3, 1.5)), "The left and top offsets move the position and shrink the size.");
}

TEST_CASE("[Stage][Control] Offsets are measured from the anchored edges") {
	AnchorScene scene;
	set_offsets(scene.child, { 1, 0.5, 3.3, 2 });

	set_anchors(scene.child, { 0.2, 0.1, 0.5, 0.3 });
	expect_rect(scene.child, Rect2(Point2(3, 1.5), Size2(5.3, 3.5)), "Each edge sits at its anchor plus its offset.");

	set_offsets(scene.child, { -3.3, -1.6, -1, -0.1 });
	expect_rect(scene.child, Rect2(Point2(-1.3, -0.6), Size2(5.3, 3.5)), "Shifting every offset by the same distance keeps the size and moves the child.");
}

TEST_CASE("[Stage][Control] Anchored edges follow a parent that changes size") {
	AnchorScene scene;
	set_offsets(scene.child, { 0.5, 1, 1, -1 });
	set_anchors(scene.child, { 0.2, 0.55, 0.3, 0.85 });
	expect_rect(scene.child, Rect2(Point2(2.5, 6.5), Size2(1.5, 1)), "The starting rect follows the anchors and offsets.");

	scene.parent->set_size(Size2(20, 15));
	expect_rect(scene.child, Rect2(Point2(4.5, 9.25), Size2(2.5, 2.5)), "Anchors rescale with the parent while offsets keep their distance.");
}

struct SizeStep {
	Size2 requested;
	Size2 expected;
	const char *why;
};

void expect_sizes(Control *in_control, std::initializer_list<SizeStep> in_steps) {
	for (const SizeStep &step : in_steps) {
		in_control->set_size(step.requested);
		CHECK_MESSAGE(in_control->get_size().is_equal_approx(step.expected), vformat("%s Got %s.", step.why, in_control->get_size()));
	}
}

TEST_CASE("[Stage][Control] A custom maximum size caps each axis on its own") {
	OwnedEntities owned;
	Control *control = owned.create<Control>();
	control->set_custom_maximum_size(Size2(6, 3));
	stage_root()->add_child(control);

	expect_sizes(control, {
								  { Size2(6, 3), Size2(6, 3), "A size equal to the maximum is kept." },
								  { Size2(5, 2), Size2(5, 2), "A size under the maximum is kept." },
								  { Size2(8, 7), Size2(6, 3), "A size over the maximum on both axes is capped on both." },
								  { Size2(8, 2), Size2(6, 2), "Only the width is capped when only the width is over." },
								  { Size2(4, 5), Size2(4, 3), "Only the height is capped when only the height is over." },
						  });
}

TEST_CASE("[Stage][Control] A custom maximum size wins over a custom minimum size") {
	OwnedEntities owned;
	Control *control = owned.create<Control>();
	control->set_custom_maximum_size(Size2(6, 3));
	stage_root()->add_child(control);

	control->set_custom_minimum_size(Size2(9, 5));
	Stage::get_singleton()->process(0);

	CHECK(control->get_size().is_equal_approx(Size2(6, 3)));
}

TEST_CASE("[Stage][Control] A child is capped by the parent maximum only when the parent propagates it") {
	OwnedEntities owned;
	Control *parent = owned.create<Control>();
	parent->set_custom_maximum_size(Size2(6, 3));
	stage_root()->add_child(parent);
	Control *child = owned.attach<Control>(parent);

	CHECK(child->get_combined_maximum_size().is_equal_approx(Size2(-1, -1)));
	expect_sizes(child, { { Size2(9, 5), Size2(9, 5), "Without propagation the child ignores the parent maximum." } });

	parent->set_propagate_maximum_size(true);
	CHECK(child->get_combined_maximum_size().is_equal_approx(Size2(6, 3)));
	expect_sizes(child, {
								{ Size2(9, 5), Size2(6, 3), "With propagation the child is capped by the parent maximum." },
								{ Size2(4, 1), Size2(4, 1), "A child under the parent maximum is kept." },
						});
}

TEST_CASE("[Stage][Control] A custom minimum size raises each axis on its own") {
	OwnedEntities owned;
	Control *control = owned.create<Control>();
	control->set_custom_minimum_size(Size2(6, 3));
	stage_root()->add_child(control);
	CHECK(control->get_size().is_equal_approx(Size2(6, 3)));

	expect_sizes(control, {
								  { Size2(8, 7), Size2(8, 7), "A size over the minimum is kept." },
								  { Size2(1, 1), Size2(6, 3), "A size under the minimum on both axes is raised on both." },
								  { Size2(4, 5), Size2(6, 5), "Only the width is raised when only the width is under." },
								  { Size2(12, 0.1), Size2(12, 3), "Only the height is raised when only the height is under." },
						  });
}

TEST_CASE("[Stage][Control] Controls grow towards the end by default") {
	OwnedEntities owned;
	Control *control = owned.attach<Control>(stage_root());

	CHECK(control->get_h_grow_direction() == Control::GROW_DIRECTION_END);
	CHECK(control->get_v_grow_direction() == Control::GROW_DIRECTION_END);
}

struct GrowRow {
	const char *title;
	Control::GrowDirection horizontal;
	Control::GrowDirection vertical;
	Size2 minimum;
	Rect2 expected;
};

const GrowRow grow_rows[] = {
	{ "grows left", Control::GROW_DIRECTION_BEGIN, Control::GROW_DIRECTION_END, Size2(3, 2), Rect2(Point2(-2, 0), Size2(3, 2)) },
	{ "grows up", Control::GROW_DIRECTION_END, Control::GROW_DIRECTION_BEGIN, Size2(4, 5), Rect2(Point2(0, -4), Size2(4, 5)) },
	{ "grows left and up", Control::GROW_DIRECTION_BEGIN, Control::GROW_DIRECTION_BEGIN, Size2(4, 4), Rect2(Point2(-3, -3), Size2(4, 4)) },
	{ "grows right only", Control::GROW_DIRECTION_END, Control::GROW_DIRECTION_END, Size2(5, 1), Rect2(Point2(0, 0), Size2(5, 1)) },
	{ "grows down only", Control::GROW_DIRECTION_END, Control::GROW_DIRECTION_END, Size2(1, 4), Rect2(Point2(0, 0), Size2(1, 4)) },
	{ "grows evenly left and right", Control::GROW_DIRECTION_BOTH, Control::GROW_DIRECTION_END, Size2(3, 4), Rect2(Point2(-1, 0), Size2(3, 4)) },
	{ "grows evenly up and down", Control::GROW_DIRECTION_END, Control::GROW_DIRECTION_BOTH, Size2(6, 4), Rect2(Point2(0, -1.5), Size2(6, 4)) },
};

TEST_CASE("[Stage][Control] A larger minimum size grows the rect in the chosen direction") {
	Array one_emission;
	one_emission.push_back(Array());

	for (const GrowRow &row : grow_rows) {
		OwnedEntities owned;
		Control *control = owned.create<Control>();
		control->set_size(Size2(1, 1));
		stage_root()->add_child(control);
		SIGNAL_WATCH(control, "minimum_size_changed")

		control->set_h_grow_direction(row.horizontal);
		control->set_v_grow_direction(row.vertical);
		control->set_custom_minimum_size(row.minimum);
		Stage::get_singleton()->process(0);

		SIGNAL_CHECK("minimum_size_changed", one_emission)
		expect_rect(control, row.expected, row.title);
		SIGNAL_UNWATCH(control, "minimum_size_changed")
	}
}

// Moves every child that enters the stage under it to another entity, while the child's own children are still entering.
class EntryRelocator final : public Control {
	ORBLIT_CLASS(EntryRelocator, Control);

public:
	Entity *destination = nullptr;

	void move_in(Entity *in_child) {
		in_child->reparent(destination);
	}
};

TEST_CASE("[Stage][Control] A child that is reparented on entry keeps its control children") {
	OwnedEntities owned;
	EntryRelocator *source = owned.attach<EntryRelocator>(stage_root());
	Control *target = owned.attach<Control>(stage_root());
	source->destination = target;
	source->connect("child_entered_stage", member_callable(source, &EntryRelocator::move_in));

	Control *child = owned.create<Control>();
	Control *grandchild = owned.attach<Control>(child);
	source->add_child(child);

	CHECK(child->get_parent() == target);
	CHECK(grandchild->get_parent() == child);
	CHECK(grandchild->is_inside_stage());
}

TEST_CASE("[Stage][Control] Neighbors that tie are compared in the same space") {
	OwnedEntities owned;
	// The search stays inside the outermost control.
	Control *panel = owned.attach<Control>(stage_root());
	Control *from = owned.attach<Control>(panel);
	from->set_position(Point2(0, 100));
	from->set_size(Size2(10, 10));
	Control *below = owned.attach<Control>(panel);
	below->set_position(Point2(10, 105));
	below->set_size(Size2(10, 10));
	Control *holder = owned.attach<Control>(panel);
	holder->set_position(Point2(0, 95));
	Control *level = owned.attach<Control>(holder);
	level->set_position(Point2(10, 0));
	level->set_size(Size2(10, 20));
	for (Control *control : { from, below, level }) {
		control->set_focus_mode(Control::FOCUS_ALL);
	}

	// Both touch the right edge. The one centered on that edge wins.
	CHECK(from->find_valid_focus_neighbor(SIDE_RIGHT) == level);
}

} // namespace TestControl
