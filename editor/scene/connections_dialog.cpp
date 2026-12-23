/**************************************************************************/
/*  connections_dialog.cpp                                                */

#include "connections_dialog.h"

#include "core/config/project_settings.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/object/script_language.h"
#include "editor/editor_string_names.h"
#include "editor/scene/connect_call_options.h"
#include "editor/scene/connect_method_picker.h"
#include "editor/scene/connection_rules.h"
#include "editor/scene/stage_editor.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "scene/stage/stage.h"
#include "scene/ui/button.h"
#include "scene/ui/check_button.h"
#include "scene/ui/label.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/margin_container.h"
#include "systems/display/display_system.h"

StringName ConnectDialog::generate_method_callback_name(Object *in_source, const String &in_signal_name, Object *in_target) {
	const String node_name = in_source->call("get_name");
	const String pattern = in_source == in_target
			? GET_PROJECT_SETTING("editor/naming/default_signal_callback_to_self_name")
			: GET_PROJECT_SETTING("editor/naming/default_signal_callback_name");
	return connection_rules::callback_name(node_name, in_signal_name, pattern);
}

void ConnectDialog::_show_error(const String &in_text) {
	error->set_text(in_text);
	error->popup_centered();
}

void ConnectDialog::ok_pressed() {
	const String method_name = dst_method->get_text();
	if (method_name.is_empty()) {
		_show_error(TTR("Method in target node must be specified."));
		return;
	}
	if (!TS->is_valid_identifier(method_name.strip_edges())) {
		_show_error(TTR("Method name must be a valid identifier."));
		return;
	}

	Entity *target = tree->get_selected();
	if (!target) {
		return; // Nothing selected in the tree, not an error.
	}
	// Without a script, no stub can be written for a method the node lacks.
	if (target->get_script().is_null() && !target->has_method(method_name)) {
		_show_error(TTR("Target method not found. Specify a valid method or attach a script to the target node."));
		return;
	}
	emit_signal(CACHED_NAME("connected"));
	hide();
}

void ConnectDialog::_item_activated() {
	_ok_pressed(); // From AcceptDialog.
}

void ConnectDialog::_tree_node_selected() {
	Entity *current = tree->get_selected();
	if (!current) {
		return;
	}

	const Entity *source_node = Object::cast_to<Entity>(source);
	if (source_node) {
		dst_path = source_node->get_path_to(current);
	}
	// An edited connection keeps its method name while the target changes.
	if (!edit_mode) {
		set_dst_method(generate_method_callback_name(source, signal, current));
	}
	options->set_target(current);

	picker->refresh();
	_update_warning_label();
	_update_ok_enabled();
}

void ConnectDialog::_focus_currently_connected() {
	tree->set_selected(Object::cast_to<Entity>(source));
}

void ConnectDialog::_update_ok_enabled() {
	const bool ready = tree->get_selected() && !dst_method->get_text().is_empty();
	get_ok_button()->set_disabled(!ready);
}

void ConnectDialog::_update_warning_label() {
	// A resource source has no node paths, so there is nothing to warn about.
	const Entity *source_node = Object::cast_to<Entity>(source);
	const Entity *target = source_node ? source_node->get_entity(dst_path) : nullptr;

	Ref<Script> script;
	if (target) {
		script = target->get_script();
	}
	const bool write_by_hand = script.is_valid() && !script->get_language()->can_make_function();
	if (write_by_hand) {
		warning_label->set_text(vformat(TTR("%s: Callback code won't be generated, please add it manually."), script->get_language()->get_name()));
	}
	warning_label->set_visible(write_by_hand);
}

void ConnectDialog::_post_popup() {
	member_callable((Control *)dst_method, &Control::grab_focus).call_deferred(false);
	member_callable(dst_method, &LineEdit::select_all).call_deferred();
}

void ConnectDialog::_apply_symbol_font() {
	const bool monospace = GET_EDITOR_SETTING("interface/theme/use_monospace_font_for_editor_symbols");
	const Ref<Font> font = get_theme_font(CACHED_NAME("source"), EditorStringName(EditorFonts));

	for (LineEdit *field : { from_signal, dst_method }) {
		if (monospace) {
			field->add_theme_font_override(SCENE_NAME(font), font);
		} else {
			field->remove_theme_font_override(SCENE_NAME(font));
		}
	}
}

void ConnectDialog::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
			options->edit_binds();
			[[fallthrough]];
		}
		case NOTIFICATION_THEME_CHANGED: {
			picker->update_theme();
			open_method_tree->set_button_icon(get_editor_theme_icon("Edit"));
			_apply_symbol_font();
		} break;
	}
}

