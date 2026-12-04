/**************************************************************************/
/*  test_viewport.cpp                                                     */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_viewport)

#include "core/object/callable_mp.h"
#include "scene/planar/entity_planar.h"
#include "scene/stage/canvas_layer.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "scene/ui/control.h"
#include "scene/ui/subviewport_container.h"
#include "tests/display_system_mock.h"
#include "tests/signal_watcher.h"

#ifndef PHYSICS_PLANAR_DISABLED
#include "scene/planar/physics/area_planar.h"
#include "scene/planar/physics/collision_shape_planar.h"
#include "scene/resources/planar/rectangle_shape_planar.h"
#include "systems/physics_planar/physics_system_planar_dummy.h"
#endif // PHYSICS_PLANAR_DISABLED

namespace TestViewport {

using ButtonMask = BitField<MouseButtonMask>;

// Moving the pressed mouse this far starts a drag. One pixel less does not.
constexpr int DRAG_START_DISTANCE = 11;

// The display mock macros each declare a local named event, so none of the
// helpers below may take a parameter with that name.
void press(const Point2i &in_pos, MouseButton in_button, ButtonMask in_held) {
	SEND_GUI_MOUSE_BUTTON_EVENT(in_pos, in_button, in_held, Key::NONE);
}

void release(const Point2i &in_pos, MouseButton in_button, ButtonMask in_remaining) {
	SEND_GUI_MOUSE_BUTTON_RELEASED_EVENT(in_pos, in_button, in_remaining, Key::NONE);
}

void click_left(const Point2i &in_pos) {
	press(in_pos, MouseButton::LEFT, MouseButtonMask::LEFT);
	release(in_pos, MouseButton::LEFT, MouseButtonMask::NONE);
}

void move_to(const Point2i &in_pos, ButtonMask in_held = MouseButtonMask::NONE) {
	SEND_GUI_MOUSE_MOTION_EVENT(in_pos, in_held, Key::NONE);
}

void touch(const Point2i &in_pos, bool in_pressed) {
	SEND_GUI_TOUCH_EVENT(in_pos, in_pressed, false);
}

DisplaySystemEnums::CursorShape current_cursor() {
	return static_cast<DisplaySystemMock *>(DisplaySystem::get_singleton())->get_cursor_shape();
}

// Presses the left button and moves just far enough to start a drag.
void begin_left_drag(const Point2i &in_from) {
	press(in_from, MouseButton::LEFT, MouseButtonMask::LEFT);
	move_to(in_from + Point2i(DRAG_START_DISTANCE, 0), MouseButtonMask::LEFT);
}

const StringName &payload_name() {
	return CACHED_NAME("Parcel");
}

// Shared window state that a test may change. The destructor puts it back, so
// a later test starts from the same root window.
class RootState final {
	Window *root = Stage::get_singleton()->get_root();
	const Size2i size = root->get_size();
	const bool embedding = root->is_embedding_subwindows();

public:
	RootState() = default;
	// The destructor restores shared state, so copies are deleted and moves are not declared.
	RootState(const RootState &) = delete;
	RootState &operator=(const RootState &) = delete;
	~RootState() {
		root->set_embedding_subwindows(embedding);
		root->set_size(size);
	}
};

// Frees the nodes it made, newest first. Each node is made after its parent,
// so a child is gone before the parent that would otherwise free it.
class NodeOwner final {
	Vector<Entity *> nodes;

public:
	NodeOwner() = default;
	// The destructor frees the nodes, so copies are deleted and moves are not declared.
	NodeOwner(const NodeOwner &) = delete;
	NodeOwner &operator=(const NodeOwner &) = delete;
	~NodeOwner() {
		for (int64_t i = nodes.size(); i-- > 0;) {
			heap_delete(nodes[i]);
		}
	}

	template <typename T>
	T *make() {
		T *node = heap_new(T);
		nodes.push_back(node);
		return node;
	}
};

// Records which mouse notifications a control has received. Every
// notification must alternate with its opposite, so a repeat sets order_fault.
class HoverProbe : public Control {
	ORBLIT_CLASS(HoverProbe, Control);

	void set_state(bool &io_state, bool in_value) {
		if (io_state == in_value) {
			order_fault = true;
		}
		io_state = in_value;
	}

protected:
	void _notification(int in_what) {
		switch (in_what) {
			case NOTIFICATION_MOUSE_ENTER: {
				set_state(over_subtree, true);
			} break;
			case NOTIFICATION_MOUSE_EXIT: {
				set_state(over_subtree, false);
			} break;
			case NOTIFICATION_MOUSE_ENTER_SELF: {
				set_state(over_self, true);
			} break;
			case NOTIFICATION_MOUSE_EXIT_SELF: {
				set_state(over_self, false);
			} break;
		}
	}

public:
	bool over_subtree = false;
	bool over_self = false;
	bool order_fault = false;
};

// Offers the payload for a drag and remembers the last mouse event it saw.
class DragSource final : public HoverProbe {
	ORBLIT_CLASS(DragSource, HoverProbe);

public:
	MouseButton last_button = MouseButton::NONE;
	Point2i last_motion_at;

	Variant get_drag_data(const Point2 &) override {
		return payload_name();
	}

	void gui_input(const Ref<InputEvent> &in_event) override {
		Ref<InputEventMouseButton> button_event = in_event;
		if (button_event.is_valid()) {
			last_button = button_event->get_button_index();
			return;
		}
		Ref<InputEventMouseMotion> motion_event = in_event;
		if (motion_event.is_valid()) {
			last_motion_at = motion_event->get_position();
		}
	}
};

// Accepts the payload and records whether a drop reached it.
class DragSink final : public HoverProbe {
	ORBLIT_CLASS(DragSink, HoverProbe);

protected:
	void _notification(int in_what) {
		if (in_what == NOTIFICATION_DRAG_BEGIN) {
			during_drag = true;
		} else if (in_what == NOTIFICATION_DRAG_END) {
			during_drag = false;
		}
	}

public:
	Variant received;
	bool valid_drop = false;
	bool during_drag = false;

	bool can_drop_data(const Point2 &in_point, const Variant &in_data) const override {
		const StringName offered = in_data;
		// Only the left half accepts, so a test can aim at the half that refuses.
		return offered == payload_name() && in_point.x * 2 <= get_size().x;
	}

	void drop_data(const Point2 &, const Variant &in_data) override {
		received = in_data;
		valid_drop = true;
	}
};

class ShortcutCounter final : public Entity {
	ORBLIT_CLASS(ShortcutCounter, Entity);

public:
	int count = 0;

	void shortcut_input(const Ref<InputEvent> &) override {
		count++;
	}
};

// What a control reports about the mouse: outside, inside through a child, or
// directly under the pointer.
enum Hover {
	HOVER_OUT,
	HOVER_VIA_CHILD,
	HOVER_ON_SELF,
};

Hover hover_of(const HoverProbe *in_probe) {
	if (in_probe->over_self) {
		return HOVER_ON_SELF;
	}
	return in_probe->over_subtree ? HOVER_VIA_CHILD : HOVER_OUT;
}

struct HoverExpectation {
	const HoverProbe *node;
	Hover state;
};

void expect_hovers(std::initializer_list<HoverExpectation> in_expected) {
	for (const HoverExpectation &entry : in_expected) {
		INFO("node " << entry.node->get_name());
		CHECK(hover_of(entry.node) == entry.state);
		// Being under the pointer directly implies being hovered at all.
		CHECK((!entry.node->over_self || entry.node->over_subtree));
	}
}

void expect_in_order(std::initializer_list<const HoverProbe *> in_probes) {
	for (const HoverProbe *probe : in_probes) {
		INFO("node " << probe->get_name());
		CHECK_FALSE(probe->order_fault);
	}
}

// Watches mouse_entered and mouse_exited on one object. expect() compares
// against the emissions since the last call.
class MouseSignalWatch final {
	Object *watched;

	static void expect_emissions(const StringName &in_signal, int in_count) {
		if (in_count == 0) {
			SIGNAL_CHECK_FALSE(in_signal);
			return;
		}
		Array emissions;
		for (int i = 0; i < in_count; i++) {
			emissions.push_back(Array());
		}
		SIGNAL_CHECK(in_signal, emissions);
	}

public:
	explicit MouseSignalWatch(Object *in_watched) :
			watched(in_watched) {
		SIGNAL_WATCH(watched, SCENE_NAME(mouse_entered));
		SIGNAL_WATCH(watched, SCENE_NAME(mouse_exited));
	}
	// The destructor stops the watch, so copies are deleted and moves are not declared.
	MouseSignalWatch(const MouseSignalWatch &) = delete;
	MouseSignalWatch &operator=(const MouseSignalWatch &) = delete;
	~MouseSignalWatch() {
		SIGNAL_UNWATCH(watched, SCENE_NAME(mouse_entered));
		SIGNAL_UNWATCH(watched, SCENE_NAME(mouse_exited));
	}

