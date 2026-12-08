/**************************************************************************/
/*  editor_toolbar_group.cpp                                              */

#include "editor/widgets/editor_toolbar_group.h"

#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/box_container.h"

EditorToolbarGroup::EditorToolbarGroup() {
	set_theme_type_variation("PanelContainerButtonGroup");
	set_v_size_flags(Control::SizeFlags::SIZE_SHRINK_CENTER);

	box = heap_new(BoxContainer);
	box->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
	add_child(box);
}

BoxContainer *EditorToolbarGroup::create(Control *in_parent) {
	EditorToolbarGroup *group = heap_new(EditorToolbarGroup);
	in_parent->add_child(group);

	return group->get_box();
}

void EditorToolbarGroup::set_vertical(bool in_vertical) {
	vertical = in_vertical;
	box->set_vertical(vertical);
	set_h_size_flags(vertical ? SIZE_SHRINK_CENTER : SIZE_FILL);
	set_v_size_flags(vertical ? SIZE_FILL : SIZE_SHRINK_CENTER);
	// Sizes read the theme, which a group outside the stage has not got. Entering the stage fits it.
	if (is_inside_stage()) {
		_fit_thickness();
	}
}

void EditorToolbarGroup::_fit_thickness() {
	// 32 roughly matches the height of the toolbars prior to the toolbar redesign.
	// The default font size of the editor is 14,
	// and the default base spacing * 2 is 8,
	// thus adding 10 will give us the minimum of 32.
	// which allows increased font sizes to scale the toolbar.
	const int font_size = get_theme_default_font_size();
	int padding = int(GET_EDITOR_SETTING("interface/theme/base_spacing")) * 2;
	const int thickness = MAX(32 * EDSCALE, font_size + (padding + 10) * EDSCALE);
	// A horizontal group has one fixed height so wrapped rows line up. A vertical group only gets
	// a least width, because a tool with a label is wider than a plain button.
	set_custom_minimum_size(vertical ? Size2(thickness, -1) : Size2(-1, thickness));
	set_custom_maximum_size(vertical ? Size2(-1, -1) : Size2(-1, thickness));
}

void EditorToolbarGroup::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_THEME_CHANGED: {
			_fit_thickness();
		} break;
	}
}