void ConnectDialog::register_members() {
	ADD_SIGNAL(MethodInfo("connected"));
}

Object *ConnectDialog::get_source() const {
	return source;
}

StringName ConnectDialog::get_signal_name() const {
	return signal;
}

PackedStringArray ConnectDialog::get_signal_args() const {
	return signal_args;
}

SignalConnectionData ConnectDialog::get_source_connection_data() const {
	return source_connection_data;
}

EntityPath ConnectDialog::get_dst_path() const {
	return dst_path;
}

Entity *ConnectDialog::get_selected_target() const {
	return tree->get_selected();
}

int ConnectDialog::get_unbinds() const {
	return options->get_unbinds();
}

Vector<Variant> ConnectDialog::get_binds() const {
	return options->get_binds();
}

bool ConnectDialog::is_editing() const {
	return edit_mode;
}

SignalConnectionData ConnectDialog::build_connection(Object *in_target) const {
	SignalConnectionData connection;
	connection.source = source;
	connection.target = in_target;
	connection.signal = signal;
	connection.method = connection_rules::method_name_in(dst_method->get_text());
	connection.unbinds = options->get_unbinds();
	connection.binds = options->get_binds();
	connection.flags = CONNECT_PERSIST | options->get_flags();
	return connection;
}

void ConnectDialog::set_dst_method(const StringName &in_method) {
	dst_method->set_text(in_method);
}

void ConnectDialog::shortcut_input(const Ref<InputEvent> &in_event) {
	const Ref<InputEventKey> &key = in_event;
	if (key.is_null() || !key->is_pressed() || key->is_echo()) {
		return;
	}
	if (ED_IS_SHORTCUT("editor/open_search", in_event)) {
		filter_nodes->grab_focus();
		filter_nodes->select_all();
		filter_nodes->accept_event();
	}
}

void ConnectDialog::init(const SignalConnectionData &in_connection, const PackedStringArray &in_signal_args, bool in_edit) {
	set_hide_on_ok(false);
	source = in_connection.source;
	signal = in_connection.signal;
	signal_args = in_signal_args;

	tree->set_selected(nullptr);
	tree->set_marked(Object::cast_to<Entity>(source));
	if (in_connection.target) {
		tree->set_selected(Object::cast_to<Entity>(in_connection.target));
		set_dst_method(in_connection.method);
	}
	_update_ok_enabled();
	options->load(in_connection, in_signal_args.size());

	edit_mode = in_edit;
	source_connection_data = in_connection;
}

static void _tint_label(Label *in_label, const StringName &in_color) {
	in_label->add_theme_color_override(SCENE_NAME(font_color), in_label->get_theme_color(in_color, EditorStringName(Editor)));
}

void ConnectDialog::popup_dialog(const String &in_for_signal) {
	from_signal->set_text(in_for_signal);
	_tint_label(warning_label, CACHED_NAME("warning_color"));
	_tint_label(error_label, CACHED_NAME("error_color"));
	filter_nodes->clear();

	if (!advanced->is_pressed()) {
		_update_no_script_notice();
	}
	// The layout depends on the saved mode, which is applied once the dialog can be sized.
	if (first_popup) {
		first_popup = false;
		_advanced_pressed();
	}
	popup_centered();
}

void ConnectDialog::_update_no_script_notice() {
	error_label->set_visible(!connection_rules::first_scripted_node(get_stage()->get_edited_scene_root()));
}

void ConnectDialog::_advanced_pressed() {
	const bool full = advanced->is_pressed();
	if (!full) {
		reset_size();
	}
	connect_to_label->set_text(full ? TTR("Connect to Node:") : TTR("Connect to Script:"));
	tree->set_connect_to_script_mode(!full);
	options->set_visible(full);

	if (full) {
		error_label->hide();
	} else {
		_update_no_script_notice();
	}
	EditorSettings::get_singleton()->set_project_metadata("editor_metadata", "use_advanced_connections", full);
	popup_centered();
}

