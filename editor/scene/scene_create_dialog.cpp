/**************************************************************************/
/*  scene_create_dialog.cpp                                               */

#include "scene_create_dialog.h"

#include "core/io/dir_access.h"
#include "core/io/resource_saver.h"
#include "core/object/callable_mp.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/settings/editor_feature_profile.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/create_dialog.h"
#include "editor/widgets/editor_validation_panel.h"
#include "scene/planar/entity_planar.h"
#include "scene/resources/prefab.h"
#include "scene/spatial/entity_spatial.h"
#include "scene/ui/box_container.h"
#include "scene/ui/check_box.h"
#include "scene/ui/grid_container.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/option_button.h"

void SceneCreateDialog::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_THEME_CHANGED: {
			select_node_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("ClassList")));
			node_type_2d->set_button_icon(get_editor_theme_icon(CACHED_NAME("Entity2D")));
			node_type_3d->set_button_icon(get_editor_theme_icon(CACHED_NAME("Entity3D")));
			node_type_gui->set_button_icon(get_editor_theme_icon(CACHED_NAME("Control")));
			node_type_other->add_theme_icon_override(CACHED_NAME("icon"), get_editor_theme_icon(CACHED_NAME("Entity")));
		} break;

		case NOTIFICATION_START: {
			select_node_dialog->select_base();
		} break;
	}
}

void SceneCreateDialog::config(const String &in_dir_arg, const String &in_scene_name) {
	directory = in_dir_arg;
	root_name_edit->set_text("");
	scene_name_edit->set_text(in_scene_name.get_basename());
	member_callable((Control *)scene_name_edit, &Control::grab_focus).call_deferred(false);
	validation_panel->update();

	Ref<EditorFeatureProfile> profile = EditorFeatureProfileManager::get_singleton()->get_current_profile();
	node_type_3d->set_visible(profile.is_null() || !profile->is_feature_disabled(EditorFeatureProfile::FEATURE_3D));
	if (!node_type_3d->is_visible() && node_type_3d->is_pressed()) {
		node_type_2d->set_pressed(true);
	}
}

void SceneCreateDialog::accept_create() {
	if (!get_ok_button()->is_disabled()) {
		hide();
		emit_signal(SCENE_NAME(confirmed));
	}
}

void SceneCreateDialog::browse_types() {
	select_node_dialog->popup_create(true);
	select_node_dialog->set_title(TTR("Pick Root Node Type"));
	select_node_dialog->set_ok_button_text(TTR("Pick"));
}

void SceneCreateDialog::on_type_picked() {
	other_type_display->set_text(select_node_dialog->get_selected_type());
	if (node_type_other->is_pressed()) {
		validation_panel->update();
	} else {
		node_type_other->set_pressed(true); // Calls validation_panel->update() via group.
	}
}

void SceneCreateDialog::update_dialog() {
	scene_name = scene_name_edit->get_text().strip_edges();

	if (scene_name.is_empty()) {
		validation_panel->set_message(MSG_ID_PATH, TTRC("Scene name is empty."), EditorValidationPanel::MSG_ERROR);
	}

	if (validation_panel->is_valid()) {
		if (!scene_name.ends_with(".")) {
			scene_name += ".";
		}
		scene_name += scene_extension_picker->get_selected_metadata().operator String();
	}

	if (validation_panel->is_valid() && !scene_name.is_valid_filename()) {
		validation_panel->set_message(MSG_ID_PATH, TTRC("File name invalid."), EditorValidationPanel::MSG_ERROR);
	} else if (validation_panel->is_valid() && scene_name[0] == '.') {
		validation_panel->set_message(MSG_ID_PATH, TTRC("File name begins with a dot."), EditorValidationPanel::MSG_ERROR);
	}

	if (validation_panel->is_valid()) {
		scene_name = directory.path_join(scene_name);
		Ref<DirAccess> da = DirAccess::create(DirAccess::ACCESS_RESOURCES);
		if (da->file_exists(scene_name)) {
			validation_panel->set_message(MSG_ID_PATH, TTRC("File already exists."), EditorValidationPanel::MSG_ERROR);
		}
	}

	const StringName root_type_name = StringName(other_type_display->get_text());
	if (has_theme_icon(root_type_name, EditorStringName(EditorIcons))) {
		node_type_other->set_button_icon(get_editor_theme_icon(root_type_name));
	} else {
		node_type_other->set_button_icon(nullptr);
	}

	root_name = root_name_edit->get_text().strip_edges();
	if (root_name.is_empty()) {
		root_name = scene_name_edit->get_text().strip_edges();

		if (root_name.is_empty()) {
			root_name_edit->set_placeholder(TTR("Leave empty to derive from scene name"));
		} else {
			// Respect the desired root node casing from ProjectSettings.
			root_name = Entity::adjust_name_casing(root_name);
			root_name_edit->set_placeholder(root_name.validate_node_name());
		}
	}

	if (root_name.is_empty()) {
		validation_panel->set_message(MSG_ID_ROOT, TTRC("Invalid root node name."), EditorValidationPanel::MSG_ERROR);
	} else if (root_name != root_name.validate_node_name()) {
		validation_panel->set_message(MSG_ID_ROOT, TTRC("Invalid root node name characters have been replaced."), EditorValidationPanel::MSG_WARNING);
	}
}

