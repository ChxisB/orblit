/**************************************************************************/
/*  animation_state_machine_editor_theme.cpp                              */

#include "core/object/class_registry.h"
#include "editor/animation/animation_state_machine_editor.h"
#include "scene/theme/theme_db.h"
#include "scene/ui/option_button.h"
#include "scene/ui/panel_container.h"

void AnimationNodeStateMachineEditor::_apply_theme_to_widgets() {
	canvas.panel->add_theme_style_override(SCENE_NAME(panel), theme_cache.panel_style);

	tools.select->set_button_icon(theme_cache.icon_select);
	tools.create->set_button_icon(theme_cache.icon_create);
	tools.connect->set_button_icon(theme_cache.icon_connect);
	tools.erase->set_button_icon(theme_cache.icon_erase);
	tools.auto_advance->set_button_icon(theme_cache.icon_play_auto);

	tools.switch_mode->clear();
	tools.switch_mode->add_icon_item(theme_cache.icon_immediate, TTR("Immediate"));
	tools.switch_mode->add_icon_item(theme_cache.icon_sync, TTR("Sync"));
	tools.switch_mode->add_icon_item(theme_cache.icon_at_end, TTR("At End"));

	tools.play_mode->clear();
	tools.play_mode->add_icon_item(theme_cache.icon_play_travel, TTR("Travel"));
	tools.play_mode->add_icon_item(theme_cache.icon_play_start, TTR("Immediate"));
}

