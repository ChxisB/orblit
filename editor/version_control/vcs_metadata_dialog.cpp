/**************************************************************************/
/*  vcs_metadata_dialog.cpp                                               */

#include "vcs_metadata_dialog.h"

#include "scene/ui/box_container.h"
#include "scene/ui/label.h"

VCSMetadataDialog::VCSMetadataDialog() {
	set_title(TTR("Create Version Control Metadata"));
	set_min_size(Size2(200, 40));

	VBoxContainer *content = heap_new(VBoxContainer);
	add_child(content);

	HBoxContainer *type_row = heap_new(HBoxContainer);
	type_row->set_custom_minimum_size(Size2(200, 20));
	content->add_child(type_row);

	Label *prompt = heap_new(Label);
	prompt->set_text(TTR("Create VCS metadata files for:"));
	type_row->add_child(prompt);

	const int git = int(EditorVCSInterface::VCSMetadata::GIT);
	type_select = heap_new(OptionButton);
	type_select->set_custom_minimum_size(Size2(100, 20));
	type_select->add_item("Git", git);
	type_select->select(type_select->get_item_index(git));
	type_row->add_child(type_select);

	Label *warning = heap_new(Label);
	warning->set_text(TTR("Existing VCS metadata files will be overwritten."));
	content->add_child(warning);
}

EditorVCSInterface::VCSMetadata VCSMetadataDialog::selected_type() const {
	return EditorVCSInterface::VCSMetadata(type_select->get_selected_id());
}