	void expect(int in_entered, int in_exited) {
		expect_emissions(SCENE_NAME(mouse_entered), in_entered);
		expect_emissions(SCENE_NAME(mouse_exited), in_exited);
	}
};

// Ten controls under the root window, laid out so each rule of mouse routing
// has a place to be tried:
//
// - root
//   - source (DragSource) at the top left
//   - panel (HoverProbe)
//     - layer (Entity2D)
//       - sink (DragSink)
//   - shelf (HoverProbe)
//     - gap (Entity, not a CanvasItem)
//       - shelf_inner (HoverProbe) exactly over the shelf
//   - outer (HoverProbe)
//     - middle (HoverProbe)
//       - inner (HoverProbe)
//
// The sink lies partly over the source. The inner control starts two pixels
// to the right of the middle one, which starts two pixels right of the outer one.
struct GuiScene final {
	NodeOwner owner;
	Window *root = Stage::get_singleton()->get_root();
	DragSource *source = nullptr;
	HoverProbe *panel = nullptr;
	Entity2D *layer = nullptr;
	DragSink *sink = nullptr;
	HoverProbe *shelf = nullptr;
	Entity *gap = nullptr;
	HoverProbe *shelf_inner = nullptr;
	HoverProbe *outer = nullptr;
	HoverProbe *middle = nullptr;
	HoverProbe *inner = nullptr;

	const Point2i at_source = Point2i(5, 5);
	const Point2i at_panel = Point2i(15, 15);
	const Point2i at_sink = Point2i(25, 25);
	const Point2i at_shelf = Point2i(15, 105);
	// Over the middle control, which sits on the outer one.
	const Point2i at_middle = Point2i(13, 125);
	// Over the inner control, which sits on the middle and outer ones.
	const Point2i at_inner = Point2i(15, 125);
	const Point2i at_empty = Point2i(500, 500);
	const Point2i at_outside = Point2i(-1, -1);

	template <typename T>
	T *place(Entity *in_parent, const char *in_name, const Rect2i &in_rect) {
		T *control = owner.make<T>();
		control->set_name(in_name);
		control->set_position(in_rect.position);
		control->set_size(in_rect.size);
		control->set_focus_mode(Control::FOCUS_CLICK);
		in_parent->add_child(control);
		return control;
	}

	// Adds a small pass-through control behind a gap node. With an Entity2D as
	// the gap the control keeps its parent chain. With an Entity it does not.
	template <typename Gap>
	Control *add_relay(Entity *in_parent, const Point2i &in_position) {
		Gap *relay_gap = owner.make<Gap>();
		in_parent->add_child(relay_gap);
		Control *relay = owner.make<Control>();
		relay->set_position(in_position);
		relay->set_size(Size2i(10, 10));
		relay->set_mouse_filter(Control::MOUSE_FILTER_PASS);
		relay_gap->add_child(relay);
		return relay;
	}

	GuiScene() {
		root->gui_release_focus();
		source = place<DragSource>(root, "Source", Rect2i(0, 0, 30, 30));
		panel = place<HoverProbe>(root, "Panel", Rect2i(10, 10, 30, 30));
		layer = owner.make<Entity2D>();
		layer->set_name("Layer");
		panel->add_child(layer);
		sink = place<DragSink>(layer, "Sink", Rect2i(10, 10, 30, 30));
		shelf = place<HoverProbe>(root, "Shelf", Rect2i(10, 100, 10, 10));
		gap = owner.make<Entity>();
		gap->set_name("Gap");
		shelf->add_child(gap);
		shelf_inner = place<HoverProbe>(gap, "ShelfInner", Rect2i(10, 100, 10, 10));
		outer = place<HoverProbe>(root, "Outer", Rect2i(10, 120, 10, 10));
		middle = place<HoverProbe>(outer, "Middle", Rect2i(2, 0, 10, 10));
		inner = place<HoverProbe>(middle, "Inner", Rect2i(2, 0, 10, 10));
		move_to(at_empty);
	}

	void expect_focus(const Control *in_expected) const {
		CHECK(root->gui_get_focus_owner() == in_expected);
	}