void AnimationNodeStateMachineEditor::register_members() {
	ClassRegistry::bind_method("_update_graph", &AnimationNodeStateMachineEditor::_refresh_canvas);
	ClassRegistry::bind_method("_select_transition", &AnimationNodeStateMachineEditor::_choose_transition);

	const String icons = "EditorIcons";
	const String graph = "GraphStateMachine";

	BIND_THEME_ITEM_EXT(Theme::DATA_TYPE_ICON, AnimationNodeStateMachineEditor, icon_select, "ToolSelect", icons);
	BIND_THEME_ITEM_EXT(Theme::DATA_TYPE_ICON, AnimationNodeStateMachineEditor, icon_create, "ToolAddNode", icons);
	BIND_THEME_ITEM_EXT(Theme::DATA_TYPE_ICON, AnimationNodeStateMachineEditor, icon_connect, "ToolConnect", icons);
	BIND_THEME_ITEM_EXT(Theme::DATA_TYPE_ICON, AnimationNodeStateMachineEditor, icon_erase, "Remove", icons);
	BIND_THEME_ITEM_EXT(Theme::DATA_TYPE_ICON, AnimationNodeStateMachineEditor, icon_animation, "Animation", icons);
	BIND_THEME_ITEM_EXT(Theme::DATA_TYPE_ICON, AnimationNodeStateMachineEditor, icon_node_play, "Play", icons);
	BIND_THEME_ITEM_EXT(Theme::DATA_TYPE_ICON, AnimationNodeStateMachineEditor, icon_node_edit, "Edit", icons);

	BIND_THEME_ITEM_EXT(Theme::DATA_TYPE_ICON, AnimationNodeStateMachineEditor, icon_immediate, "TransitionImmediate", icons);
	BIND_THEME_ITEM_EXT(Theme::DATA_TYPE_ICON, AnimationNodeStateMachineEditor, icon_sync, "TransitionSync", icons);
	BIND_THEME_ITEM_EXT(Theme::DATA_TYPE_ICON, AnimationNodeStateMachineEditor, icon_at_end, "TransitionEnd", icons);

	BIND_THEME_ITEM_EXT(Theme::DATA_TYPE_ICON, AnimationNodeStateMachineEditor, icon_play_start, "Play", icons);
	BIND_THEME_ITEM_EXT(Theme::DATA_TYPE_ICON, AnimationNodeStateMachineEditor, icon_play_travel, "PlayTravel", icons);
	BIND_THEME_ITEM_EXT(Theme::DATA_TYPE_ICON, AnimationNodeStateMachineEditor, icon_play_auto, "AutoPlay", icons);

	BIND_THEME_ITEM_EXT(Theme::DATA_TYPE_ICON, AnimationNodeStateMachineEditor, arrow_icons[0], "TransitionImmediateBig", icons);
	BIND_THEME_ITEM_EXT(Theme::DATA_TYPE_ICON, AnimationNodeStateMachineEditor, arrow_icons[1], "TransitionSyncBig", icons);
	BIND_THEME_ITEM_EXT(Theme::DATA_TYPE_ICON, AnimationNodeStateMachineEditor, arrow_icons[2], "TransitionEndBig", icons);
	BIND_THEME_ITEM_EXT(Theme::DATA_TYPE_ICON, AnimationNodeStateMachineEditor, arrow_icons[3], "TransitionImmediateAutoBig", icons);
	BIND_THEME_ITEM_EXT(Theme::DATA_TYPE_ICON, AnimationNodeStateMachineEditor, arrow_icons[4], "TransitionSyncAutoBig", icons);
	BIND_THEME_ITEM_EXT(Theme::DATA_TYPE_ICON, AnimationNodeStateMachineEditor, arrow_icons[5], "TransitionEndAutoBig", icons);

	BIND_THEME_ITEM_EXT(Theme::DATA_TYPE_STYLEBOX, AnimationNodeStateMachineEditor, panel_style, "panel", graph);
	BIND_THEME_ITEM_EXT(Theme::DATA_TYPE_STYLEBOX, AnimationNodeStateMachineEditor, error_panel_style, "error_panel", graph);
	BIND_THEME_ITEM_EXT(Theme::DATA_TYPE_COLOR, AnimationNodeStateMachineEditor, error_color, "error_color", graph);

	BIND_THEME_ITEM_EXT(Theme::DATA_TYPE_STYLEBOX, AnimationNodeStateMachineEditor, frame, "node_frame", graph);
	BIND_THEME_ITEM_EXT(Theme::DATA_TYPE_STYLEBOX, AnimationNodeStateMachineEditor, frame_selected, "node_frame_selected", graph);
	BIND_THEME_ITEM_EXT(Theme::DATA_TYPE_STYLEBOX, AnimationNodeStateMachineEditor, frame_playing, "node_frame_playing", graph);
	BIND_THEME_ITEM_EXT(Theme::DATA_TYPE_STYLEBOX, AnimationNodeStateMachineEditor, frame_start, "node_frame_start", graph);
	BIND_THEME_ITEM_EXT(Theme::DATA_TYPE_STYLEBOX, AnimationNodeStateMachineEditor, frame_end, "node_frame_end", graph);

	BIND_THEME_ITEM_EXT(Theme::DATA_TYPE_FONT, AnimationNodeStateMachineEditor, title_font, "node_title_font", graph);
	BIND_THEME_ITEM_EXT(Theme::DATA_TYPE_FONT_SIZE, AnimationNodeStateMachineEditor, title_font_size, "node_title_font_size", graph);
	BIND_THEME_ITEM_EXT(Theme::DATA_TYPE_COLOR, AnimationNodeStateMachineEditor, title_color, "node_title_font_color", graph);

	BIND_THEME_ITEM_EXT(Theme::DATA_TYPE_COLOR, AnimationNodeStateMachineEditor, line_color, "transition_color", graph);
	BIND_THEME_ITEM_EXT(Theme::DATA_TYPE_COLOR, AnimationNodeStateMachineEditor, line_disabled_color, "transition_disabled_color", graph);
	BIND_THEME_ITEM_EXT(Theme::DATA_TYPE_COLOR, AnimationNodeStateMachineEditor, line_icon_color, "transition_icon_color", graph);
	BIND_THEME_ITEM_EXT(Theme::DATA_TYPE_COLOR, AnimationNodeStateMachineEditor, line_icon_disabled_color, "transition_icon_disabled_color", graph);
	BIND_THEME_ITEM_EXT(Theme::DATA_TYPE_COLOR, AnimationNodeStateMachineEditor, glow_color, "highlight_color", graph);
	BIND_THEME_ITEM_EXT(Theme::DATA_TYPE_COLOR, AnimationNodeStateMachineEditor, glow_disabled_color, "highlight_disabled_color", graph);
	BIND_THEME_ITEM_EXT(Theme::DATA_TYPE_COLOR, AnimationNodeStateMachineEditor, focus_color, "focus_color", graph);
	BIND_THEME_ITEM_EXT(Theme::DATA_TYPE_COLOR, AnimationNodeStateMachineEditor, guideline_color, "guideline_color", graph);

	BIND_THEME_ITEM_EXT(Theme::DATA_TYPE_COLOR, AnimationNodeStateMachineEditor, progress_color, "playback_color", graph);
	BIND_THEME_ITEM_EXT(Theme::DATA_TYPE_COLOR, AnimationNodeStateMachineEditor, progress_back_color, "playback_background_color", graph);
}
