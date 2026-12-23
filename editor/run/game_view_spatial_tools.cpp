/**************************************************************************/
/*  game_view_spatial_tools.cpp                                           */

#include "game_view_spatial_tools.h"

#include "core/object/callable_mp.h"
#include "core/os/keyboard.h"
#include "core/string/translation_system.h"
#include "editor/run/game_view_widgets.h"
#include "editor/settings/editor_settings.h"
#include "scene/ui/box_container.h"

void GameViewSpatialTools::_build_tools(const Entity *in_shortcut_context) {
	Ref<ButtonGroup> group;
	group.instantiate();

	single_button = GameViewWidgets::add_tool_button(get_box(), CACHED_NAME("ToolSelect"), group);
	GameViewWidgets::bind_shortcut(single_button, "spatial_editor/tool_select", in_shortcut_context);
	single_button->set_pressed(true);
	single_button->connect(SCENE_NAME(pressed), member_callable(*debugger, &GameViewDebugger::set_n3d_tool).bind(RuntimeEntitySelect::SELECT_MODE_SINGLE));

	Button *list_button = GameViewWidgets::add_tool_button(get_box(), CACHED_NAME("ListSelect"), group);
	list_button->set_tooltip_text(TTRC("Show list of selectable nodes at position clicked."));
	list_button->connect(SCENE_NAME(pressed), member_callable(*debugger, &GameViewDebugger::set_n3d_tool).bind(RuntimeEntitySelect::SELECT_MODE_LIST));
}

void GameViewSpatialTools::_build_options() {
	options = GameViewWidgets::add_dropdown(get_box(), TTRC("Selection options."));
	PopupMenu *menu = options->get_popup();
	menu->connect(SCENE_NAME(id_pressed), member_callable(this, &GameViewSpatialTools::_option_picked));
	menu->add_check_item(TTRC("Don't Select Locked Nodes"), OPTION_AVOID_LOCKED);
	menu->add_check_item(TTRC("Select Group Over Children"), OPTION_PREFER_GROUP);

	avoid_locked = EditorSettings::get_singleton()->get_project_metadata("game_view", "selection_avoid_locked", false);
	prefer_group = EditorSettings::get_singleton()->get_project_metadata("game_view", "selection_prefer_group", false);
	_show_options();

	debugger->set_selection_avoid_locked(avoid_locked);
	debugger->set_selection_prefer_group(prefer_group);
}

void GameViewSpatialTools::_option_picked(int in_option) {
	if (in_option == OPTION_AVOID_LOCKED) {
		avoid_locked = !avoid_locked;
		debugger->set_selection_avoid_locked(avoid_locked);
		EditorSettings::get_singleton()->set_project_metadata("game_view", "selection_avoid_locked", avoid_locked);
	} else if (in_option == OPTION_PREFER_GROUP) {
		prefer_group = !prefer_group;
		debugger->set_selection_prefer_group(prefer_group);
		EditorSettings::get_singleton()->set_project_metadata("game_view", "selection_prefer_group", prefer_group);
	}
	_show_options();
}

void GameViewSpatialTools::_show_options() {
	PopupMenu *menu = options->get_popup();
	menu->set_item_checked(menu->get_item_index(OPTION_AVOID_LOCKED), avoid_locked);
	menu->set_item_checked(menu->get_item_index(OPTION_PREFER_GROUP), prefer_group);
}

void GameViewSpatialTools::_notification(int in_what) {
	if (in_what == NOTIFICATION_TRANSLATION_CHANGED) {
		single_button->set_tooltip_text(vformat(TTR("%s+%s+RMB: Show list of all nodes at position clicked."), keycode_get_string((Key)KeyModifierMask::CMD_OR_CTRL), keycode_get_string((Key)KeyModifierMask::ALT)));
	}
}

GameViewSpatialTools::GameViewSpatialTools(const Ref<GameViewDebugger> &in_debugger, const Entity *in_shortcut_context) :
		debugger(in_debugger) {
	_build_tools(in_shortcut_context);
	_build_options();
}
