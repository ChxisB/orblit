/**************************************************************************/
/*  editor_panel_menu.cpp                                                 */
/**************************************************************************/

#include "editor_panel_menu.h"

#include "core/object/callable_mp.h"
#include "scene/scene_string_names.h"
#include "scene/ui/popup_menu.h"

void EditorPanelMenu::_panel_picked(int in_id) {
	// A submenu a caller adds has no panel of its own.
	if (in_id >= panels.size()) {
		return;
	}
	const bool open = !panels[in_id]->is_visible();
	for (int i = 0; i < panels.size(); i++) {
		panels[i]->set_visible(open && i == in_id);
	}
}

// Panels can be shut from elsewhere, so the ticks are read when the menu opens.
void EditorPanelMenu::_tick_open_panel() {
	PopupMenu *popup = get_popup();
	for (int i = 0; i < panels.size(); i++) {
		popup->set_item_checked(popup->get_item_index(i), panels[i]->is_visible());
	}
}

void EditorPanelMenu::_notification(int in_what) {
	if (in_what == NOTIFICATION_THEME_CHANGED) {
		set_button_icon(get_editor_theme_icon(CACHED_NAME("GuiTabMenuHl")));
	}
}

void EditorPanelMenu::add_panel(const String &in_name, Control *in_panel, const Ref<Shortcut> &in_shortcut) {
	PopupMenu *popup = get_popup();
	popup->add_check_item(in_name, panels.size());
	popup->set_item_shortcut(popup->get_item_count() - 1, in_shortcut);
	panels.push_back(in_panel);
}

EditorPanelMenu::EditorPanelMenu() {
	set_flat(false);
	set_theme_type_variation("HeaderPanelButton");
	set_focus_mode(FOCUS_ACCESSIBILITY);
	set_tooltip_text(TTRC("Side panels and Movie Maker mode."));
	set_accessibility_name(TTRC("More"));

	PopupMenu *popup = get_popup();
	popup->connect(SCENE_NAME(id_pressed), member_callable(this, &EditorPanelMenu::_panel_picked));
	popup->connect("about_to_popup", member_callable(this, &EditorPanelMenu::_tick_open_panel));
}