void ConnectDialog::_build_target_picker(VBoxContainer *in_column) {
	from_signal = heap_new(LineEdit);
	from_signal->set_accessibility_name(TTRC("From Signal:"));
	in_column->add_margin_child(TTR("From Signal:"), from_signal);
	from_signal->set_editable(false);

	tree = heap_new(StageEditor(false));
	tree->set_update_when_invisible(false);
	tree->set_connecting_signal(true);
	tree->set_show_enabled_subscene(true);
	tree->set_v_size_flags(Control::SIZE_FILL | Control::SIZE_EXPAND);
	tree->get_scene_tree()->connect("item_activated", member_callable(this, &ConnectDialog::_item_activated));
	tree->connect("node_selected", member_callable(this, &ConnectDialog::_tree_node_selected));
	tree->set_connect_to_script_mode(true);
	tree->get_scene_tree()->set_theme_type_variation("TreeSecondary");

	HBoxContainer *filter_row = heap_new(HBoxContainer);
	filter_nodes = heap_new(LineEdit);
	filter_row->add_child(filter_nodes);
	filter_nodes->set_h_size_flags(Control::SIZE_FILL | Control::SIZE_EXPAND);
	filter_nodes->set_placeholder(TTR("Filter Entities"));
	filter_nodes->set_accessibility_name(TTRC("Filter Entities"));
	filter_nodes->set_clear_button_enabled(true);
	filter_nodes->connect(SCENE_NAME(text_changed), member_callable(tree, &StageEditor::set_filter));

	Button *go_to_source = heap_new(Button);
	filter_row->add_child(go_to_source);
	go_to_source->set_text(TTR("Go to Source"));
	go_to_source->connect(SCENE_NAME(pressed), member_callable(this, &ConnectDialog::_focus_currently_connected));

	// The margin helper adds its label just before the margin. That label changes with the mode.
	const Entity *margin = in_column->add_margin_child(TTR("Connect to Script:"), filter_row, false);
	connect_to_label = Object::cast_to<Label>(in_column->get_child(margin->get_index() - 1));
	in_column->add_child(tree);
}

static Label *_add_notice(VBoxContainer *in_column) {
	Label *notice = heap_new(Label);
	notice->set_focus_mode(Control::FOCUS_ACCESSIBILITY);
	in_column->add_child(notice);
	notice->hide();
	return notice;
}

void ConnectDialog::_build_notices(VBoxContainer *in_column) {
	warning_label = _add_notice(in_column);
	error_label = _add_notice(in_column);
	error_label->set_text(TTR("Scene does not contain any script."));
}

void ConnectDialog::_build_method_row(VBoxContainer *in_column) {
	HBoxContainer *row = heap_new(HBoxContainer);
	in_column->add_margin_child(TTR("Receiver Method:"), row);

	dst_method = heap_new(LineEdit);
	dst_method->set_accessibility_name(TTRC("Receiver Method"));
	dst_method->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	dst_method->connect(SCENE_NAME(text_changed), member_callable(picker, &ConnectMethodPicker::clear_selection).unbind(1));
	row->add_child(dst_method);
	register_text_enter(dst_method);

	open_method_tree = heap_new(Button(TTRC("Pick")));
	row->add_child(open_method_tree);
	open_method_tree->connect(SCENE_NAME(pressed), member_callable(picker, &ConnectMethodPicker::open));
}

void ConnectDialog::_build_advanced_toggle(VBoxContainer *in_column) {
	advanced = heap_new(CheckButton(TTR("Advanced")));
	in_column->add_child(advanced);
	advanced->set_h_size_flags(Control::SIZE_SHRINK_BEGIN | Control::SIZE_EXPAND);
	advanced->set_pressed(EditorSettings::get_singleton()->get_project_metadata("editor_metadata", "use_advanced_connections", false));
	advanced->connect(SCENE_NAME(pressed), member_callable(this, &ConnectDialog::_advanced_pressed));
}

void ConnectDialog::_build_error_popup() {
	error = heap_new(AcceptDialog);
	error->set_flag(Window::FLAG_RESIZE_DISABLED, true);
	add_child(error);
	error->set_title(TTR("Cannot connect signal"));
	error->set_ok_button_text(TTR("Close"));
}

ConnectDialog::ConnectDialog() {
	set_min_size(Size2(0, 500) * EDSCALE);

	HBoxContainer *columns = heap_new(HBoxContainer);
	add_child(columns);

	VBoxContainer *left = heap_new(VBoxContainer);
	columns->add_child(left);
	left->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	left->set_custom_minimum_size(Vector2(400 * EDSCALE, 0));
	_build_target_picker(left);
	_build_notices(left);

	picker = heap_new(ConnectMethodPicker(this));
	add_child(picker);

	options = heap_new(ConnectCallOptions);
	columns->add_child(options);
	options->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	options->set_custom_minimum_size(Vector2(150 * EDSCALE, 0));
	options->hide();

	_build_method_row(left);
	_build_advanced_toggle(left);
	_build_error_popup();
	set_ok_button_text(TTR("Connect"));
}
