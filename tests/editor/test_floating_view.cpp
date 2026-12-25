/**************************************************************************/
/*  test_floating_view.cpp                                                */
/**************************************************************************/

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_floating_view)

#ifdef TOOLS_ENABLED

#include "editor/widgets/floating_view.h"
#include "editor/widgets/tool_dock.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "scene/ui/box_container.h"
#include "scene/ui/panel.h"
#include "scene/ui/panel_container.h"

namespace TestFloatingView {

static void settle() {
	for (int i = 0; i < 3; i++) {
		MessageQueue::get_singleton()->flush();
		Stage::get_singleton()->process(0);
	}
}

// A header over a dock and an island, with the view's place inside the island.
struct Editor {
	Control *base = heap_new(Control);
	Control *layer = heap_new(Control);
	Panel *header = heap_new(Panel);
	Panel *dock = heap_new(Panel);
	PanelContainer *island = heap_new(PanelContainer);
	Panel *ring = heap_new(Panel);
	Control *content = heap_new(Control);
	ToolDock *view = heap_new(ToolDock);
	FloatingView *slot = nullptr;

	Editor() {
		Stage::get_singleton()->get_root()->add_child(base);
		base->set_size(Size2(800, 600));

		layer->set_mouse_filter(Control::MOUSE_FILTER_IGNORE);
		base->add_child(layer);
		layer->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);

		VBoxContainer *chrome = heap_new(VBoxContainer);
		base->add_child(chrome);
		chrome->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);

		header->set_custom_minimum_size(Size2(0, 40));
		chrome->add_child(header);
		HBoxContainer *row = heap_new(HBoxContainer);
		row->set_v_size_flags(Control::SIZE_EXPAND_FILL);
		chrome->add_child(row);
		dock->set_custom_minimum_size(Size2(200, 0));
		row->add_child(dock);
		island->set_h_size_flags(Control::SIZE_EXPAND_FILL);
		row->add_child(island);

		view->set_content(content);
		slot = heap_new(FloatingView(view));
		island->add_child(slot);
		island->add_child(ring);
		slot->hide_while_floating(ring);
		slot->float_over(layer);
		settle();
	}

	Control *at(const Control *in_control) const {
		return Stage::get_singleton()->get_root()->gui_find_control(in_control->get_global_rect().get_center());
	}

	~Editor() { heap_delete(base); }
};

TEST_CASE("[Stage][Editor] A floating view fills the window behind the panels") {
	Editor editor;

	SUBCASE("the view leaves its place for the layer and fills it") {
		CHECK(editor.view->get_parent() == editor.layer);
		CHECK(editor.view->get_global_rect() == editor.layer->get_global_rect());
		CHECK(editor.content->get_size() == Size2(800, 600));
	}

	SUBCASE("the view keeps its own items inside its place") {
		const Rect2 place = editor.slot->get_global_rect();
		CHECK(editor.view->get_margin(SIDE_LEFT) == int(place.position.x));
		CHECK(editor.view->get_margin(SIDE_TOP) == int(place.position.y));
		CHECK(editor.view->get_margin(SIDE_RIGHT) == int(800 - place.get_end().x));
	}

	SUBCASE("a click in the gap reaches the view and a click on a panel does not") {
		CHECK(editor.at(editor.slot) == editor.content);
		CHECK(editor.at(editor.dock) == editor.dock);
		CHECK(editor.at(editor.header) == editor.header);
	}

	SUBCASE("the containers over the view stop drawing") {
		CHECK(editor.island->get_self_modulate().a == 0);
		CHECK(editor.island->get_mouse_filter() == Control::MOUSE_FILTER_IGNORE);
		CHECK_FALSE(editor.ring->is_visible());
	}

	SUBCASE("a view that does not fill goes back to its place") {
		editor.slot->set_fill(false);
		settle();
		CHECK(editor.view->get_parent() == editor.slot);
		CHECK(editor.view->get_global_rect() == editor.slot->get_global_rect());
		CHECK(editor.view->get_margin(SIDE_LEFT) == 0);
		CHECK(editor.island->get_self_modulate().a == 1);
		CHECK(editor.island->get_mouse_filter() == Control::MOUSE_FILTER_STOP);
		CHECK(editor.ring->is_visible());
	}

	SUBCASE("focus stays in the view when it moves") {
		editor.content->set_focus_mode(Control::FOCUS_ALL);
		editor.content->grab_focus();
		editor.slot->set_fill(false);
		settle();
		CHECK(editor.content->has_focus());
		editor.slot->set_fill(true);
		settle();
		CHECK(editor.content->has_focus());
	}

	SUBCASE("a place out of sight hides the view and the chrome draws again") {
		editor.island->hide();
		settle();
		CHECK_FALSE(editor.view->is_visible_in_stage());
		CHECK(editor.island->get_self_modulate().a == 1);
		editor.island->show();
		settle();
		CHECK(editor.view->is_visible_in_stage());
		CHECK(editor.island->get_self_modulate().a == 0);
	}

	SUBCASE("the place keeps the view's minimum size") {
		editor.content->set_custom_minimum_size(Size2(300, 200));
		settle();
		CHECK(editor.slot->get_combined_minimum_size() == Size2(300, 200));
	}
}

} // namespace TestFloatingView

#endif // TOOLS_ENABLED
