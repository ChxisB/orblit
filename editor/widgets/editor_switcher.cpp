/**************************************************************************/
/*  editor_switcher.cpp                                                   */

#include "editor_switcher.h"

#include "core/object/callable_mp.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/popup_menu.h"
#include "scene/ui/tab_container.h"

// The design groups the 2D and 3D screens under World and the script screen under Logic.
// A screen with no entry here shows under its own name. The dock name is not translated,
// so the table does not depend on the language.
static String _group_of(const String &in_dock_name) {
	if (in_dock_name == "2D" || in_dock_name == "3D") {
		return "World";
	}
	if (in_dock_name == "Script") {
		return "Logic";
	}
	return String();
}

String EditorSwitcher::_get_label(int in_index) const {
	const String title = tabs->get_tab_title(in_index);
	const String group = _group_of(tabs->get_tab_control(in_index)->get_name());
	return group.is_empty() ? title : vformat(U"%s \u00b7 %s", TTR(group), title);
}

void EditorSwitcher::_update_label() {
	const int current = tabs->get_current_tab();
	set_text(current < 0 ? String() : _get_label(current));
}

void EditorSwitcher::_fill_popup() {
	PopupMenu *popup = get_popup();
	popup->clear();
	for (int i = 0; i < tabs->get_tab_count(); i++) {
		if (tabs->is_tab_hidden(i)) {
			continue;
		}
		popup->add_icon_item(tabs->get_tab_icon(i), _get_label(i), i);
		popup->set_item_disabled(-1, tabs->is_tab_disabled(i));
	}
}

void EditorSwitcher::_on_id_pressed(int in_index) {
	tabs->set_current_tab(in_index);
}

void EditorSwitcher::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_THEME_CHANGED: {
			set_button_icon(get_editor_theme_icon(CACHED_NAME("GuiDropdown")));
		} break;
	}
}

EditorSwitcher::EditorSwitcher(TabContainer *in_tabs) :
		tabs(in_tabs) {
	set_theme_type_variation("HeaderSwitcher");
	set_flat(false);
	set_custom_minimum_size(Size2(240, 38) * EDSCALE);
	set_icon_alignment(HORIZONTAL_ALIGNMENT_RIGHT);
	set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	set_accessibility_name(TTRC("Main screen"));

	tabs->connect("tab_changed", member_callable(this, &EditorSwitcher::_update_label).unbind(1));
	get_popup()->connect("about_to_popup", member_callable(this, &EditorSwitcher::_fill_popup));
	get_popup()->connect(SCENE_NAME(id_pressed), member_callable(this, &EditorSwitcher::_on_id_pressed));
}