	void expect_no_order_faults() const {
		expect_in_order({ source, panel, sink, shelf, shelf_inner, outer, middle, inner });
	}
};

TEST_CASE("[Stage][Viewport] gui_find_control returns the topmost control under a point") {
	GuiScene scene;
	CHECK(scene.root->gui_find_control(scene.at_source) == scene.source);
	CHECK(scene.root->gui_find_control(scene.at_panel) == scene.panel);
	CHECK(scene.root->gui_find_control(scene.at_sink) == scene.sink);
	// The inner control lies exactly over the shelf and wins.
	CHECK(scene.root->gui_find_control(scene.at_shelf) == scene.shelf_inner);
	CHECK(scene.root->gui_find_control(scene.at_empty) == nullptr);
}

TEST_CASE("[Stage][Viewport] gui_find_control skips hidden controls") {
	GuiScene scene;
	scene.sink->hide();
	CHECK(scene.root->gui_find_control(scene.at_sink) == scene.panel);
	scene.panel->hide();
	CHECK(scene.root->gui_find_control(scene.at_panel) == scene.source);
}

TEST_CASE("[Stage][Viewport] gui_find_control applies the transform of a parent 2D entity") {
	// The branch for a transform with a zero determinant is not covered.
	GuiScene scene;
	scene.panel->remove_child(scene.layer);
	scene.layer->set_position(Point2i(50, 50));
	scene.root->add_child(scene.layer);
	// The sink now lies at the layer position plus its own: 60 to 90.
	CHECK(scene.root->gui_find_control(Point2i(65, 65)) == scene.sink);
}

TEST_CASE("[Stage][Viewport] gui_find_control respects clipped contents") {
	GuiScene scene;
	// The sink reaches past the panel, which spans 10 to 40.
	const Point2i beyond_panel = scene.at_sink + Point2i(20, 20);
	CHECK_FALSE(scene.panel->is_clipping_contents());
	CHECK(scene.root->gui_find_control(beyond_panel) == scene.sink);

	scene.panel->set_clip_contents(true);
	CHECK(scene.root->gui_find_control(scene.at_sink) == scene.sink);
	CHECK(scene.root->gui_find_control(beyond_panel) == nullptr);
}

TEST_CASE("[Stage][Viewport] gui_find_control treats a top level control as its own root") {
	GuiScene scene;
	const Point2i beyond_panel = scene.at_sink + Point2i(20, 20);
	CHECK(scene.root->gui_find_control(beyond_panel) == scene.sink);

	// A top level sink uses its position as a window position: 10 to 40.
	scene.sink->set_as_top_level(true);
	CHECK(scene.root->gui_find_control(beyond_panel) == nullptr);
	CHECK(scene.root->gui_find_control(scene.at_panel) == scene.sink);
}

TEST_CASE("[Stage][Viewport] push_input accepts a null event") {
	GuiScene scene;
	MUTE_ERROR_PRINTING;
	scene.root->push_input(Ref<InputEvent>());
	UNMUTE_ERROR_PRINTING;
	CHECK(scene.root->gui_find_control(scene.at_source) == scene.source);
}

TEST_CASE("[Stage][Viewport] A click gives focus to the control under it") {
	GuiScene scene;
	scene.expect_focus(nullptr);
	press(scene.at_source, MouseButton::LEFT, MouseButtonMask::LEFT);
	scene.expect_focus(scene.source);
	release(scene.at_source, MouseButton::LEFT, MouseButtonMask::NONE);
	scene.expect_focus(scene.source);
}

TEST_CASE("[Stage][Viewport] A click moves focus away from the focused control") {
	GuiScene scene;
	scene.source->grab_focus();
	click_left(scene.at_sink);
	scene.expect_focus(scene.sink);
}

TEST_CASE("[Stage][Viewport] A click reaches a control behind a node that is not a CanvasItem") {
	GuiScene scene;
	click_left(scene.at_shelf);
	scene.expect_focus(scene.shelf_inner);
}

TEST_CASE("[Stage][Viewport] A click on empty space keeps the focus where it is") {
	GuiScene scene;
	click_left(scene.at_empty);
	scene.expect_focus(nullptr);

	scene.source->grab_focus();
	click_left(scene.at_empty);
	scene.expect_focus(scene.source);
}

TEST_CASE("[Stage][Viewport] A second pressed button does not take focus") {
	GuiScene scene;
	press(scene.at_source, MouseButton::LEFT, MouseButtonMask::LEFT);
	scene.expect_focus(scene.source);

	press(scene.at_panel, MouseButton::RIGHT, MouseButtonMask::LEFT | MouseButtonMask::RIGHT);
	scene.expect_focus(scene.source);
	release(scene.at_panel, MouseButton::RIGHT, MouseButtonMask::LEFT);
	scene.expect_focus(scene.source);
	release(scene.at_panel, MouseButton::LEFT, MouseButtonMask::NONE);
	scene.expect_focus(scene.source);
}

TEST_CASE("[Stage][Viewport] Only the press that starts a click moves focus") {
	GuiScene scene;
	const ButtonMask both = MouseButtonMask::LEFT | MouseButtonMask::RIGHT;

	// A right press on empty space leaves focus alone.
	press(scene.at_empty, MouseButton::RIGHT, MouseButtonMask::RIGHT);
	scene.expect_focus(nullptr);

	// A left press while the right button is held still focuses.
	press(scene.at_source, MouseButton::LEFT, both);
	scene.expect_focus(scene.source);
	release(scene.at_source, MouseButton::LEFT, MouseButtonMask::RIGHT);
	scene.expect_focus(scene.source);

	press(scene.at_panel, MouseButton::LEFT, both);
	scene.expect_focus(scene.panel);
	release(scene.at_sink, MouseButton::LEFT, MouseButtonMask::RIGHT);
	release(scene.at_sink, MouseButton::RIGHT, MouseButtonMask::NONE);
	scene.expect_focus(scene.panel);
}

TEST_CASE("[Stage][Viewport] A right click does not move focus") {
	GuiScene scene;
	scene.source->grab_focus();
	press(scene.at_sink, MouseButton::RIGHT, MouseButtonMask::RIGHT);
	release(scene.at_sink, MouseButton::RIGHT, MouseButtonMask::NONE);
	scene.expect_focus(scene.source);
}

TEST_CASE("[Stage][Viewport] A control that ignores the mouse passes the click to its parent") {
	GuiScene scene;
	scene.sink->grab_focus();
	scene.sink->set_mouse_filter(Control::MOUSE_FILTER_IGNORE);
	click_left(scene.at_sink);
	scene.expect_focus(scene.panel);
}

TEST_CASE("[Stage][Viewport] The focus mode decides whether a click focuses") {
	GuiScene scene;
	scene.shelf_inner->set_focus_mode(Control::FOCUS_NONE);
	click_left(scene.at_shelf);
	scene.expect_focus(nullptr);

	scene.shelf_inner->set_focus_mode(Control::FOCUS_CLICK);
	click_left(scene.at_shelf);
	scene.expect_focus(scene.shelf_inner);
}

TEST_CASE("[Stage][Viewport] gui_focus_changed is emitted only when focus reaches a new control") {
	GuiScene scene;
	SIGNAL_WATCH(scene.root, CACHED_NAME("gui_focus_changed"));

	Array first_emission;
	first_emission.push_back(scene.source);
	Array expected;
	expected.push_back(first_emission);

	click_left(scene.at_source);
	SIGNAL_CHECK(CACHED_NAME("gui_focus_changed"), expected);

	click_left(scene.at_source);
	CHECK(scene.source->has_focus());
	SIGNAL_CHECK_FALSE(CACHED_NAME("gui_focus_changed"));

	SIGNAL_UNWATCH(scene.root, CACHED_NAME("gui_focus_changed"));
}

TEST_CASE("[Stage][Viewport] An unfocusable passing control hands focus to its parent") {
	GuiScene scene;
	scene.sink->set_focus_mode(Control::FOCUS_NONE);
	scene.sink->set_mouse_filter(Control::MOUSE_FILTER_PASS);
	click_left(scene.at_sink + Point2i(20, 20));
	scene.expect_focus(scene.panel);

	// A root control has no parent to hand focus to, so the focus stays.
	scene.source->set_focus_mode(Control::FOCUS_NONE);
	scene.source->set_mouse_filter(Control::MOUSE_FILTER_PASS);
	click_left(scene.at_source);
	scene.expect_focus(scene.panel);
}

TEST_CASE("[Stage][Viewport] A top level node stops focus from reaching the parent") {
	GuiScene scene;
	scene.sink->set_focus_mode(Control::FOCUS_NONE);
	scene.sink->set_mouse_filter(Control::MOUSE_FILTER_PASS);
	scene.layer->set_as_top_level(true);
	click_left(scene.at_panel);
	scene.expect_focus(nullptr);

	scene.sink->set_focus_mode(Control::FOCUS_CLICK);
	click_left(scene.at_panel);
	scene.expect_focus(scene.sink);
}

TEST_CASE("[Stage][Viewport] A control that is not processing gets no mouse events") {
	GuiScene scene;
	scene.source->last_button = MouseButton::NONE;
	scene.source->set_run_mode(Entity::RUN_MODE_DISABLED);
	click_left(scene.at_source);
	CHECK((scene.source->last_button == MouseButton::NONE));

	scene.source->set_run_mode(Entity::RUN_MODE_ALWAYS);
	click_left(scene.at_source);
	CHECK((scene.source->last_button == MouseButton::LEFT));
}

TEST_CASE("[Stage][Viewport] Hover follows the mouse across controls") {
	GuiScene scene;
	expect_hovers({ { scene.source, HOVER_OUT } });

	move_to(scene.at_source);
	expect_hovers({ { scene.source, HOVER_ON_SELF } });

	// A small move inside the same control changes nothing.
	move_to(scene.at_source + Point2i(1, 1));
	expect_hovers({ { scene.source, HOVER_ON_SELF } });

	// The sink lies over the source, so the source is left.
	move_to(scene.at_sink);
	expect_hovers({ { scene.source, HOVER_OUT }, { scene.sink, HOVER_ON_SELF } });

	move_to(scene.at_empty);
	expect_hovers({ { scene.sink, HOVER_OUT } });
	scene.expect_no_order_faults();
}

TEST_CASE("[Stage][Viewport] Recursive mouse behavior decides which controls are hovered") {
	struct Row {
		Control::MouseBehaviorRecursive outer_behavior;
		Control::MouseBehaviorRecursive middle_behavior;
		Hover middle_hover;
	};
	// The rows run in order on one scene, because the behavior changes while
	// the mouse stays where it is.
	const Row rows[] = {
		{ Control::MOUSE_BEHAVIOR_INHERITED, Control::MOUSE_BEHAVIOR_INHERITED, HOVER_ON_SELF },
		{ Control::MOUSE_BEHAVIOR_ENABLED, Control::MOUSE_BEHAVIOR_INHERITED, HOVER_ON_SELF },
		{ Control::MOUSE_BEHAVIOR_DISABLED, Control::MOUSE_BEHAVIOR_INHERITED, HOVER_OUT },
		{ Control::MOUSE_BEHAVIOR_DISABLED, Control::MOUSE_BEHAVIOR_ENABLED, HOVER_ON_SELF },
		{ Control::MOUSE_BEHAVIOR_ENABLED, Control::MOUSE_BEHAVIOR_DISABLED, HOVER_OUT },
	};

	GuiScene scene;
	scene.middle->set_mouse_filter(Control::MOUSE_FILTER_PASS);
	int row_number = 0;
	for (const Row &row : rows) {
		INFO("row " << row_number++);
		scene.outer->set_mouse_behavior_recursive(row.outer_behavior);
		scene.middle->set_mouse_behavior_recursive(row.middle_behavior);
		move_to(scene.at_middle);
		expect_hovers({ { scene.middle, row.middle_hover } });
	}
}

TEST_CASE("[Stage][Viewport] Hover passes through a 2D entity between controls") {
	GuiScene scene;
	scene.sink->set_mouse_filter(Control::MOUSE_FILTER_PASS);
	expect_hovers({ { scene.panel, HOVER_OUT }, { scene.sink, HOVER_OUT } });

	move_to(scene.at_sink);
	expect_hovers({ { scene.panel, HOVER_VIA_CHILD }, { scene.sink, HOVER_ON_SELF } });

	move_to(scene.at_empty);
	expect_hovers({ { scene.panel, HOVER_OUT }, { scene.sink, HOVER_OUT } });
	scene.expect_no_order_faults();
}

TEST_CASE("[Stage][Viewport] Hover stops at a node that is not a CanvasItem") {
	GuiScene scene;
	scene.shelf_inner->set_mouse_filter(Control::MOUSE_FILTER_PASS);
	expect_hovers({ { scene.shelf, HOVER_OUT }, { scene.shelf_inner, HOVER_OUT } });

	move_to(scene.at_shelf);
	expect_hovers({ { scene.shelf, HOVER_OUT }, { scene.shelf_inner, HOVER_ON_SELF } });

	move_to(scene.at_empty);
	expect_hovers({ { scene.shelf, HOVER_OUT }, { scene.shelf_inner, HOVER_OUT } });
	scene.expect_no_order_faults();
}

TEST_CASE("[Stage][Viewport] Entering a nested control sends each signal once") {
	GuiScene scene;
	// The middle control keeps its default filter, which stops the hover.
	scene.inner->set_mouse_filter(Control::MOUSE_FILTER_PASS);
	MouseSignalWatch watch(scene.middle);

	move_to(scene.at_middle);
	expect_hovers({ { scene.outer, HOVER_OUT }, { scene.middle, HOVER_ON_SELF }, { scene.inner, HOVER_OUT } });
	watch.expect(1, 0);

	move_to(scene.at_inner);
	expect_hovers({ { scene.outer, HOVER_OUT }, { scene.middle, HOVER_VIA_CHILD }, { scene.inner, HOVER_ON_SELF } });
	watch.expect(0, 0);

	move_to(scene.at_middle);
	expect_hovers({ { scene.outer, HOVER_OUT }, { scene.middle, HOVER_ON_SELF }, { scene.inner, HOVER_OUT } });
	watch.expect(0, 0);

	move_to(scene.at_empty);
	expect_hovers({ { scene.outer, HOVER_OUT }, { scene.middle, HOVER_OUT }, { scene.inner, HOVER_OUT } });
	watch.expect(0, 1);
	scene.expect_no_order_faults();
}

TEST_CASE("[Stage][Viewport] The filter of the middle control decides how far hover reaches") {
	struct Row {
		Control::MouseFilter middle_filter;
		Hover outer_hover;
		Hover middle_hover;
	};
	const Row rows[] = {
		{ Control::MOUSE_FILTER_STOP, HOVER_OUT, HOVER_VIA_CHILD },
		{ Control::MOUSE_FILTER_PASS, HOVER_VIA_CHILD, HOVER_VIA_CHILD },
		{ Control::MOUSE_FILTER_IGNORE, HOVER_VIA_CHILD, HOVER_OUT },
	};

	for (const Row &row : rows) {
		INFO("filter " << int(row.middle_filter));
		GuiScene scene;
		scene.middle->set_mouse_filter(row.middle_filter);
		scene.inner->set_mouse_filter(Control::MOUSE_FILTER_PASS);

		move_to(scene.at_inner);
		expect_hovers({ { scene.outer, row.outer_hover }, { scene.middle, row.middle_hover }, { scene.inner, HOVER_ON_SELF } });

		move_to(scene.at_empty);
		expect_hovers({ { scene.outer, HOVER_OUT }, { scene.middle, HOVER_OUT }, { scene.inner, HOVER_OUT } });
		scene.expect_no_order_faults();
	}
}

TEST_CASE("[Stage][Viewport] A top level 2D entity hides hover from its ancestors") {
	GuiScene scene;
	scene.layer->set_as_top_level(true);
	// Keep the sink where it was, so the same points still land on it.
	scene.layer->set_position(scene.panel->get_global_position());
	scene.sink->set_mouse_filter(Control::MOUSE_FILTER_PASS);

	move_to(scene.at_sink);
	expect_hovers({ { scene.panel, HOVER_OUT }, { scene.sink, HOVER_ON_SELF } });

	move_to(scene.at_empty);
	expect_hovers({ { scene.panel, HOVER_OUT }, { scene.sink, HOVER_OUT } });
	scene.expect_no_order_faults();
}

TEST_CASE("[Stage][Viewport] A top level control hides hover from its ancestors") {
	GuiScene scene;
	scene.middle->set_as_top_level(true);
	scene.middle->set_position(scene.outer->get_global_position());
	scene.middle->set_mouse_filter(Control::MOUSE_FILTER_PASS);
	scene.inner->set_mouse_filter(Control::MOUSE_FILTER_PASS);

	move_to(scene.at_inner);
	expect_hovers({ { scene.outer, HOVER_OUT }, { scene.middle, HOVER_VIA_CHILD }, { scene.inner, HOVER_ON_SELF } });

	move_to(scene.at_empty);
	expect_hovers({ { scene.outer, HOVER_OUT }, { scene.middle, HOVER_OUT }, { scene.inner, HOVER_OUT } });
	scene.expect_no_order_faults();
}

TEST_CASE("[Stage][Viewport] Making a 2D entity top level while hovered updates its ancestors") {
	GuiScene scene;
	scene.sink->set_mouse_filter(Control::MOUSE_FILTER_PASS);

	move_to(scene.at_sink);
	expect_hovers({ { scene.panel, HOVER_VIA_CHILD }, { scene.sink, HOVER_ON_SELF } });

	scene.layer->set_as_top_level(true);
	expect_hovers({ { scene.panel, HOVER_OUT }, { scene.sink, HOVER_ON_SELF } });

	scene.layer->set_as_top_level(false);
	expect_hovers({ { scene.panel, HOVER_VIA_CHILD }, { scene.sink, HOVER_ON_SELF } });
	scene.expect_no_order_faults();
}

TEST_CASE("[Stage][Viewport] Making a control top level while hovered updates its ancestors") {
	GuiScene scene;
	scene.middle->set_mouse_filter(Control::MOUSE_FILTER_PASS);
	scene.inner->set_mouse_filter(Control::MOUSE_FILTER_PASS);
	MouseSignalWatch watch(scene.middle);

	move_to(scene.at_inner);
	expect_hovers({ { scene.outer, HOVER_VIA_CHILD }, { scene.middle, HOVER_VIA_CHILD }, { scene.inner, HOVER_ON_SELF } });
	watch.expect(1, 0);

	scene.middle->set_as_top_level(true);
	expect_hovers({ { scene.outer, HOVER_OUT }, { scene.middle, HOVER_VIA_CHILD }, { scene.inner, HOVER_ON_SELF } });
	watch.expect(0, 0);

	scene.middle->set_as_top_level(false);
	expect_hovers({ { scene.outer, HOVER_VIA_CHILD }, { scene.middle, HOVER_VIA_CHILD }, { scene.inner, HOVER_ON_SELF } });
	watch.expect(0, 0);
	scene.expect_no_order_faults();
}

TEST_CASE("[Stage][Viewport] Changing a filter to stop while hovered cuts the hover short") {
	GuiScene scene;
	scene.middle->set_mouse_filter(Control::MOUSE_FILTER_PASS);
	scene.inner->set_mouse_filter(Control::MOUSE_FILTER_PASS);
	MouseSignalWatch watch(scene.middle);

	move_to(scene.at_inner);
	expect_hovers({ { scene.outer, HOVER_VIA_CHILD }, { scene.middle, HOVER_VIA_CHILD }, { scene.inner, HOVER_ON_SELF } });
	watch.expect(1, 0);

	scene.middle->set_mouse_filter(Control::MOUSE_FILTER_STOP);
	expect_hovers({ { scene.outer, HOVER_OUT }, { scene.middle, HOVER_VIA_CHILD }, { scene.inner, HOVER_ON_SELF } });
	watch.expect(0, 0);

	scene.middle->set_mouse_filter(Control::MOUSE_FILTER_PASS);
	expect_hovers({ { scene.outer, HOVER_VIA_CHILD }, { scene.middle, HOVER_VIA_CHILD }, { scene.inner, HOVER_ON_SELF } });
	watch.expect(0, 0);
	scene.expect_no_order_faults();
}

TEST_CASE("[Stage][Viewport] Changing a filter to ignore while hovered moves the hover on") {
	GuiScene scene;
	scene.middle->set_mouse_filter(Control::MOUSE_FILTER_PASS);
	scene.inner->set_mouse_filter(Control::MOUSE_FILTER_PASS);
	MouseSignalWatch watch(scene.middle);

	move_to(scene.at_inner);
	expect_hovers({ { scene.outer, HOVER_VIA_CHILD }, { scene.middle, HOVER_VIA_CHILD }, { scene.inner, HOVER_ON_SELF } });
	watch.expect(1, 0);

	scene.middle->set_mouse_filter(Control::MOUSE_FILTER_IGNORE);
	expect_hovers({ { scene.outer, HOVER_VIA_CHILD }, { scene.middle, HOVER_OUT }, { scene.inner, HOVER_ON_SELF } });
	watch.expect(0, 1);

	scene.middle->set_mouse_filter(Control::MOUSE_FILTER_PASS);
	expect_hovers({ { scene.outer, HOVER_VIA_CHILD }, { scene.middle, HOVER_VIA_CHILD }, { scene.inner, HOVER_ON_SELF } });
	watch.expect(1, 0);

	// An ignoring inner control hands the pointer to the middle one. The
	// hover only changes once the mouse moves again.
	scene.inner->set_mouse_filter(Control::MOUSE_FILTER_IGNORE);
	move_to(scene.at_inner);
	expect_hovers({ { scene.outer, HOVER_VIA_CHILD }, { scene.middle, HOVER_ON_SELF }, { scene.inner, HOVER_OUT } });
	watch.expect(0, 0);

	scene.inner->set_mouse_filter(Control::MOUSE_FILTER_PASS);
	move_to(scene.at_inner);
	expect_hovers({ { scene.outer, HOVER_VIA_CHILD }, { scene.middle, HOVER_VIA_CHILD }, { scene.inner, HOVER_ON_SELF } });
	watch.expect(0, 0);
	scene.expect_no_order_faults();
}

TEST_CASE("[Stage][Viewport] Removing a hovered control ends its hover") {
	GuiScene scene;
	scene.middle->set_mouse_filter(Control::MOUSE_FILTER_PASS);
	scene.inner->set_mouse_filter(Control::MOUSE_FILTER_PASS);
	MouseSignalWatch watch(scene.outer);

	move_to(scene.at_inner);
	expect_hovers({ { scene.outer, HOVER_VIA_CHILD }, { scene.middle, HOVER_VIA_CHILD }, { scene.inner, HOVER_ON_SELF } });
	watch.expect(1, 0);

	scene.outer->remove_child(scene.middle);
	expect_hovers({ { scene.outer, HOVER_VIA_CHILD }, { scene.middle, HOVER_OUT }, { scene.inner, HOVER_OUT } });
	watch.expect(0, 0);

	scene.outer->add_child(scene.middle);
	move_to(scene.at_inner);
	expect_hovers({ { scene.outer, HOVER_VIA_CHILD }, { scene.middle, HOVER_VIA_CHILD }, { scene.inner, HOVER_ON_SELF } });
	watch.expect(0, 0);
	scene.expect_no_order_faults();
}

TEST_CASE("[Stage][Viewport] Hiding a hovered control ends its hover") {
	GuiScene scene;
	scene.middle->set_mouse_filter(Control::MOUSE_FILTER_PASS);
	scene.inner->set_mouse_filter(Control::MOUSE_FILTER_PASS);
	MouseSignalWatch watch(scene.outer);

	move_to(scene.at_inner);
	expect_hovers({ { scene.outer, HOVER_VIA_CHILD }, { scene.middle, HOVER_VIA_CHILD }, { scene.inner, HOVER_ON_SELF } });
	watch.expect(1, 0);

	scene.middle->hide();
	expect_hovers({ { scene.outer, HOVER_VIA_CHILD }, { scene.middle, HOVER_OUT }, { scene.inner, HOVER_OUT } });
	watch.expect(0, 0);

	scene.middle->show();
	move_to(scene.at_inner);
	expect_hovers({ { scene.outer, HOVER_VIA_CHILD }, { scene.middle, HOVER_VIA_CHILD }, { scene.inner, HOVER_ON_SELF } });
	watch.expect(0, 0);
	scene.expect_no_order_faults();
}

TEST_CASE("[Stage][Viewport] The window sends mouse signals when the mouse leaves and returns") {
	GuiScene scene;
	MouseSignalWatch watch(scene.root);

	move_to(scene.at_outside);
	watch.expect(0, 1);

	move_to(scene.at_source);
	watch.expect(1, 0);
}

TEST_CASE("[Stage][Viewport] Mouse motion only reaches controls that are processing") {
	// Tooltips are not covered, because they depend on a timer.
	GuiScene scene;
	scene.source->last_motion_at = scene.at_outside;
	scene.source->set_run_mode(Entity::RUN_MODE_DISABLED);
	move_to(scene.at_source);
	CHECK(scene.source->last_motion_at == scene.at_outside);

	scene.source->set_run_mode(Entity::RUN_MODE_ALWAYS);
	move_to(scene.at_source);
	CHECK(scene.source->last_motion_at == scene.at_source);
}

// The drag preview is not covered, because its layout is still changing.
// Native windows are not covered either. The display mock has no way to host them.
TEST_CASE("[Stage][Viewport] A drag delivers its payload to a control that accepts it") {
	GuiScene scene;
	press(scene.at_source, MouseButton::LEFT, MouseButtonMask::LEFT);
	CHECK_FALSE(scene.root->gui_is_dragging());

	move_to(scene.at_source + Point2i(DRAG_START_DISTANCE, 0), MouseButtonMask::LEFT);
	CHECK(scene.root->gui_is_dragging());

	move_to(scene.at_sink, MouseButtonMask::LEFT);
	CHECK(current_cursor() == DisplaySystemEnums::CURSOR_CAN_DROP);
	CHECK(scene.root->gui_is_dragging());
	CHECK_FALSE(scene.root->gui_is_drag_successful());

	release(scene.at_sink, MouseButton::LEFT, MouseButtonMask::NONE);
	CHECK_FALSE(scene.root->gui_is_dragging());
	CHECK(scene.root->gui_is_drag_successful());
	const StringName got = scene.sink->received;
	CHECK(got == payload_name());
}

TEST_CASE("[Stage][Viewport] A drag starts only after the mouse moves far enough") {
	struct Row {
		Point2i offset;
		bool starts;
	};
	const Row rows[] = {
		{ Point2i(DRAG_START_DISTANCE - 1, 0), false },
		{ Point2i(0, DRAG_START_DISTANCE - 1), false },
		{ Point2i(DRAG_START_DISTANCE, 0), true },
		{ Point2i(0, DRAG_START_DISTANCE), true },
	};

	for (const Row &row : rows) {
		INFO("offset " << row.offset.x << ", " << row.offset.y);
		GuiScene scene;
		press(scene.at_source, MouseButton::LEFT, MouseButtonMask::LEFT);
		move_to(scene.at_source + row.offset, MouseButtonMask::LEFT);
		CHECK(scene.root->gui_is_dragging() == row.starts);
		release(scene.at_source + row.offset, MouseButton::LEFT, MouseButtonMask::NONE);
	}
}

TEST_CASE("[Stage][Viewport] A drop on a control that refuses it fails") {
	GuiScene scene;
	begin_left_drag(scene.at_source);
	CHECK(scene.root->gui_is_dragging());

	// The source offers a payload but accepts none.
	move_to(scene.at_source, MouseButtonMask::LEFT);
	CHECK(current_cursor() == DisplaySystemEnums::CURSOR_FORBIDDEN);

	// The sink accepts drops, but not on its right half.
	const Point2i refused = scene.at_sink + Point2i(20, 0);
	move_to(refused, MouseButtonMask::LEFT);
	CHECK(current_cursor() == DisplaySystemEnums::CURSOR_FORBIDDEN);
	CHECK(scene.root->gui_is_dragging());

	release(refused, MouseButton::LEFT, MouseButtonMask::NONE);
	CHECK_FALSE(scene.root->gui_is_dragging());
	CHECK_FALSE(scene.root->gui_is_drag_successful());
	CHECK_FALSE(scene.sink->valid_drop);
}

TEST_CASE("[Stage][Viewport] A drop on empty space fails") {
	GuiScene scene;
	begin_left_drag(scene.at_source);

	move_to(scene.at_empty, MouseButtonMask::LEFT);
	CHECK(current_cursor() == DisplaySystemEnums::CURSOR_ARROW);
	CHECK(scene.root->gui_is_dragging());

	release(scene.at_empty, MouseButton::LEFT, MouseButtonMask::NONE);
	CHECK_FALSE(scene.root->gui_is_dragging());
	CHECK_FALSE(scene.root->gui_is_drag_successful());
}

TEST_CASE("[Stage][Viewport] A drop outside the window fails") {
	GuiScene scene;
	begin_left_drag(scene.at_source);

	move_to(scene.at_sink, MouseButtonMask::LEFT);
	CHECK(current_cursor() == DisplaySystemEnums::CURSOR_CAN_DROP);

	move_to(scene.at_outside, MouseButtonMask::LEFT);
	CHECK(scene.root->gui_is_dragging());

	release(scene.at_outside, MouseButton::LEFT, MouseButtonMask::NONE);
	CHECK_FALSE(scene.root->gui_is_dragging());
	CHECK_FALSE(scene.root->gui_is_drag_successful());
}

TEST_CASE("[Stage][Viewport] Only the left button starts a drag") {
	GuiScene scene;
	press(scene.at_source, MouseButton::MIDDLE, MouseButtonMask::MIDDLE);
	CHECK_FALSE(scene.root->gui_is_dragging());

	move_to(scene.at_source + Point2i(DRAG_START_DISTANCE, 0), MouseButtonMask::MIDDLE);
	CHECK_FALSE(scene.root->gui_is_dragging());
	release(scene.at_source, MouseButton::MIDDLE, MouseButtonMask::NONE);
}

TEST_CASE("[Stage][Viewport] A drag passes through 2D entities to the controls around them") {
	GuiScene scene;
	scene.add_relay<Entity2D>(scene.source, Point2i(0, 5));
	scene.add_relay<Entity2D>(scene.sink, Point2i(0, 5));
	// Both points lie on the relays, which pass the drag on to their parents.
	const Point2i on_source_relay = scene.at_source + Point2i(-2, 2);
	const Point2i on_sink_relay = scene.at_sink + Point2i(-2, 2);

	press(on_source_relay, MouseButton::LEFT, MouseButtonMask::LEFT);
	CHECK_FALSE(scene.root->gui_is_dragging());

	move_to(on_source_relay + Point2i(0, DRAG_START_DISTANCE), MouseButtonMask::LEFT);
	CHECK(scene.root->gui_is_dragging());

	move_to(on_sink_relay, MouseButtonMask::LEFT);
	CHECK(scene.root->gui_is_dragging());
	CHECK_FALSE(scene.root->gui_is_drag_successful());

	release(on_sink_relay, MouseButton::LEFT, MouseButtonMask::NONE);
	CHECK_FALSE(scene.root->gui_is_dragging());
	CHECK(scene.root->gui_is_drag_successful());
}

TEST_CASE("[Stage][Viewport] A top level control cannot hand a drag to its parent") {
	GuiScene scene;
	Control *relay = scene.add_relay<Entity2D>(scene.source, Point2i(0, 5));
	relay->set_as_top_level(true);
	const Point2i on_relay = scene.at_source + Point2i(-2, 2);

	press(on_relay, MouseButton::LEFT, MouseButtonMask::LEFT);
	CHECK_FALSE(scene.root->gui_is_dragging());

	move_to(on_relay + Point2i(0, DRAG_START_DISTANCE), MouseButtonMask::LEFT);
	CHECK_FALSE(scene.root->gui_is_dragging());
	release(scene.at_empty, MouseButton::LEFT, MouseButtonMask::NONE);
}

TEST_CASE("[Stage][Viewport] A top level control cannot pass a drop to its parent") {
	GuiScene scene;
	scene.add_relay<Entity2D>(scene.source, Point2i(0, 5));
	Control *target_relay = scene.add_relay<Entity2D>(scene.sink, Point2i(0, 5));
	target_relay->set_as_top_level(true);
	target_relay->set_position(Point2i(30, 100));
	const Point2i on_source_relay = scene.at_source + Point2i(-2, 2);
	const Point2i on_target_relay = Point2i(35, 105);

	press(on_source_relay, MouseButton::LEFT, MouseButtonMask::LEFT);
	move_to(on_source_relay + Point2i(0, DRAG_START_DISTANCE), MouseButtonMask::LEFT);
	CHECK(scene.root->gui_is_dragging());

	move_to(on_target_relay, MouseButtonMask::LEFT);
	CHECK(scene.root->gui_is_dragging());

	release(on_target_relay, MouseButton::LEFT, MouseButtonMask::NONE);
	CHECK_FALSE(scene.root->gui_is_dragging());
	CHECK_FALSE(scene.root->gui_is_drag_successful());
	CHECK_FALSE(scene.sink->valid_drop);
}

TEST_CASE("[Stage][Viewport] A drag does not start from behind a node that is not a CanvasItem") {
	GuiScene scene;
	DragSource *far_source = scene.place<DragSource>(scene.root, "FarSource", Rect2i(200, 300, 40, 40));
	scene.add_relay<Entity>(far_source, Point2i(205, 305));
	const Point2i on_relay(207, 307);

	press(on_relay, MouseButton::LEFT, MouseButtonMask::LEFT);
	move_to(on_relay + Point2i(DRAG_START_DISTANCE, 0), MouseButtonMask::LEFT);
	CHECK_FALSE(scene.root->gui_is_dragging());
	release(scene.at_empty, MouseButton::LEFT, MouseButtonMask::NONE);
}

TEST_CASE("[Stage][Viewport] A drop does not reach a sink behind a node that is not a CanvasItem") {
	GuiScene scene;
	DragSink *far_sink = scene.place<DragSink>(scene.root, "FarSink", Rect2i(200, 300, 40, 40));
	scene.add_relay<Entity>(far_sink, Point2i(205, 305));
	const Point2i on_relay(207, 307);

	begin_left_drag(scene.at_source);
	CHECK(scene.root->gui_is_dragging());

	move_to(on_relay, MouseButtonMask::LEFT);
	release(on_relay, MouseButton::LEFT, MouseButtonMask::NONE);
	CHECK_FALSE(scene.root->gui_is_dragging());
	CHECK_FALSE(scene.root->gui_is_drag_successful());
	CHECK_FALSE(far_sink->valid_drop);
}

TEST_CASE("[Stage][Viewport] A forced drag ends with a left press") {
	GuiScene scene;
	CHECK_FALSE(scene.root->gui_is_dragging());
	scene.source->force_drag(payload_name(), nullptr);
	CHECK(scene.root->gui_is_dragging());

	move_to(scene.at_sink);

	// Other buttons neither drop nor cancel.
	press(scene.at_sink, MouseButton::MIDDLE, MouseButtonMask::MIDDLE);
	release(scene.at_source, MouseButton::MIDDLE, MouseButtonMask::NONE);
	CHECK(scene.root->gui_is_dragging());

	press(scene.at_sink, MouseButton::LEFT, MouseButtonMask::LEFT);
	CHECK_FALSE(scene.root->gui_is_dragging());
	CHECK(scene.root->gui_is_drag_successful());
	release(scene.at_sink, MouseButton::LEFT, MouseButtonMask::NONE);
}

TEST_CASE("[Stage][Viewport] A forced drag is cancelled by the right button") {
	GuiScene scene;
	scene.source->force_drag(payload_name(), nullptr);
	CHECK(scene.root->gui_is_dragging());

	move_to(scene.at_sink);
	press(scene.at_sink, MouseButton::RIGHT, MouseButtonMask::RIGHT);
	CHECK_FALSE(scene.root->gui_is_dragging());
	CHECK_FALSE(scene.root->gui_is_drag_successful());
	release(scene.at_source, MouseButton::RIGHT, MouseButtonMask::NONE);
}

// The main scene plus a SubViewport and an embedded window beside it. Each of
// the two has a drag source and a sink of its own.
struct ViewportScene final {
	GuiScene main;
	SubViewportContainer *container = nullptr;
	SubViewport *view = nullptr;
	DragSource *view_source = nullptr;
	DragSink *view_sink = nullptr;
	Window *window = nullptr;
	DragSource *window_source = nullptr;
	DragSink *window_sink = nullptr;

