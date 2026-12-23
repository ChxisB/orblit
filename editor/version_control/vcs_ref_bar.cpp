/**************************************************************************/
/*  vcs_ref_bar.cpp                                                       */

#include "vcs_ref_bar.h"

#include "core/object/callable_mp.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "scene/scene_string_names.h"

static Ref<Texture> vcs_ref_icon(const StringName &in_name) {
	return EditorNode::get_singleton()->get_editor_theme()->get_icon(in_name, EditorStringName(EditorIcons));
}

// Fills a removal submenu with the names its picker lists.
static void vcs_copy_refs(const OptionButton *in_from, PopupMenu *out_to, const StringName &in_icon) {
	out_to->clear();
	for (int i = 0; i < in_from->get_item_count(); i++) {
		out_to->add_icon_item(vcs_ref_icon(in_icon), in_from->get_item_text(in_from->get_item_id(i)));
	}
	out_to->update_canvas_items();
}

VCSRefBar::VCSRefBar() {
	set_h_size_flags(Control::SIZE_EXPAND_FILL);
	set_v_size_flags(Control::SIZE_FILL);

	branch_select = _add_ref_select(TTR("Branches"));
	remote_select = _add_ref_select(TTR("Remotes"));
	fetch_button = _add_flat_button(TTR("Fetch"));
	pull_button = _add_flat_button(TTR("Pull"));
	push_button = _add_flat_button(TTR("Push"));
	_build_dialogs();
	_build_extra_options();
}

OptionButton *VCSRefBar::_add_ref_select(const String &in_tooltip) {
	OptionButton *select = heap_new(OptionButton);
	select->set_tooltip_text(in_tooltip);
	select->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	select->set_clip_text(true);
	select->set_fit_to_longest_item(false);
	add_child(select);
	return select;
}

Button *VCSRefBar::_add_flat_button(const String &in_tooltip) {
	Button *button = heap_new(Button);
	button->set_theme_type_variation(SCENE_NAME(FlatButton));
	button->set_tooltip_text(in_tooltip);
	add_child(button);
	return button;
}

void VCSRefBar::_build_dialogs() {
	branch_form = heap_new(VCSCreateDialog(TTR("Create New Branch")));
	add_child(branch_form);
	branch_name_field = branch_form->add_field(TTR("Branch Name"));
	branch_name_field->set_accessibility_name(TTRC("Branch Name"));

	branch_removal = heap_new(VCSRemoveDialog(TTR("Remove Branch")));
	add_child(branch_removal);

	remote_form = heap_new(VCSCreateDialog(TTR("Create New Remote")));
	add_child(remote_form);
	remote_name_field = remote_form->add_field(TTR("Remote Name"));
	remote_name_field->set_accessibility_name(TTRC("Remote Name"));
	remote_url_field = remote_form->add_field(TTR("Remote URL"));
	remote_url_field->set_accessibility_name(TTRC("Remote URL"));

	remote_removal = heap_new(VCSRemoveDialog(TTR("Remove Remote")));
	add_child(remote_removal);
}

void VCSRefBar::_build_extra_options() {
	extra_options = heap_new(MenuButton);
	extra_options->set_accessibility_name(TTRC("Extra options"));
	add_child(extra_options);

	branch_removals = heap_new(PopupMenu);
	remote_removals = heap_new(PopupMenu);

	PopupMenu *menu = extra_options->get_popup();
	menu->add_item(TTR("Force Push"), EXTRA_OPTION_FORCE_PUSH);
	menu->add_separator();
	menu->add_item(TTR("Create New Branch"), EXTRA_OPTION_CREATE_BRANCH);
	menu->add_submenu_entity_item(TTR("Remove Branch"), branch_removals);
	menu->add_separator();
	menu->add_item(TTR("Create New Remote"), EXTRA_OPTION_CREATE_REMOTE);
	menu->add_submenu_entity_item(TTR("Remove Remote"), remote_removals);
	menu->connect(CACHED_NAME("about_to_popup"), member_callable(this, &VCSRefBar::_update_removal_lists));
}

void VCSRefBar::_update_removal_lists() {
	vcs_copy_refs(branch_select, branch_removals, CACHED_NAME("VcsBranches"));
	vcs_copy_refs(remote_select, remote_removals, CACHED_NAME("ArrowUp"));
}