String SceneCreateDialog::get_scene_path() const {
	return scene_name;
}

String SceneCreateDialog::get_root_name() const {
	return root_name;
}

Entity *SceneCreateDialog::create_scene_root() {
	RETURN_VALUE_IF_NULL(node_type_group->get_pressed_button(), nullptr);
	RootType type = (RootType)node_type_group->get_pressed_button()->get_meta(type_meta).operator int();

	Entity *root = nullptr;
	switch (type) {
		case ROOT_2D_SCENE:
			root = heap_new(Entity2D);
			break;
		case ROOT_3D_SCENE:
			root = heap_new(Entity3D);
			break;
		case ROOT_USER_INTERFACE: {
			Control *gui_ctl = heap_new(Control);
			// Making the root control full rect by default is more useful for resizable UIs.
			gui_ctl->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
			gui_ctl->set_grow_direction_preset(Control::PRESET_FULL_RECT);
			root = gui_ctl;
		} break;
		case ROOT_OTHER:
			root = Object::cast_to<Entity>(select_node_dialog->instantiate_selected());
			break;
	}

	RETURN_VALUE_IF_NULL(root, nullptr);
	root->set_name(root_name);
	return root;
}

SceneCreateDialog::SceneCreateDialog() {
	select_node_dialog = heap_new(CreateDialog);
	add_child(select_node_dialog);
	select_node_dialog->set_base_type("Entity");
	select_node_dialog->connect("create", member_callable(this, &SceneCreateDialog::on_type_picked));

	VBoxContainer *main_vb = heap_new(VBoxContainer);
	add_child(main_vb);

	GridContainer *gc = heap_new(GridContainer);
	main_vb->add_child(gc);
	gc->set_columns(2);

	{
		Label *label = heap_new(Label(TTR("Root Type:")));
		gc->add_child(label);
		label->set_v_size_flags(Control::SIZE_SHRINK_BEGIN);

		VBoxContainer *vb = heap_new(VBoxContainer);
		gc->add_child(vb);

		node_type_group.instantiate();

		node_type_2d = heap_new(CheckBox);
		vb->add_child(node_type_2d);
		node_type_2d->set_text(TTR("2D Scene"));
		node_type_2d->set_theme_type_variation("CheckBoxNoIconTint");
		node_type_2d->set_button_group(node_type_group);
		node_type_2d->set_meta(type_meta, ROOT_2D_SCENE);
		node_type_2d->set_pressed(true);

		node_type_3d = heap_new(CheckBox);
		vb->add_child(node_type_3d);
		node_type_3d->set_text(TTR("3D Scene"));
		node_type_3d->set_theme_type_variation("CheckBoxNoIconTint");
		node_type_3d->set_button_group(node_type_group);
		node_type_3d->set_meta(type_meta, ROOT_3D_SCENE);

		node_type_gui = heap_new(CheckBox);
		vb->add_child(node_type_gui);
		node_type_gui->set_text(TTR("User Interface"));
		node_type_gui->set_theme_type_variation("CheckBoxNoIconTint");
		node_type_gui->set_button_group(node_type_group);
		node_type_gui->set_meta(type_meta, ROOT_USER_INTERFACE);

		HBoxContainer *hb = heap_new(HBoxContainer);
		vb->add_child(hb);

		node_type_other = heap_new(CheckBox);
		hb->add_child(node_type_other);
		node_type_other->set_accessibility_name(TTRC("Other Type"));
		node_type_other->set_theme_type_variation("CheckBoxNoIconTint");
		node_type_other->set_button_group(node_type_group);
		node_type_other->set_meta(type_meta, ROOT_OTHER);

		Control *spacing = heap_new(Control);
		hb->add_child(spacing);
		spacing->set_custom_minimum_size(Size2(4 * EDSCALE, 0));

		other_type_display = heap_new(LineEdit);
		other_type_display->set_accessibility_name(TTRC("Other Type"));
		hb->add_child(other_type_display);
		other_type_display->set_h_size_flags(Control::SIZE_EXPAND_FILL);
		other_type_display->set_editable(false);
		other_type_display->set_text("Entity");

		select_node_button = heap_new(Button);
		select_node_button->set_accessibility_name(TTRC("Select Node"));
		hb->add_child(select_node_button);
		select_node_button->connect(SCENE_NAME(pressed), member_callable(this, &SceneCreateDialog::browse_types));
	}

	{
		Label *label = heap_new(Label(TTR("Scene Name:")));
		gc->add_child(label);

		HBoxContainer *hb = heap_new(HBoxContainer);
		gc->add_child(hb);

		scene_name_edit = heap_new(LineEdit);
		hb->add_child(scene_name_edit);
		scene_name_edit->set_accessibility_name(TTRC("Scene Name:"));
		scene_name_edit->set_h_size_flags(Control::SIZE_EXPAND_FILL);
		scene_name_edit->connect(SCENE_NAME(text_submitted), member_callable(this, &SceneCreateDialog::accept_create).unbind(1));

		List<String> extensions;
		Ref<Prefab> sd = heap_new(Prefab);
		ResourceSaver::get_recognized_extensions(sd, &extensions);

		scene_extension_picker = heap_new(OptionButton);
		scene_extension_picker->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
		hb->add_child(scene_extension_picker);
		for (const String &E : extensions) {
			scene_extension_picker->add_item("." + E);
			scene_extension_picker->set_item_metadata(-1, E);
		}
	}

	{
		Label *label = heap_new(Label(TTR("Root Name:")));
		gc->add_child(label);

		root_name_edit = heap_new(LineEdit);
		gc->add_child(root_name_edit);
		root_name_edit->set_tooltip_text(TTR("When empty, the root node name is derived from the scene name based on the \"editor/naming/node_name_casing\" project setting."));
		root_name_edit->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
		root_name_edit->set_h_size_flags(Control::SIZE_EXPAND_FILL);
		root_name_edit->connect(SCENE_NAME(text_submitted), member_callable(this, &SceneCreateDialog::accept_create).unbind(1));
	}

	Control *spacing = heap_new(Control);
	main_vb->add_child(spacing);
	spacing->set_custom_minimum_size(Size2(0, 10 * EDSCALE));

	validation_panel = heap_new(EditorValidationPanel);
	main_vb->add_child(validation_panel);
	validation_panel->add_line(MSG_ID_PATH, TTRC("Scene name is valid."));
	validation_panel->add_line(MSG_ID_ROOT, TTRC("Root node valid."));
	validation_panel->set_update_callback(member_callable(this, &SceneCreateDialog::update_dialog));
	validation_panel->set_accept_button(get_ok_button());

	node_type_group->connect(SCENE_NAME(pressed), member_callable(validation_panel, &EditorValidationPanel::update).unbind(1));
	scene_name_edit->connect(SCENE_NAME(text_changed), member_callable(validation_panel, &EditorValidationPanel::update).unbind(1));
	root_name_edit->connect(SCENE_NAME(text_changed), member_callable(validation_panel, &EditorValidationPanel::update).unbind(1));

	set_title(TTR("Create New Scene"));
	set_min_size(Size2i(400 * EDSCALE, 0));
}
