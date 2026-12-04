/**************************************************************************/
/*  editor_expression_evaluator.cpp                                       */

#include "editor_expression_evaluator.h"

#include "core/object/callable_mp.h"
#include "editor/debugger/editor_debugger_inspector.h"
#include "editor/debugger/script_editor_debugger.h"
#include "editor/editor_string_names.h"
#include "scene/ui/button.h"
#include "scene/ui/check_box.h"
#include "scene/ui/line_edit.h"

void EditorExpressionEvaluator::on_start() {
	expression_input->set_editable(false);
	evaluate_btn->set_disabled(true);

	if (clear_on_run_checkbox->is_pressed()) {
		inspector->clear_stack_variables();
	}
}

void EditorExpressionEvaluator::set_editor_debugger(ScriptEditorDebugger *in_editor_debugger) {
	editor_debugger = in_editor_debugger;
}

void EditorExpressionEvaluator::add_value(const Array &in_array) {
	inspector->add_stack_variable(in_array, 0);
	inspector->set_v_scroll(0);
	inspector->set_h_scroll(0);
}

void EditorExpressionEvaluator::_line_edit_gui_input(const Ref<InputEvent> &in_event) {
	if (!expression_input->is_editing()) {
		return;
	}

	const Ref<InputEventKey> k = in_event;
	if (k.is_null() || !k->is_pressed()) {
		return;
	}

	if (k->is_action_pressed("ui_up", true)) {
		int size = expression_history.size();
		if (expression_index < size - 1) {
			expression_index++;

			const String &history_text = expression_history[expression_history.size() - expression_index - 1];
			expression_input->set_text(history_text);
			expression_input->set_caret_column(history_text.size());
		}
		accept_event();
	} else if (k->is_action_pressed("ui_down", true)) {
		if (expression_index > 0) {
			expression_index--;

			const String &history_text = expression_history[expression_history.size() - expression_index - 1];
			expression_input->set_text(history_text);
			expression_input->set_caret_column(history_text.size());
		} else if (expression_index == 0) {
			expression_index = -1;
			expression_input->clear();
		}
		accept_event();
	}
}

void EditorExpressionEvaluator::_evaluate() {
	const String &expression = expression_input->get_text();
	if (expression.is_empty()) {
		return;
	}

	if (!editor_debugger->is_session_active()) {
		return;
	}

	expression_history.erase(expression);
	expression_history.push_back(expression);
	expression_index = -1;

	editor_debugger->request_remote_evaluate(expression, editor_debugger->get_stack_script_frame());

	expression_input->clear();
}

void EditorExpressionEvaluator::_clear() {
	inspector->clear_stack_variables();
}

void EditorExpressionEvaluator::_remote_object_selected(ObjectID in_id_arg) {
	editor_debugger->emit_signal(CACHED_NAME("remote_objects_requested"), Array{ in_id_arg });
}

void EditorExpressionEvaluator::_on_expression_input_changed(const String &in_expression) {
	evaluate_btn->set_disabled(in_expression.is_empty());
	expression_index = -1;
}

void EditorExpressionEvaluator::_on_debugger_breaked(bool in_breaked, bool in_can_debug) {
	expression_input->set_editable(in_breaked);
	evaluate_btn->set_disabled(!in_breaked || expression_input->get_text().is_empty());
}

void EditorExpressionEvaluator::_on_debugger_clear_execution(Ref<Script> in_stack_script) {
	expression_input->set_editable(false);
	evaluate_btn->set_disabled(true);
}

void EditorExpressionEvaluator::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_START: {
			EditorDebuggerNode::get_singleton()->connect("breaked", member_callable(this, &EditorExpressionEvaluator::_on_debugger_breaked));
			EditorDebuggerNode::get_singleton()->connect("clear_execution", member_callable(this, &EditorExpressionEvaluator::_on_debugger_clear_execution));
		} break;
		case NOTIFICATION_THEME_CHANGED: {
			expression_input->add_theme_font_override(SCENE_NAME(font), get_theme_font(CACHED_NAME("expression"), EditorStringName(EditorFonts)));
			expression_input->add_theme_font_size_override(SCENE_NAME(font_size), get_theme_font_size(CACHED_NAME("expression_size"), EditorStringName(EditorFonts)));
		} break;
	}
}

EditorExpressionEvaluator::EditorExpressionEvaluator() {
	set_h_size_flags(SIZE_EXPAND_FILL);

	HBoxContainer *hb = heap_new(HBoxContainer);
	add_child(hb);

	expression_input = heap_new(LineEdit);
	expression_input->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	expression_input->set_placeholder(TTRC("Expression to evaluate (Up/Down: Navigate history)"));
	expression_input->set_accessibility_name(TTRC("Expression to evaluate"));
	expression_input->set_clear_button_enabled(true);
	expression_input->set_keep_editing_on_text_submit(true);
	expression_input->connect(SCENE_NAME(gui_input), member_callable(this, &EditorExpressionEvaluator::_line_edit_gui_input));
	expression_input->connect(SCENE_NAME(text_submitted), member_callable(this, &EditorExpressionEvaluator::_evaluate).unbind(1));
	expression_input->connect(SCENE_NAME(text_changed), member_callable(this, &EditorExpressionEvaluator::_on_expression_input_changed));
	hb->add_child(expression_input);

	clear_on_run_checkbox = heap_new(CheckBox);
	clear_on_run_checkbox->set_h_size_flags(Control::SIZE_SHRINK_CENTER);
	clear_on_run_checkbox->set_text(TTRC("Clear on Run"));
	clear_on_run_checkbox->set_pressed(true);
	hb->add_child(clear_on_run_checkbox);

	evaluate_btn = heap_new(Button);
	evaluate_btn->set_h_size_flags(Control::SIZE_SHRINK_CENTER);
	evaluate_btn->set_text(TTRC("Evaluate"));
	evaluate_btn->connect(SCENE_NAME(pressed), member_callable(this, &EditorExpressionEvaluator::_evaluate));
	hb->add_child(evaluate_btn);

	clear_btn = heap_new(Button);
	clear_btn->set_h_size_flags(Control::SIZE_SHRINK_CENTER);
	clear_btn->set_text(TTRC("Clear"));
	clear_btn->connect(SCENE_NAME(pressed), member_callable(this, &EditorExpressionEvaluator::_clear));
	hb->add_child(clear_btn);

	inspector = heap_new(EditorDebuggerInspector);
	inspector->set_v_size_flags(SIZE_EXPAND_FILL);
	inspector->set_property_name_style(EditorPropertyNameProcessor::STYLE_RAW);
	inspector->set_read_only(true);
	inspector->connect("object_selected", member_callable(this, &EditorExpressionEvaluator::_remote_object_selected));
	inspector->set_use_filter(true);
	add_child(inspector);

	expression_input->set_editable(false);
	evaluate_btn->set_disabled(true);
}
