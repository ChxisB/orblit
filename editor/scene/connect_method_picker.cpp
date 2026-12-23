/**************************************************************************/
/*  connect_method_picker.cpp                                             */

#include "connect_method_picker.h"

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/object/script_language.h"
#include "editor/editor_string_names.h"
#include "editor/scene/connections_dialog.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "scene/stage/entity.h"
#include "scene/ui/box_container.h"
#include "scene/ui/check_button.h"
#include "scene/ui/label.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/tree.h"

void ConnectMethodPicker::open() {
	popup_centered();
	search->clear();
	search->grab_focus();
}

void ConnectMethodPicker::clear_selection() {
	tree->deselect_all();
}

void ConnectMethodPicker::update_theme() {
	search->set_right_icon(get_editor_theme_icon("Search"));
}

void ConnectMethodPicker::_method_selected() {
	owner->set_dst_method(tree->get_selected()->get_metadata(0));
}

void ConnectMethodPicker::_toggled(const CheckButton *in_toggle, const String &in_metadata_key) {
	EditorSettings::get_singleton()->set_project_metadata("editor_metadata", in_metadata_key, in_toggle->is_pressed());
	refresh();
}

connection_rules::MethodFilter ConnectMethodPicker::_make_filter() const {
	connection_rules::MethodFilter filter;
	filter.search = search->get_text();
	filter.match_arguments = compatible_only->is_pressed();
	if (!filter.match_arguments) {
		return filter;
	}

	MethodInfo emitted;
	List<MethodInfo> signals;
	owner->get_source()->get_signal_list(&signals);
	for (const MethodInfo &candidate : signals) {
		if (candidate.name == owner->get_signal_name()) {
			emitted = candidate;
			break;
		}
	}
	filter.delivered = connection_rules::delivered_arguments(emitted, owner->get_unbinds(), owner->get_binds());
	return filter;
}

void ConnectMethodPicker::_add_methods(TreeItem *in_section, const List<MethodInfo> &in_methods) {
	const bool monospace = GET_EDITOR_SETTING("interface/theme/use_monospace_font_for_editor_symbols");
	const Ref<Font> font = get_theme_font(CACHED_NAME("source"), EditorStringName(EditorFonts));

	for (const MethodInfo &method : in_methods) {
		TreeItem *row = tree->create_item(in_section);
		row->set_text(0, connection_rules::signature(method));
		row->set_metadata(0, method.name);
		if (monospace) {
			row->set_custom_font(0, font);
		}
	}
}

void ConnectMethodPicker::_add_script_section(TreeItem *in_root, Entity *in_target, const connection_rules::MethodFilter &in_filter) {
	ScriptInstance *instance = in_target->get_script_instance();
	if (!instance) {
		return;
	}
	// Built-in scripts only list new methods after a reload.
	if (instance->get_script()->is_built_in()) {
		instance->get_script()->reload(true);
	}

	List<MethodInfo> all;
	instance->get_method_list(&all);
	const List<MethodInfo> methods = in_filter.apply(all);
	if (methods.is_empty()) {
		return;
	}

	TreeItem *section = tree->create_item(in_root);
	section->set_text(0, TTR("Attached Script"));
	section->set_icon(0, get_editor_theme_icon(CACHED_NAME("Script")));
	section->set_selectable(0, false);
	_add_methods(section, methods);
}

void ConnectMethodPicker::_add_class_sections(TreeItem *in_root, const StringName &in_class, const connection_rules::MethodFilter &in_filter) {
	const Color dimmed = get_theme_color(CACHED_NAME("accent_color"), EditorStringName(Editor)) * 0.7;

	StringName class_name = in_class;
	do {
		TreeItem *section = tree->create_item(in_root);
		section->set_text(0, class_name);
		const bool has_icon = has_theme_icon(class_name, EditorStringName(EditorIcons));
		section->set_icon(0, get_editor_theme_icon(has_icon ? class_name : CACHED_NAME("Entity")));
		section->set_selectable(0, false);

		List<MethodInfo> own;
		ClassRegistry::get_method_list(class_name, &own, true);
		const List<MethodInfo> methods = in_filter.apply(own);
		if (methods.is_empty()) {
			section->set_custom_color(0, dimmed);
		} else {
			_add_methods(section, methods);
		}
		class_name = ClassRegistry::get_parent_class_nocheck(class_name);
	} while (class_name != StringName());
}

void ConnectMethodPicker::refresh() {
	tree->clear();
	Entity *target = owner->get_selected_target();
	if (!target) {
		return;
	}
	const connection_rules::MethodFilter filter = _make_filter();

	TreeItem *root = tree->create_item();
	root->set_text(0, TTR("Methods"));
	root->set_selectable(0, false);

	_add_script_section(root, target, filter);
	if (!script_only->is_pressed()) {
		_add_class_sections(root, target->get_class_name(), filter);
	}
	empty_label->set_visible(root->get_first_child() == nullptr);
}

CheckButton *ConnectMethodPicker::_add_toggle(VBoxContainer *in_parent, const String &in_text, const String &in_metadata_key) {
	CheckButton *toggle = heap_new(CheckButton(in_text));
	in_parent->add_child(toggle);
	toggle->set_h_size_flags(Control::SIZE_SHRINK_END);
	toggle->set_pressed(EditorSettings::get_singleton()->get_project_metadata("editor_metadata", in_metadata_key, true));
	toggle->connect(SCENE_NAME(pressed), member_callable(this, &ConnectMethodPicker::_toggled).bind(toggle, in_metadata_key));
	return toggle;
}

ConnectMethodPicker::ConnectMethodPicker(ConnectDialog *in_owner) :
		owner(in_owner) {
	set_title(TTR("Select Method"));
	set_min_size(Vector2(400, 600) * EDSCALE);

	VBoxContainer *column = heap_new(VBoxContainer);
	add_child(column);

	search = heap_new(LineEdit);
	column->add_child(search);
	search->set_placeholder(TTR("Filter Methods"));
	search->set_accessibility_name(TTRC("Filter Methods"));
	search->set_clear_button_enabled(true);
	search->connect(SCENE_NAME(text_changed), member_callable(this, &ConnectMethodPicker::refresh).unbind(1));

	tree = heap_new(Tree);
	column->add_child(tree);
	tree->set_accessibility_name(TTRC("Methods"));
	tree->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	tree->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	tree->set_hide_root(true);
	tree->connect(SCENE_NAME(item_selected), member_callable(this, &ConnectMethodPicker::_method_selected));
	tree->connect("item_activated", member_callable((Window *)this, &Window::hide));

	empty_label = heap_new(Label(TTR("No method found matching given filters.")));
	add_child(empty_label);
	empty_label->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	empty_label->set_vertical_alignment(VERTICAL_ALIGNMENT_CENTER);
	empty_label->set_autowrap_mode(TextSystem::AUTOWRAP_WORD);

	script_only = _add_toggle(column, TTR("Script Methods Only"), "show_script_methods_only");
	compatible_only = _add_toggle(column, TTR("Compatible Methods Only"), "show_compatible_methods_only");
}