	// The container sits at (200, 50) and the window at (50, 200). Each
	// point lies 5 pixels inside its sink or source.
	const Point2i on_view_source = Point2i(215, 65);
	const Point2i on_view_sink = Point2i(235, 85);
	const Point2i on_window_source = Point2i(65, 215);
	const Point2i on_window_sink = Point2i(85, 235);

	ViewportScene() {
		container = main.place<SubViewportContainer>(main.root, "ViewContainer", Rect2i(200, 50, 100, 100));
		view = main.owner.make<SubViewport>();
		view->set_name("View");
		view->set_embedding_subwindows(true);
		view->set_size(Size2i(100, 100));
		container->add_child(view);
		view_source = main.place<DragSource>(view, "ViewSource", Rect2i(10, 10, 10, 10));
		view_sink = main.place<DragSink>(view, "ViewSink", Rect2i(30, 30, 20, 20));

		window = main.owner.make<Window>();
		window->set_name("EmbeddedWindow");
		window->set_position(Point2i(50, 200));
		window->set_size(Size2i(100, 100));
		main.root->add_child(window);
		window_source = main.place<DragSource>(window, "WindowSource", Rect2i(10, 10, 10, 10));
		window_sink = main.place<DragSink>(window, "WindowSink", Rect2i(30, 30, 20, 20));
	}
};

TEST_CASE("[Stage][Viewport] A drag can end in a SubViewport") {
	ViewportScene scene;
	begin_left_drag(scene.main.at_source);
	CHECK(scene.main.root->gui_is_dragging());
	CHECK(scene.view_sink->during_drag);

	move_to(scene.on_view_sink, MouseButtonMask::LEFT);
	CHECK(current_cursor() == DisplaySystemEnums::CURSOR_CAN_DROP);

	release(scene.on_view_sink, MouseButton::LEFT, MouseButtonMask::NONE);
	CHECK(scene.view_sink->valid_drop);
	CHECK_FALSE(scene.view_sink->during_drag);
}

TEST_CASE("[Stage][Viewport] A drag can start in a SubViewport") {
	ViewportScene scene;
	begin_left_drag(scene.on_view_source);
	CHECK(scene.view->gui_is_dragging());
	CHECK(scene.main.sink->during_drag);

	move_to(scene.main.at_sink, MouseButtonMask::LEFT);
	CHECK(current_cursor() == DisplaySystemEnums::CURSOR_CAN_DROP);

	release(scene.main.at_sink, MouseButton::LEFT, MouseButtonMask::NONE);
	CHECK(scene.main.sink->valid_drop);
	CHECK_FALSE(scene.main.sink->during_drag);
}

TEST_CASE("[Stage][Viewport] A drag can end in an embedded window") {
	ViewportScene scene;
	begin_left_drag(scene.main.at_source);
	CHECK(scene.main.root->gui_is_dragging());
	CHECK(scene.window_sink->during_drag);

	move_to(scene.on_window_sink, MouseButtonMask::LEFT);
	CHECK(current_cursor() == DisplaySystemEnums::CURSOR_CAN_DROP);

	release(scene.on_window_sink, MouseButton::LEFT, MouseButtonMask::NONE);
	CHECK(scene.window_sink->valid_drop);
	CHECK_FALSE(scene.window_sink->during_drag);
}

TEST_CASE("[Stage][Viewport] A drag can start in an embedded window") {
	ViewportScene scene;
	begin_left_drag(scene.on_window_source);
	CHECK(scene.window->gui_is_dragging());
	CHECK(scene.main.sink->during_drag);

	move_to(scene.main.at_sink, MouseButtonMask::LEFT);
	CHECK(current_cursor() == DisplaySystemEnums::CURSOR_CAN_DROP);

	release(scene.main.at_sink, MouseButton::LEFT, MouseButtonMask::NONE);
	CHECK(scene.main.sink->valid_drop);
	CHECK_FALSE(scene.main.sink->during_drag);
}

TEST_CASE("[Stage][Viewport] A SubViewportContainer does not override the cursor of its content") {
	NodeOwner owner;
	Window *root = Stage::get_singleton()->get_root();

	// The tree is root, container, view and control, each inside the one before.
	SubViewportContainer *container = owner.make<SubViewportContainer>();
	container->set_name("SubViewportContainer");
	container->set_position(Point2i(0, 0));
	container->set_size(Size2i(100, 100));
	container->set_default_cursor_shape(Control::CURSOR_ARROW);
	root->add_child(container);

	SubViewport *view = owner.make<SubViewport>();
	view->set_name("SubViewport");
	view->set_size(Size2i(100, 100));
	container->add_child(view);

	Control *content = owner.make<Control>();
	content->set_name("Control");
	content->set_position(Point2i(0, 0));
	content->set_size(Size2i(100, 100));
	content->set_default_cursor_shape(Control::CURSOR_FORBIDDEN);
	view->add_child(content);

	move_to(Point2i(5, 5));
	CHECK(current_cursor() == DisplaySystemEnums::CURSOR_FORBIDDEN);
}

#ifndef PHYSICS_PLANAR_DISABLED

// The picking tests need a real physics system. With only the dummy present
// each of them returns before it starts.
bool has_real_physics_2d() {
	return !Object::cast_to<PhysicsSystem2DDummy>(PhysicsSystem2D::get_singleton());
}

// An area that counts how often the mouse entered and left it, and stamps
// each event with a global sequence number so tests can check the order.
class PickProbe final : public Area2D {
	ORBLIT_CLASS(PickProbe, Area2D);

