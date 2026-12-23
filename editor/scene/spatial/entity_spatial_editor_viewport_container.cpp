/**************************************************************************/
/*  entity_spatial_editor_viewport_container.cpp                          */

#include "core/math/math_funcs.h"
#include "core/object/callable_mp.h"
#include "editor/scene/spatial/entity_spatial_editor_plugin.h"
#include "editor/scene/spatial/entity_spatial_editor_viewport.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/split_container.h"

namespace {

SplitContainer *make_nested_split() {
	SplitContainer *split = heap_new(SplitContainer);
	split->set_drag_nested_intersections(true);
	return split;
}

} //namespace

Entity3DEditorViewportContainer::Entity3DEditorViewportContainer() {
	set_clip_contents(true);

	main_split = make_nested_split();
	first_split = make_nested_split();
	second_split = make_nested_split();
	for (SplitContainer *split : { first_split, second_split }) {
		split->set_h_size_flags(SIZE_EXPAND_FILL);
		split->set_v_size_flags(SIZE_EXPAND_FILL);
		main_split->add_child(split);
	}
	add_child(main_split);
}

void Entity3DEditorViewportContainer::_notification(int in_what) {
	const bool settings_changed = in_what == EditorSettings::NOTIFICATION_EDITOR_SETTINGS_CHANGED;
	if (settings_changed && !EditorSettings::get_singleton()->check_changed_settings_in_group("interface/touchscreen")) {
		return;
	}
	if (!settings_changed && in_what != NOTIFICATION_START) {
		return;
	}

	const bool touch_optimizations = GET_EDITOR_SETTING("interface/touchscreen/enable_touch_optimizations");
	for (SplitContainer *split : { main_split, first_split, second_split }) {
		split->set_touch_dragger_enabled(touch_optimizations);
	}
}

void Entity3DEditorViewportContainer::_update_split_drag_margin() {
	if (view != VIEW_USE_4_VIEWPORTS && view != VIEW_USE_3_VIEWPORTS) {
		return;
	}
	// The first split also holds the offset in the layout with 3 viewports.
	first_split->set_split_offset(second_split->get_split_offset());

	if (view == VIEW_USE_4_VIEWPORTS) {
		// The drag area reaches up over the first split.
		second_split->set_drag_area_margin_begin(second_split->get_size().y - get_size().y);
	}
}

Entity3DEditorViewportContainer::SplitOffsets Entity3DEditorViewportContainer::_get_split_offsets() const {
	// The main split holds the offset the first split does not use.
	const bool first_is_horizontal = !first_split->is_vertical();
	SplitOffsets offsets;
	offsets.horizontal = first_is_horizontal ? first_split->get_split_offset() : main_split->get_split_offset();
	offsets.vertical = first_is_horizontal ? main_split->get_split_offset() : first_split->get_split_offset();
	return offsets;
}

void Entity3DEditorViewportContainer::_layout_one_viewport(Entity3DEditorViewport *const *in_viewports) {
	for (int i = 1; i < 4; i++) {
		in_viewports[i]->hide();
	}
	second_split->hide();
}

void Entity3DEditorViewportContainer::_layout_two_viewports(Entity3DEditorViewport *const *in_viewports, const SplitOffsets &in_offsets) {
	in_viewports[1]->show();
	in_viewports[2]->hide();
	in_viewports[3]->hide();
	second_split->hide();

	const bool is_vertical = view == VIEW_USE_2_VIEWPORTS;
	if (first_split->is_vertical() == is_vertical) {
		return;
	}
	first_split->set_vertical(is_vertical);
	first_split->set_split_offset(is_vertical ? in_offsets.vertical : in_offsets.horizontal);
	// The offset the first split gives up is kept here for the next layout.
	main_split->set_split_offset(is_vertical ? in_offsets.horizontal : in_offsets.vertical);
}

