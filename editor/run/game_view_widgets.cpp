/**************************************************************************/
/*  game_view_widgets.cpp                                                 */

#include "game_view_widgets.h"

#include "editor/settings/editor_settings.h"
#include "editor/widgets/editor_icon_manager.h"

Button *GameViewWidgets::add_flat_button(Control *in_parent, const StringName &in_icon) {
	Button *button = heap_new(Button);
	button->set_button_icon(EditorIconManager::get_icon(in_icon));
	button->set_theme_type_variation(SCENE_NAME(FlatButton));
	in_parent->add_child(button);
	return button;
}

Button *GameViewWidgets::add_tool_button(Control *in_parent, const StringName &in_icon, const Ref<ButtonGroup> &in_group) {
	Button *button = add_flat_button(in_parent, in_icon);
	button->set_toggle_mode(true);
	button->set_button_group(in_group);
	return button;
}

MenuButton *GameViewWidgets::add_dropdown(Control *in_parent, const String &in_tooltip) {
	MenuButton *button = heap_new(MenuButton);
	button->set_button_icon(EditorIconManager::get_icon(CACHED_NAME("GuiDropdown")));
	button->set_flat(false);
	button->set_theme_type_variation("FlatMenuButtonNoIconTint");
	button->set_h_size_flags(Control::SIZE_SHRINK_END);
	button->set_tooltip_text(in_tooltip);
	in_parent->add_child(button);
	return button;
}

void GameViewWidgets::bind_shortcut(Button *in_button, const String &in_shortcut, const Entity *in_context) {
	const Ref<Shortcut> shortcut = ED_GET_SHORTCUT(in_shortcut);
	if (shortcut.is_valid()) {
		in_button->set_shortcut(shortcut);
		in_button->set_shortcut_context(in_context);
	}
}
