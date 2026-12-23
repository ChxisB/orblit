/**************************************************************************/
/*  game_view_canvas_tools.cpp                                            */

#include "game_view_canvas_tools.h"

#include "core/object/callable_mp.h"
#include "core/os/keyboard.h"
#include "core/string/translation_system.h"
#include "editor/run/game_view_widgets.h"
#include "editor/settings/editor_settings.h"
#include "editor/widgets/editor_icon_manager.h"
#include "editor/widgets/editor_toolbar_group.h"
#include "scene/ui/box_container.h"
#include "scene/ui/separator.h"

struct GameViewCanvasTool {
	CanvasItemManipulator::Tool tool;
	const char *icon;
	const char *shortcut; // Null for a tool without one.
	bool starts_block;
};

static const GameViewCanvasTool GAME_VIEW_CANVAS_TOOLS[] = {
	{ CanvasItemManipulator::TOOL_SELECT, "ToolSelect", "canvas_item_editor/select_mode", false },
	{ CanvasItemManipulator::TOOL_MOVE, "ToolMove", "canvas_item_editor/move_mode", true },
	{ CanvasItemManipulator::TOOL_ROTATE, "ToolRotate", "canvas_item_editor/rotate_mode", false },
	{ CanvasItemManipulator::TOOL_SCALE, "ToolScale", "canvas_item_editor/scale_mode", false },
	{ CanvasItemManipulator::TOOL_LIST_SELECT, "ListSelect", nullptr, true },
	{ CanvasItemManipulator::TOOL_EDIT_PIVOT, "EditPivot", nullptr, false },
	{ CanvasItemManipulator::TOOL_PAN, "ToolPan", "canvas_item_editor/pan_mode", false },
};

void GameViewCanvasTools::_build_tools(const Ref<GameViewDebugger> &in_debugger, const Entity *in_shortcut_context) {
	BoxContainer *box = EditorToolbarGroup::create(this);
	Ref<ButtonGroup> group;
	group.instantiate();

	for (const GameViewCanvasTool &spec : GAME_VIEW_CANVAS_TOOLS) {
		if (spec.starts_block) {
			VSeparator *separator = heap_new(VSeparator);
			separator->set_theme_type_variation("VSeparatorButtonGroup");
			box->add_child(separator);
		}
		Button *button = GameViewWidgets::add_tool_button(box, spec.icon, group);
		if (spec.shortcut) {
			GameViewWidgets::bind_shortcut(button, spec.shortcut, in_shortcut_context);
		}
		button->connect(SCENE_NAME(pressed), member_callable(*in_debugger, &GameViewDebugger::set_ci_tool).bind(spec.tool));
		tool_buttons[spec.tool] = button;
	}
	tool_buttons[CanvasItemManipulator::TOOL_SELECT]->set_pressed(true);
	tool_buttons[CanvasItemManipulator::TOOL_EDIT_PIVOT]->set_disabled(true);
}

void GameViewCanvasTools::_build_local_space(const Ref<GameViewDebugger> &in_debugger, const Entity *in_shortcut_context) {
	local_space_button = GameViewWidgets::add_flat_button(this, CACHED_NAME("Object"));
	local_space_button->set_toggle_mode(true);
	local_space_button->set_pressed(true);
	local_space_button->connect(SCENE_NAME(toggled), member_callable(*in_debugger, &GameViewDebugger::set_ci_local_space));
	local_space_button->set_shortcut(ED_GET_SHORTCUT("canvas_item_editor/use_local_space"));
	local_space_button->set_shortcut_context(in_shortcut_context);
}

void GameViewCanvasTools::_translate_tooltips() {
	const String alt = keycode_get_string((Key)KeyModifierMask::ALT);
	const String command = keycode_get_string((Key)KeyModifierMask::CMD_OR_CTRL);
	// Every tool can also open the list of things under the pointer.
	const String list_hint = vformat(TTR("%s+RMB: Show list of all nodes at position clicked, including locked."), alt);
	const auto describe = [&](CanvasItemManipulator::Tool in_tool, const String &in_own) {
		tool_buttons[in_tool]->set_tooltip_text(in_own.is_empty() ? list_hint : in_own + "\n" + list_hint);
	};

	describe(CanvasItemManipulator::TOOL_SELECT, vformat(TTR("%s+Drag: Rotate selected node around pivot."), command) + "\n" + vformat(TTR("%s+Drag: Move selected node."), alt) + "\n" + vformat(TTR("%s+%s+Drag: Scale selected node."), command, alt) + "\n" + TTR("V: Set selected node's pivot position."));
	describe(CanvasItemManipulator::TOOL_MOVE, String());
	describe(CanvasItemManipulator::TOOL_ROTATE, String());
	describe(CanvasItemManipulator::TOOL_SCALE, TTR("Shift: Scale proportionally."));
	describe(CanvasItemManipulator::TOOL_LIST_SELECT, TTR("Show list of selectable nodes at position clicked."));
	describe(CanvasItemManipulator::TOOL_EDIT_PIVOT, TTR("Click to change object's pivot.") + "\n" + TTR("Shift: Set temporary pivot.") + "\n" + TTR("Click this button while holding Shift to put the temporary pivot in the center of the selected nodes."));
	describe(CanvasItemManipulator::TOOL_PAN, TTR("You can also use Pan View shortcut (Space by default) to pan in any mode."));
}

void GameViewCanvasTools::_notification(int in_what) {
	if (in_what == NOTIFICATION_TRANSLATION_CHANGED) {
		_translate_tooltips();
	}
}

void GameViewCanvasTools::set_native(bool in_native) {
	tool_buttons[CanvasItemManipulator::TOOL_MOVE]->set_disabled(in_native);
	tool_buttons[CanvasItemManipulator::TOOL_ROTATE]->set_disabled(in_native);
	tool_buttons[CanvasItemManipulator::TOOL_SCALE]->set_disabled(in_native);
	local_space_button->set_disabled(in_native);
}

void GameViewCanvasTools::set_pivot_available(bool in_available) {
	tool_buttons[CanvasItemManipulator::TOOL_EDIT_PIVOT]->set_disabled(!in_available);
}

GameViewCanvasTools::GameViewCanvasTools(const Ref<GameViewDebugger> &in_debugger, const Entity *in_shortcut_context) {
	_build_tools(in_debugger, in_shortcut_context);
	add_child(heap_new(VSeparator));
	_build_local_space(in_debugger, in_shortcut_context);
}