void Entity3DEditorViewportContainer::_layout_three_viewports(Entity3DEditorViewport *const *in_viewports, const SplitOffsets &in_offsets) {
	// The default layout has two viewports at the bottom, in the second split. The alternate one has two on the left, in the first.
	const bool main_vertical = view == VIEW_USE_3_VIEWPORTS;
	const float main_offset = main_vertical ? in_offsets.vertical : in_offsets.horizontal;
	const float side_offset = main_vertical ? in_offsets.horizontal : in_offsets.vertical;

	in_viewports[1]->set_visible(!main_vertical);
	in_viewports[2]->show();
	in_viewports[3]->set_visible(main_vertical);
	second_split->show();
	main_split->set_vertical(main_vertical);
	main_split->set_split_offset(main_offset);
	first_split->set_vertical(!main_vertical);
	first_split->set_split_offset(side_offset);
	second_split->set_split_offset(side_offset);
}

void Entity3DEditorViewportContainer::_layout_four_viewports(Entity3DEditorViewport *const *in_viewports, const SplitOffsets &in_offsets) {
	for (int i = 1; i < 4; i++) {
		in_viewports[i]->show();
	}
	second_split->show();
	main_split->set_vertical(true);
	main_split->set_split_offset(in_offsets.vertical);
	first_split->set_vertical(false);
	first_split->set_split_offset(in_offsets.horizontal);
	second_split->set_split_offset(in_offsets.horizontal);

	first_split->set_dragging_enabled(false);
	_update_split_drag_margin();
}

void Entity3DEditorViewportContainer::set_view(View in_view) {
	view = in_view;

	Entity3DEditorViewport *viewports[4];
	for (uint32_t i = 0; i < 4; i++) {
		viewports[i] = Entity3DEditor::get_singleton()->get_editor_viewport(i);
		RETURN_IF_NULL(viewports[i]);
	}

	const SplitOffsets offsets = _get_split_offsets();
	viewports[0]->show();
	first_split->set_dragging_enabled(true);
	second_split->set_drag_area_margin_begin(0);

	switch (view) {
		case VIEW_USE_1_VIEWPORT:
			_layout_one_viewport(viewports);
			break;
		case VIEW_USE_2_VIEWPORTS:
		case VIEW_USE_2_VIEWPORTS_ALT:
			_layout_two_viewports(viewports, offsets);
			break;
		case VIEW_USE_3_VIEWPORTS:
		case VIEW_USE_3_VIEWPORTS_ALT:
			_layout_three_viewports(viewports, offsets);
			break;
		case VIEW_USE_4_VIEWPORTS:
			_layout_four_viewports(viewports, offsets);
			break;
	}
}

Entity3DEditorViewportContainer::View Entity3DEditorViewportContainer::get_view() {
	return view;
}

void Entity3DEditorViewportContainer::add_viewport(Entity3DEditorViewport *in_viewport, int in_index) {
	if (in_index <= 1) {
		first_split->add_child(in_viewport);
		return;
	}
	second_split->add_child(in_viewport);
	if (in_index == 3) {
		// The drag margin follows the split offset of the second split as it changes.
		in_viewport->connect(SCENE_NAME(resized), member_callable(this, &Entity3DEditorViewportContainer::_update_split_drag_margin));
	}
}

Dictionary Entity3DEditorViewportContainer::get_split_state() const {
	// Offsets are saved without the display scale, so a layout carries over between screens.
	const auto unscaled_offset = [](const SplitContainer *in_split) { return Math::round(in_split->get_split_offset() / EDSCALE); };
	Dictionary state;
	state["main"] = unscaled_offset(main_split);
	state["first"] = unscaled_offset(first_split);
	state["second"] = unscaled_offset(second_split);
	return state;
}

void Entity3DEditorViewportContainer::set_split_state(const Dictionary &in_state_arg) {
	const struct {
		const char *key;
		SplitContainer *split;
	} splits[] = { { "main", main_split }, { "first", first_split }, { "second", second_split } };
	for (const auto &entry : splits) {
		if (in_state_arg.has(entry.key)) {
			entry.split->set_split_offset(int(in_state_arg[entry.key]) * EDSCALE);
		}
	}
}