	void _on_entered() {
		enter_count++;
		entered_at = ++next_stamp;
	}

	void _on_exited() {
		exit_count++;
		exited_at = ++next_stamp;
	}

	void _on_input(Entity *, Ref<InputEvent> in_event, int) {
		last_input = in_event;
	}

public:
	inline static int next_stamp = 0;
	int enter_count = 0;
	int exit_count = 0;
	int entered_at = 0;
	int exited_at = 0;
	Ref<InputEvent> last_input;

	// Signals are only declared once construction is over, so the scene connects them afterwards.
	void connect_signals() {
		connect(SCENE_NAME(mouse_entered), member_callable(this, &PickProbe::_on_entered));
		connect(SCENE_NAME(mouse_exited), member_callable(this, &PickProbe::_on_exited));
		connect(SCENE_NAME(input_event), member_callable(this, &PickProbe::_on_input));
	}

	void clear_record() {
		enter_count = 0;
		exit_count = 0;
		entered_at = 0;
		exited_at = 0;
		last_input.unref();
	}
};

// What one probe saw since the record was last cleared.
enum Seen {
	SEEN_NOTHING,
	SEEN_ENTER,
	SEEN_EXIT,
};

// Four areas with square shapes 150 pixels wide, each centered on its own
// position, in two columns:
//
// - root
//   - left_column at (0, 0)
//     - probe 0 at (0, 0)
//     - probe 1 at (0, 100)
//   - right_column at (100, 0)
//     - probe 2 at (0, 0)
//     - probe 3 at (0, 100)
//
// The picking settings of the root window are put back afterwards.
struct PickingScene final {
	NodeOwner owner;
	Window *root = Stage::get_singleton()->get_root();
	Stage *stage = Stage::get_singleton();
	const bool saved_picking = root->get_physics_object_picking();
	const bool saved_sort = root->get_physics_object_picking_sort();
	Entity2D *left_column = nullptr;
	Entity2D *right_column = nullptr;
	PickProbe *probes[4] = {};
	CollisionShape2D *colliders[4] = {};

