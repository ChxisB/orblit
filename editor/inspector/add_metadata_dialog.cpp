/**************************************************************************/
/*  add_metadata_dialog.cpp                                               */

#include "add_metadata_dialog.h"

#include "core/object/callable_mp.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_validation_panel.h"
#include "editor/widgets/editor_variant_type_selectors.h"
#include "scene/ui/line_edit.h"

AddMetadataDialog::AddMetadataDialog() {
	VBoxContainer *vbc = heap_new(VBoxContainer);
	add_child(vbc);

	HBoxContainer *hbc = heap_new(HBoxContainer);
	vbc->add_child(hbc);
	hbc->add_child(heap_new(Label(TTR("Name:"))));

	add_meta_name = heap_new(LineEdit);
	add_meta_name->set_accessibility_name(TTRC("Name:"));
	add_meta_name->set_custom_minimum_size(Size2(200 * EDSCALE, 1));
	add_meta_name->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	hbc->add_child(add_meta_name);
	hbc->add_child(heap_new(Label(TTR("Type:"))));

	add_meta_type = heap_new(EditorVariantTypeOptionButton);
	add_meta_type->set_accessibility_name(TTRC("Type:"));

	hbc->add_child(add_meta_type);

	Control *spacing = heap_new(Control);
	vbc->add_child(spacing);
	spacing->set_custom_minimum_size(Size2(0, 10 * EDSCALE));

	set_ok_button_text(TTR("Add"));
	register_text_enter(add_meta_name);

	validation_panel = heap_new(EditorValidationPanel);
	vbc->add_child(validation_panel);
	validation_panel->add_line(EditorValidationPanel::MSG_ID_DEFAULT, TTRC("Metadata name is valid."));
	validation_panel->set_update_callback(member_callable(this, &AddMetadataDialog::_check_meta_name));
	validation_panel->set_accept_button(get_ok_button());

	add_meta_name->connect(SCENE_NAME(text_changed), member_callable(validation_panel, &EditorValidationPanel::update).unbind(1));
}

void AddMetadataDialog::_complete_init(const StringName &in_title) {
	add_meta_name->set_text("");
	validation_panel->update();

	set_title(vformat(TTR("Add Metadata Property for \"%s\""), in_title));

	if (add_meta_type->get_item_count() == 0) {
		add_meta_type->populate({ Variant::NIL }, { { Variant::OBJECT, "Resource" } });
	}
}

void AddMetadataDialog::open(const StringName in_title, List<StringName> &in_existing_metas) {
	this->_existing_metas = in_existing_metas;
	_complete_init(in_title);
	popup_centered();
	add_meta_name->grab_focus();
}

StringName AddMetadataDialog::get_meta_name() {
	return add_meta_name->get_text();
}

Variant AddMetadataDialog::get_meta_defval() {
	Variant defval;
	Callable::CallError ce;
	Variant::construct(add_meta_type->get_selected_type(), defval, nullptr, 0, ce);
	return defval;
}

void AddMetadataDialog::_check_meta_name() {
	const String meta_name = add_meta_name->get_text();

	if (meta_name.is_empty()) {
		validation_panel->set_message(EditorValidationPanel::MSG_ID_DEFAULT, TTRC("Metadata name can't be empty."), EditorValidationPanel::MSG_ERROR);
	} else if (!meta_name.is_valid_unicode_identifier()) {
		validation_panel->set_message(EditorValidationPanel::MSG_ID_DEFAULT, TTRC("Metadata name must be a valid identifier."), EditorValidationPanel::MSG_ERROR);
	} else if (_existing_metas.find(meta_name)) {
		validation_panel->set_message(EditorValidationPanel::MSG_ID_DEFAULT, vformat(TTR("Metadata with name \"%s\" already exists."), meta_name), EditorValidationPanel::MSG_ERROR);
	} else if (meta_name[0] == '_') {
		validation_panel->set_message(EditorValidationPanel::MSG_ID_DEFAULT, TTRC("Names starting with _ are reserved for editor-only metadata."), EditorValidationPanel::MSG_ERROR);
	}
}
