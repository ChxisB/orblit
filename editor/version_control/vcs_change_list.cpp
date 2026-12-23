/**************************************************************************/
/*  vcs_change_list.cpp                                                   */

#include "vcs_change_list.h"

#include "core/object/callable_mp.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/version_control/vcs_widgets.h"
#include "scene/scene_string_names.h"

static Ref<Texture> vcs_editor_icon(const StringName &in_name) {
	return EditorNode::get_singleton()->get_editor_theme()->get_icon(in_name, EditorStringName(EditorIcons));
}

VCSChangeList::VCSChangeList(const String &in_title) {
	set_v_size_flags(Control::SIZE_EXPAND_FILL);
	set_h_size_flags(Control::SIZE_EXPAND_FILL);

	header = heap_new(HBoxContainer);
	add_child(header);
	vcs_widgets::add_caption(header, in_title);

	tree = heap_new(Tree);
	tree->set_select_mode(Tree::SELECT_ROW);
	tree->create_item();
	tree->set_hide_root(true);
	tree->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	tree->set_theme_type_variation("TreeSecondary");
	add_child(tree);
}

Button *VCSChangeList::add_header_button(const StringName &in_icon_name, const String &in_tooltip) {
	Button *button = heap_new(Button);
	button->set_theme_type_variation(SCENE_NAME(FlatButton));
	button->set_tooltip_text(in_tooltip);
	header->add_child(button);
	header_buttons.push_back({ button, in_icon_name });
	return button;
}

void VCSChangeList::add_row_button(const StringName &in_icon_name, RowButton in_id, const String &in_tooltip) {
	row_actions.push_back({ in_icon_name, in_id, in_tooltip });
}

void VCSChangeList::refresh_icons() {
	for (const HeaderButton &entry : header_buttons) {
		entry.button->set_button_icon(vcs_editor_icon(entry.icon_name));
	}
}

void VCSChangeList::clear_files() {
	tree->get_root()->clear_children();
}

void VCSChangeList::add_file(const String &in_path, EditorVCSInterface::ChangeType in_change, const VCSChangeStyle &in_style) {
	const VCSChangeStyle::Look look = in_style.look_of(in_change);

	TreeItem *item = tree->create_item();
	item->set_text(0, in_path + " (" + look.label + ")");
	item->set_icon(0, look.icon);
	item->set_meta(CACHED_NAME("file_path"), in_path);
	item->set_meta(CACHED_NAME("change_type"), in_change);
	item->set_custom_color(0, look.color);

	for (const RowAction &action : row_actions) {
		item->add_button(0, vcs_editor_icon(action.icon_name), action.id, false, action.tooltip);
	}
}

bool VCSChangeList::is_empty() const {
	return tree->get_root()->get_child_count() == 0;
}

String VCSChangeList::path_of(const TreeItem *in_item) {
	return in_item->get_meta(CACHED_NAME("file_path"));
}

EditorVCSInterface::ChangeType VCSChangeList::change_of(const TreeItem *in_item) {
	return EditorVCSInterface::ChangeType(int(in_item->get_meta(CACHED_NAME("change_type"))));
}