	// All four probes. Probe 0 alone. Probes 0 and 1. Probes 0 and 2.
	const Point2i at_all = Point2i(50, 50);
	const Point2i at_first = Point2i(10, 10);
	const Point2i at_left = Point2i(10, 50);
	const Point2i at_top_row = Point2i(50, 10);
	// No probe, and a point outside the window.
	const Point2i at_far = Point2i(800, 800);
	const Point2i at_outside = Point2i(-1, -1);

	PickingScene() {
		// The stamp counter is shared by all probes, so an earlier test leaves it running.
		PickProbe::next_stamp = 0;
		root->set_physics_object_picking(true);
		move_to(at_far);
		stage->physics_process(1);

		left_column = owner.make<Entity2D>();
		right_column = owner.make<Entity2D>();
		right_column->set_position(Point2i(100, 0));

		for (int i = 0; i < 4; i++) {
			probes[i] = owner.make<PickProbe>();
			probes[i]->connect_signals();
			probes[i]->set_name("A" + itos(i));
			probes[i]->set_position(Point2i(0, i % 2 * 100));
			(i < 2 ? left_column : right_column)->add_child(probes[i]);
		}
		for (int i = 0; i < 4; i++) {
			colliders[i] = owner.make<CollisionShape2D>();
			colliders[i]->set_name("C" + itos(i));
			Ref<RectangleShape2D> shape;
			shape.instantiate();
			shape->set_size(Size2(150, 150));
			colliders[i]->set_shape(shape);
			probes[i]->add_child(colliders[i]);
		}
		root->add_child(left_column);
		root->add_child(right_column);
	}
	// The destructor puts the root window settings back, so copies are deleted and moves are not declared.
	PickingScene(const PickingScene &) = delete;
	PickingScene &operator=(const PickingScene &) = delete;
	~PickingScene() {
		root->set_physics_object_picking(saved_picking);
		root->set_physics_object_picking_sort(saved_sort);
	}