void VCSRefBar::connect_actions(const VCSRefBarActions &in_actions) {
	branch_select->connect(SCENE_NAME(item_selected), in_actions.branch_picked);
	branch_select->connect(SCENE_NAME(pressed), in_actions.refresh_branches);
	remote_select->connect(SCENE_NAME(item_selected), in_actions.refresh_remotes.unbind(1));
	remote_select->connect(SCENE_NAME(pressed), in_actions.refresh_remotes);

	fetch_button->connect(SCENE_NAME(pressed), in_actions.fetch);
	pull_button->connect(SCENE_NAME(pressed), in_actions.pull);
	push_button->connect(SCENE_NAME(pressed), in_actions.push);

	extra_options->get_popup()->connect(SCENE_NAME(id_pressed), in_actions.option_picked);
	branch_removals->connect(SCENE_NAME(id_pressed), in_actions.branch_removal_picked);
	remote_removals->connect(SCENE_NAME(id_pressed), in_actions.remote_removal_picked);

	branch_form->get_ok_button()->connect(SCENE_NAME(pressed), in_actions.create_branch);
	remote_form->get_ok_button()->connect(SCENE_NAME(pressed), in_actions.create_remote);
	branch_removal->get_ok_button()->connect(SCENE_NAME(pressed), in_actions.remove_branch);
	remote_removal->get_ok_button()->connect(SCENE_NAME(pressed), in_actions.remove_remote);
}

void VCSRefBar::refresh_icons() {
	fetch_button->set_button_icon(vcs_ref_icon(CACHED_NAME("Reload")));
	pull_button->set_button_icon(vcs_ref_icon(CACHED_NAME("MoveDown")));
	push_button->set_button_icon(vcs_ref_icon(CACHED_NAME("MoveUp")));
	extra_options->set_button_icon(vcs_ref_icon(CACHED_NAME("GuiTabMenuHl")));
}

void VCSRefBar::set_branches(const List<String> &in_names, const String &in_current) {
	branch_select->clear();
	branch_select->set_disabled(in_names.is_empty());
	for (const String &name : in_names) {
		const int index = branch_select->get_item_count();
		branch_select->add_icon_item(vcs_ref_icon(CACHED_NAME("VcsBranches")), name, index);
		if (name == in_current) {
			branch_select->select(index);
		}
	}
}

void VCSRefBar::set_remotes(const List<String> &in_names) {
	const String previous = selected_remote();
	remote_select->clear();
	remote_select->set_disabled(in_names.is_empty());
	for (const String &name : in_names) {
		const int index = remote_select->get_item_count();
		remote_select->add_icon_item(vcs_ref_icon(CACHED_NAME("ArrowUp")), name, index);
		remote_select->set_item_metadata(index, name);
		if (name == previous) {
			remote_select->select(index);
		}
	}
}

String VCSRefBar::selected_remote() const {
	return remote_select->get_selected_metadata();
}

String VCSRefBar::branch_name(int in_index) const {
	return branch_select->get_item_text(in_index);
}

String VCSRefBar::removable_branch(int in_index) const {
	return branch_removals->get_item_text(in_index);
}

String VCSRefBar::removable_remote(int in_index) const {
	return remote_removals->get_item_text(in_index);
}

String VCSRefBar::new_branch_name() const {
	return branch_name_field->get_text().strip_edges();
}

String VCSRefBar::new_remote_name() const {
	return remote_name_field->get_text().strip_edges();
}

String VCSRefBar::new_remote_url() const {
	return remote_url_field->get_text().strip_edges();
}

void VCSRefBar::clear_branch_form() {
	branch_name_field->clear();
}

void VCSRefBar::clear_remote_form() {
	remote_name_field->clear();
	remote_url_field->clear();
}

void VCSRefBar::ask_new_branch() {
	branch_form->popup_centered();
}

void VCSRefBar::ask_new_remote() {
	remote_form->popup_centered();
}

void VCSRefBar::ask_remove_branch(const String &in_question) {
	branch_removal->ask(in_question);
}

void VCSRefBar::ask_remove_remote(const String &in_question) {
	remote_removal->ask(in_question);
}
