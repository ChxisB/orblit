/**************************************************************************/
/*  stage_dialog.cpp                                                      */

#include "editor/scene/stage_dialog.h"

#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/object/script_language.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/scene/stage_editor.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/filter_line_edit.h"
#include "scene/ui/check_button.h"
#include "scene/ui/flow_container.h"
#include "scene/ui/margin_container.h"
#include "scene/ui/texture_rect.h"

void StageDialog::popup_scenetree_dialog(Entity *in_selected_node, Entity *in_marked_node, bool in_marked_node_selectable, bool in_marked_node_children_selectable) {
	tree->set_marked(in_marked_node, in_marked_node_selectable, in_marked_node_children_selectable);
	tree->set_selected(in_selected_node);
	popup_centered_clamped(Size2(350, 700) * EDSCALE);
}

void StageDialog::set_valid_types(const Vector<StringName> &in_valid) {
	if (allowed_types_hbox) {
		allowed_types_hbox->queue_destroy();
		allowed_types_hbox = nullptr;
		valid_type_icons.clear();
	}

	tree->set_valid_types(in_valid);
	if (!in_valid.is_empty()) {
		_build_allowed_types(in_valid);
	}
}

// A line above the filter that names the allowed types.
void StageDialog::_build_allowed_types(const Vector<StringName> &in_valid) {
	allowed_types_hbox = heap_new(HBoxContainer);
	content->add_child(allowed_types_hbox);
	content->move_child(allowed_types_hbox, 0);
	allowed_types_hbox->add_child(heap_new(Label(TTRC("Allowed:"))));

	HFlowContainer *flow = heap_new(HFlowContainer);
	allowed_types_hbox->add_child(flow);
	flow->set_h_size_flags(Control::SIZE_EXPAND_FILL);

	for (const StringName &type : in_valid) {
		_add_allowed_type(flow, type);
	}

	show_all_nodes->show();
	if (is_inside_stage()) {
		_update_valid_type_icons();
	}
}

void StageDialog::_add_allowed_type(Control *in_parent, const StringName &in_type) {
	// A type is a class name or the path of a script, so a path gets the script's file name and icon.
	String name = in_type;
	Ref<Texture2D> icon = EditorNode::get_singleton()->get_class_icon(in_type);
	if (icon.is_null() && ResourceLoader::exists(in_type, "Script")) {
		const Ref<Script> script = ResourceLoader::load(in_type);
		if (script.is_valid()) {
			name = name.get_file();
			icon = EditorNode::get_singleton()->get_object_icon(script.ptr());
		}
	}

	HBoxContainer *entry = heap_new(HBoxContainer);
	in_parent->add_child(entry);

	TextureRect *picture = heap_new(TextureRect);
	entry->add_child(picture);
	picture->set_expand_mode(TextureRect::EXPAND_IGNORE_SIZE);
	picture->set_stretch_mode(TextureRect::STRETCH_KEEP_ASPECT_CENTERED);
	// Kept until the theme is known, which sets the size of the picture.
	picture->set_meta("icon", icon);
	valid_type_icons.push_back(picture);

	Label *caption = heap_new(Label);
	entry->add_child(caption);
	caption->set_focus_mode(Control::FOCUS_ACCESSIBILITY);
	caption->set_text(name);
	caption->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
}

void StageDialog::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_VISIBILITY_CHANGED: {
			if (is_visible()) {
				tree->update_tree();
				// Typing filters at once.
				member_callable((Control *)filter, &Control::grab_focus).call_deferred(false);
			}
		} break;

		case NOTIFICATION_ENTER_STAGE: {
			connect(SCENE_NAME(confirmed), member_callable(this, &StageDialog::_select));
		} break;

		case NOTIFICATION_THEME_CHANGED: {
			_update_valid_type_icons();
		} break;

		case NOTIFICATION_EXIT_STAGE: {
			disconnect(SCENE_NAME(confirmed), member_callable(this, &StageDialog::_select));
		} break;
	}
}

void StageDialog::_update_valid_type_icons() {
	for (TextureRect *picture : valid_type_icons) {
		picture->set_custom_minimum_size(Vector2(get_theme_constant(CACHED_NAME("class_icon_size"), EditorStringName(Editor)), 0));
		picture->set_texture(picture->get_meta("icon"));
	}
}

void StageDialog::_show_all_nodes_changed(bool in_button_pressed) {
	EditorSettings::get_singleton()->set_project_metadata("editor_metadata", "show_all_nodes_for_node_selection", in_button_pressed);
	tree->set_show_all_nodes(in_button_pressed);
}

void StageDialog::_filter_changed(const String &in_filter) {
	tree->set_filter(in_filter);
}

void StageDialog::_selected_changed() {
	get_ok_button()->set_disabled(!tree->get_selected());
}

void StageDialog::_select() {
	if (tree->get_selected()) {
		// A listener may open another dialog, so this one has to be gone first.
		hide();
		emit_signal(CACHED_NAME("selected"), tree->get_selected()->get_path());
	}
}

void StageDialog::_cancel() {
	hide();
}

void StageDialog::register_members() {
	ClassRegistry::bind_method("_cancel", &StageDialog::_cancel);

	ADD_SIGNAL(MethodInfo("selected", PropertyInfo(Variant::ENTITY_PATH, "path")));
}

LineEdit *StageDialog::get_filter_line_edit() {
	return filter;
}

void StageDialog::_build_filter_row() {
	HBoxContainer *row = heap_new(HBoxContainer);
	content->add_child(row);

	filter = heap_new(FilterLineEdit);
	filter->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	filter->set_placeholder(TTRC("Filter Entities"));
	filter->add_theme_constant_override("minimum_character_width", 0);
	filter->connect(SCENE_NAME(text_changed), member_callable(this, &StageDialog::_filter_changed));
	register_text_enter(filter);
	row->add_child(filter);

	show_all_nodes = heap_new(CheckButton);
	show_all_nodes->set_text(TTRC("Show All"));
	show_all_nodes->connect(SCENE_NAME(toggled), member_callable(this, &StageDialog::_show_all_nodes_changed));
	show_all_nodes->set_h_size_flags(Control::SIZE_SHRINK_BEGIN);
	show_all_nodes->hide();
	row->add_child(show_all_nodes);
}

void StageDialog::_build_tree(Control *in_parent) {
	tree = heap_new(StageEditor(false, false, true));
	filter->set_forward_control(tree->get_scene_tree());
	tree->set_update_when_invisible(false);
	tree->get_scene_tree()->set_scroll_hint_mode(Tree::SCROLL_HINT_MODE_BOTH);
	tree->get_scene_tree()->connect("item_activated", member_callable(this, &StageDialog::_select));
	// The stored choice reaches the tree only once it exists. Setting it before the tree is added
	// avoids filtering twice.
	show_all_nodes->set_pressed(EditorSettings::get_singleton()->get_project_metadata("editor_metadata", "show_all_nodes_for_node_selection", false));
	in_parent->add_child(tree);
}

StageDialog::StageDialog() {
	set_title(TTRC("Select a Node"));
	content = heap_new(VBoxContainer);
	add_child(content);
	_build_filter_row();

	MarginContainer *frame = heap_new(MarginContainer);
	frame->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	frame->set_theme_type_variation("NoBorderHorizontalWindow");
	content->add_child(frame);
	_build_tree(frame);

	get_ok_button()->set_disabled(!tree->get_selected());
	tree->connect("node_selected", member_callable(this, &StageDialog::_selected_changed));
}