	void tick() {
		stage->physics_process(1);
	}

	void hover_at(const Point2i &in_pos) {
		move_to(in_pos);
		tick();
	}

	void clear_seen() {
		for (PickProbe *probe : probes) {
			probe->clear_record();
		}
		PickProbe::next_stamp = 0;
	}

	void expect_seen(const Seen (&in_expected)[4]) const {
		for (int i = 0; i < 4; i++) {
			INFO("probe " << i);
			CHECK(probes[i]->enter_count == (in_expected[i] == SEEN_ENTER ? 1 : 0));
			CHECK(probes[i]->exit_count == (in_expected[i] == SEEN_EXIT ? 1 : 0));
		}
	}

	// The probe listed first must have been entered first, and so on.
	void expect_entry_order(std::initializer_list<int> in_order) const {
		int stamp = 0;
		for (int index : in_order) {
			INFO("probe " << index);
			CHECK(probes[index]->entered_at == ++stamp);
		}
	}

	void expect_exit_order(std::initializer_list<int> in_order) const {
		int stamp = 0;
		for (int index : in_order) {
			INFO("probe " << index);
			CHECK(probes[index]->exited_at == ++stamp);
		}
	}
};

// The captured mouse mode branches are not covered. The display mock cannot enter that mode.
TEST_CASE("[Stage][Viewport] Picking enters and leaves areas as the mouse moves") {
	if (!has_real_physics_2d()) {
		return;
	}
	PickingScene scene;

	scene.hover_at(scene.at_all);
	scene.expect_seen({ SEEN_ENTER, SEEN_ENTER, SEEN_ENTER, SEEN_ENTER });

	scene.clear_seen();
	scene.hover_at(scene.at_left);
	scene.expect_seen({ SEEN_NOTHING, SEEN_NOTHING, SEEN_EXIT, SEEN_EXIT });

	// Leaving the window leaves every area that is still hovered.
	scene.clear_seen();
	scene.hover_at(scene.at_outside);
	scene.expect_seen({ SEEN_EXIT, SEEN_EXIT, SEEN_NOTHING, SEEN_NOTHING });
}

TEST_CASE("[Stage][Viewport] Picking follows an area that moves under a still mouse") {
	if (!has_real_physics_2d()) {
		return;
	}
	PickingScene scene;
	scene.hover_at(scene.at_all);

	scene.clear_seen();
	scene.right_column->set_position(Point2i(200, 0));
	scene.tick();
	scene.expect_seen({ SEEN_NOTHING, SEEN_NOTHING, SEEN_EXIT, SEEN_EXIT });

	scene.clear_seen();
	scene.right_column->set_position(Point2i(100, 0));
	scene.tick();
	scene.expect_seen({ SEEN_NOTHING, SEEN_NOTHING, SEEN_ENTER, SEEN_ENTER });
}

TEST_CASE("[Stage][Viewport] Picking skips an area that does not process") {
	if (!has_real_physics_2d()) {
		return;
	}
	PickingScene scene;
	scene.hover_at(scene.at_far);
	scene.clear_seen();

	scene.probes[0]->set_run_mode(Entity::RUN_MODE_DISABLED);
	scene.colliders[0]->set_run_mode(Entity::RUN_MODE_DISABLED);

	scene.hover_at(scene.at_top_row);
	scene.expect_seen({ SEEN_NOTHING, SEEN_NOTHING, SEEN_ENTER, SEEN_NOTHING });

	scene.clear_seen();
	scene.hover_at(scene.at_far);
	scene.expect_seen({ SEEN_NOTHING, SEEN_NOTHING, SEEN_EXIT, SEEN_NOTHING });
}

TEST_CASE("[Stage][Viewport] Picking uses the last of several motions in one frame") {
	if (!has_real_physics_2d()) {
		return;
	}
	PickingScene scene;

	move_to(scene.at_first);
	move_to(scene.at_first + Point2i(10, 0));
	scene.tick();
	scene.expect_seen({ SEEN_ENTER, SEEN_NOTHING, SEEN_NOTHING, SEEN_NOTHING });

	scene.clear_seen();
	move_to(scene.at_far);
	move_to(scene.at_far + Point2i(10, 10));
	scene.tick();
	scene.expect_seen({ SEEN_EXIT, SEEN_NOTHING, SEEN_NOTHING, SEEN_NOTHING });
}

TEST_CASE("[Stage][Viewport] Turning picking off stops events") {
	if (!has_real_physics_2d()) {
		return;
	}
	PickingScene scene;
	move_to(scene.at_top_row);

	scene.root->set_physics_object_picking(false);
	CHECK_FALSE(scene.root->get_physics_object_picking());
	scene.tick();
	scene.expect_seen({ SEEN_NOTHING, SEEN_NOTHING, SEEN_NOTHING, SEEN_NOTHING });

	scene.root->set_physics_object_picking(true);
	CHECK(scene.root->get_physics_object_picking());
}

TEST_CASE("[Stage][Viewport] Picking applies the transform of a CanvasLayer") {
	if (!has_real_physics_2d()) {
		return;
	}
	PickingScene scene;
	CanvasLayer *layer = scene.owner.make<CanvasLayer>();
	layer->set_rotation(Math::PI);
	layer->set_offset(Point2i(100, 100));
	scene.root->add_child(layer);

	// The layer turns its content half way round, so probes 2 and 3 move.
	scene.probes[2]->reparent(layer, false);
	scene.probes[3]->reparent(layer, false);

	scene.hover_at(scene.at_top_row);
	scene.expect_seen({ SEEN_ENTER, SEEN_NOTHING, SEEN_NOTHING, SEEN_ENTER });

	// The layer would free its children, which the scene frees as well.
	scene.probes[2]->reparent(scene.right_column, false);
	scene.probes[3]->reparent(scene.right_column, false);
}

TEST_CASE("[Stage][Viewport] Picking sort orders events by Z index") {
	if (!has_real_physics_2d()) {
		return;
	}
	PickingScene scene;
	scene.root->set_physics_object_picking_sort(true);
	CHECK(scene.root->get_physics_object_picking_sort());

	// The effective index is 10, 12 and 13 for probes 0 to 2. Probe 3 is
	// absolute, so its index is 11.
	scene.left_column->set_z_index(10);
	scene.probes[0]->set_z_index(0);
	scene.probes[1]->set_z_index(2);
	scene.right_column->set_z_index(5);
	scene.probes[2]->set_z_index(8);
	scene.probes[3]->set_z_index(11);
	scene.probes[3]->set_z_as_relative(false);

	scene.hover_at(scene.at_all);
	scene.expect_seen({ SEEN_ENTER, SEEN_ENTER, SEEN_ENTER, SEEN_ENTER });
	scene.expect_entry_order({ 2, 1, 3, 0 });

	scene.clear_seen();
	scene.hover_at(scene.at_far);
	scene.expect_seen({ SEEN_EXIT, SEEN_EXIT, SEEN_EXIT, SEEN_EXIT });
	scene.expect_exit_order({ 2, 1, 3, 0 });
}

TEST_CASE("[Stage][Viewport] Picking sort orders events by tree position") {
	if (!has_real_physics_2d()) {
		return;
	}
	PickingScene scene;
	scene.root->set_physics_object_picking_sort(true);

	// Later nodes are drawn on top, so they are picked first.
	scene.hover_at(scene.at_all);
	scene.expect_seen({ SEEN_ENTER, SEEN_ENTER, SEEN_ENTER, SEEN_ENTER });
	scene.expect_entry_order({ 3, 2, 1, 0 });

	scene.clear_seen();
	scene.hover_at(scene.at_far);
	scene.expect_seen({ SEEN_EXIT, SEEN_EXIT, SEEN_EXIT, SEEN_EXIT });
	scene.expect_exit_order({ 3, 2, 1, 0 });
}

TEST_CASE("[Stage][Viewport] A mouse button press picks the area under it") {
	if (!has_real_physics_2d()) {
		return;
	}
	PickingScene scene;

	press(scene.at_first, MouseButton::LEFT, MouseButtonMask::LEFT);
	scene.tick();
	scene.expect_seen({ SEEN_ENTER, SEEN_NOTHING, SEEN_NOTHING, SEEN_NOTHING });

	scene.clear_seen();
	release(scene.at_first, MouseButton::LEFT, MouseButtonMask::NONE);
	scene.tick();
	scene.expect_seen({ SEEN_NOTHING, SEEN_NOTHING, SEEN_NOTHING, SEEN_NOTHING });
}

TEST_CASE("[Stage][Viewport] A screen touch reaches the areas under it") {
	if (!has_real_physics_2d()) {
		return;
	}
	PickingScene scene;

	touch(scene.at_left, true);
	scene.tick();
	for (int i = 0; i < 4; i++) {
		INFO("probe " << i);
		Ref<InputEventScreenTouch> touched = scene.probes[i]->last_input;
		CHECK(touched.is_valid() == (i < 2));
	}
	touch(scene.at_left, false);
}

#endif // PHYSICS_PLANAR_DISABLED

TEST_CASE("[Stage][Viewport] An embedded window keeps its popup safe rect while it is in the tree") {
	NodeOwner owner;
	Window *root = Stage::get_singleton()->get_root();
	Window *window = owner.make<Window>();

	root->add_child(window);
	root->subwindow_set_popup_safe_rect(window, Rect2i(10, 10, 10, 10));
	CHECK_EQ(root->subwindow_get_popup_safe_rect(window), Rect2i(10, 10, 10, 10));

	root->remove_child(window);
	CHECK_EQ(root->subwindow_get_popup_safe_rect(window), Rect2i());
}

// A 100 by 100 window at the right edge of a 200 by 200 root window.
struct ClampScene final {
	RootState saved;
	NodeOwner owner;
	Window *root = Stage::get_singleton()->get_root();
	Window *window = nullptr;

	ClampScene() {
		root->set_size(Size2i(200, 200));
		root->set_embedding_subwindows(true);
		window = owner.make<Window>();
		root->add_child(window);
		window->set_size(Size2i(100, 100));
		window->set_position(Point2i(150, 0));
	}
};

TEST_CASE("[Stage][Viewport] An embedded window stays put when the embedder shrinks and clamping is off") {
	ClampScene scene;
	scene.window->set_clamp_to_embedder(false);
	CHECK_FALSE(scene.window->is_clamped_to_embedder());

	scene.root->set_size(Size2i(200, 201));
	CHECK(scene.window->get_size() == Size2i(100, 100));
	CHECK(scene.window->get_position() == Point2i(150, 0));
}

TEST_CASE("[Stage][Viewport] An embedded window moves inside the embedder when clamping is on") {
	ClampScene scene;
	const int title_height = scene.root->get_theme_constant("title_height");
	scene.window->set_clamp_to_embedder(true);
	CHECK(scene.window->is_clamped_to_embedder());

	scene.root->set_size(Size2i(200, 202));
	CHECK(scene.window->get_size() == Size2i(100, 100));
	CHECK(scene.window->get_position() == Point2i(100, title_height));
}

// A counter under the root window and a SubViewport that passes its
// shortcuts up to the root.
struct ShortcutScene final {
	RootState saved;
	NodeOwner owner;
	ShortcutCounter *counter = nullptr;
	SubViewport *child = nullptr;

	ShortcutScene() {
		Window *root = Stage::get_singleton()->get_root();
		root->set_embedding_subwindows(false);
		counter = owner.make<ShortcutCounter>();
		root->add_child(counter);
		counter->set_shortcut_input_enabled(true);
		child = owner.make<SubViewport>();
		child->set_propagate_shortcuts_to_parent(true);
		root->add_child(child);
	}
};

TEST_CASE("[Stage][Viewport] A key event from a child window reaches the parent once") {
	ShortcutScene scene;
	Ref<InputEventKey> key;
	key.instantiate();
	key->set_keycode(Key::Z);
	key->set_pressed(true);

	scene.child->push_input(key);
	CHECK(scene.counter->count == 1);
}

TEST_CASE("[Stage][Viewport] An event with no window stays in the child") {
	ShortcutScene scene;
	// Every window receives these directly, the parent included.
	Ref<InputEventShortcut> shortcut;
	shortcut.instantiate();
	scene.child->push_input(shortcut);

	Ref<InputEventJoypadButton> button;
	button.instantiate();
	button->set_pressed(true);
	scene.child->push_input(button);
	CHECK(scene.counter->count == 0);
}

} // namespace TestViewport
