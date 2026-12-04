/**************************************************************************/
/*  navigation_region_spatial_editor_plugin.cpp                                */

#include "navigation_region_spatial_editor_plugin.h"

#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/inspector/multi_entity_edit.h"
#include "editor/scene/spatial/entity_spatial_editor_plugin.h"
#include "scene/spatial/navigation/navigation_region_spatial.h"
#include "scene/stage/stage.h"
#include "scene/ui/box_container.h"
#include "scene/ui/button.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/label.h"
#include "systems/navigation_spatial/navigation_system_spatial.h"

void NavigationRegion3DEditor::_node_removed(Entity *in_node_arg) {
	if (selected_regions.is_empty()) {
		return;
	}

	NavigationRegion3D *region = Object::cast_to<NavigationRegion3D>(in_node_arg);

	if (region && selected_regions.has(region)) {
		selected_regions.erase(region);
		if (selected_regions.is_empty()) {
			hide();
		}
	}
}

void NavigationRegion3DEditor::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
			button_bake->set_button_icon(get_theme_icon(CACHED_NAME("Bake"), EditorStringName(EditorIcons)));
			button_reset->set_button_icon(get_theme_icon(CACHED_NAME("Reload"), EditorStringName(EditorIcons)));
		} break;
		case NOTIFICATION_FRAME: {
			if (currently_baking_region) {
				const String bake_state_msg = NavigationSystem3D::get_singleton()->get_baking_navigation_mesh_state_msg(currently_baking_region->get_navigation_mesh());
				multibake_dialog->set_text(itos(processed_regions_to_bake_count) + " / " + itos(processed_regions_to_bake_count_max) + " - Baking navmesh from region '" + currently_baking_region->get_name() + "'.\n\nBake state: " + bake_state_msg + "\n\nDo NOT change nodes by any means while the baking is parsing the Stage.");
			} else {
				multibake_dialog->set_text("");
			}
		}
	}
}

void NavigationRegion3DEditor::_bake_pressed() {
	button_bake->set_pressed(false);

	if (selected_regions.is_empty()) {
		return;
	}

	if (bake_in_process) {
		return;
	}

	HashSet<Ref<NavigationMesh>> unique_navmeshes;
	regions_to_bake.clear();
	regions_with_navmesh_to_bake.clear();

	for (NavigationRegion3D *region : selected_regions) {
		CONTINUE_IF(region == nullptr);
		Ref<NavigationMesh> navmesh = region->get_navigation_mesh();
		if (navmesh.is_null()) {
			err_dialog->set_text(TTR("A NavigationMesh resource must be set or created for this node to work."));
			err_dialog->popup_centered();
			return;
		}

		String path = navmesh->get_path();
		if (!path.is_resource_file()) {
			int srpos = path.find("::");
			if (srpos != -1) {
				String base = path.substr(0, srpos);
				if (ResourceLoader::get_resource_type(base) == "Prefab") {
					if (!get_stage()->get_edited_scene_root() || get_stage()->get_edited_scene_root()->get_scene_file_path() != base) {
						err_dialog->set_text(TTR("Cannot generate navigation mesh because it does not belong to the edited scene. Make it unique first."));
						err_dialog->popup_centered();
						return;
					}
				} else {
					if (FileAccess::exists(base + ".import")) {
						err_dialog->set_text(TTR("Cannot generate navigation mesh because it belongs to a resource which was imported."));
						err_dialog->popup_centered();
						return;
					}
				}
			}
		} else {
			if (FileAccess::exists(path + ".import")) {
				err_dialog->set_text(TTR("Cannot generate navigation mesh because the resource was imported from another type."));
				err_dialog->popup_centered();
				return;
			}
		}

		regions_to_bake.push_back(region);

		if (unique_navmeshes.has(navmesh)) {
			// No point (re)baking the same resource in case of multi select.
			// Trying to bake the same navmesh twice would trigger an error.
			continue;
		}
		unique_navmeshes.insert(navmesh);
		regions_with_navmesh_to_bake.push_back(region);
	}

	if (!regions_with_navmesh_to_bake.is_empty()) {
		multibake_dialog->set_ok_button_text(TTR("Bake"));
		multibake_dialog->get_ok_button()->set_disabled(false);
		multibake_dialog->set_text("Attempting to bake " + itos(regions_with_navmesh_to_bake.size()) + " unique navmesh(es) from " + itos(regions_to_bake.size()) + " selected NavigationRegion3D node(s).\n\nThis can take some time and freeze the Editor temporarily.\n\nDo NOT change nodes by any means while the baking is parsing the Stage.");
		multibake_dialog->popup_centered();
		if (regions_with_navmesh_to_bake.size() == 1) {
			// If we only have a single region start bake immediately.
			_on_navmesh_multibake_confirmed();
		}
	}
}

void NavigationRegion3DEditor::_on_navmesh_multibake_confirmed() {
	multibake_dialog->get_ok_button()->set_disabled(true);

	bake_in_process = true;
	region_baking_canceled = false;
	processed_regions_to_bake_count = 0;
	processed_regions_to_bake_count_max = regions_with_navmesh_to_bake.size();

	set_frame_enabled(true);
	_process_regions_to_bake();
}

void NavigationRegion3DEditor::_process_regions_to_bake() {
	if (region_baking_canceled) {
		region_baking_canceled = false;
		regions_with_navmesh_to_bake.clear();
	}

	if (regions_with_navmesh_to_bake.is_empty()) {
		regions_to_bake.clear();
		multibake_dialog->set_visible(false);
		set_frame_enabled(false);
		currently_baking_region = nullptr;
		bake_in_process = false;
		return;
	}

	NavigationRegion3D *region_to_bake = regions_with_navmesh_to_bake[0];
	regions_with_navmesh_to_bake.remove_at_unordered(0);
	processed_regions_to_bake_count += 1;
	if (region_to_bake && region_to_bake->get_navigation_mesh().is_valid()) {
		currently_baking_region = region_to_bake;
		region_to_bake->connect(CACHED_NAME("bake_finished"), member_callable(this, &NavigationRegion3DEditor::_process_regions_to_bake), CONNECT_ONE_SHOT);
		region_to_bake->bake_navigation_mesh(true);
		return;
	} else {
		_process_regions_to_bake();
	}
}

void NavigationRegion3DEditor::_on_navmesh_multibake_canceled() {
	if (bake_in_process) {
		region_baking_canceled = true;
		return;
	}

	multibake_dialog->set_visible(false);
	regions_to_bake.clear();
	regions_with_navmesh_to_bake.clear();
	processed_regions_to_bake_count = 0;
	processed_regions_to_bake_count_max = 0;
	region_baking_canceled = false;
	currently_baking_region = nullptr;
	bake_in_process = false;
}

void NavigationRegion3DEditor::_clear_pressed() {
	button_bake->set_pressed(false);
	bake_info->set_text("");

	if (!selected_regions.is_empty()) {
		for (NavigationRegion3D *region : selected_regions) {
			if (region->get_navigation_mesh().is_valid()) {
				region->get_navigation_mesh()->clear();
				region->update_gizmos();
			}
		}
	}
}

void NavigationRegion3DEditor::edit(LocalVector<NavigationRegion3D *> in_regions) {
	if (in_regions.is_empty()) {
		return;
	}

	selected_regions = in_regions;
}

NavigationRegion3DEditor::NavigationRegion3DEditor() {
	bake_hbox = heap_new(HBoxContainer);

	button_bake = heap_new(Button);
	button_bake->set_theme_type_variation(SCENE_NAME(FlatButton));
	bake_hbox->add_child(button_bake);
	button_bake->set_toggle_mode(true);
	button_bake->set_text(TTR("Bake NavigationMesh"));
	button_bake->set_tooltip_text(TTR("Bakes the NavigationMesh by first parsing the scene for source geometry and then creating the navigation mesh vertices and polygons."));
	button_bake->connect(SCENE_NAME(pressed), member_callable(this, &NavigationRegion3DEditor::_bake_pressed));

	button_reset = heap_new(Button);
	button_reset->set_theme_type_variation(SCENE_NAME(FlatButton));
	bake_hbox->add_child(button_reset);
	button_reset->set_text(TTR("Clear NavigationMesh"));
	button_reset->set_tooltip_text(TTR("Clears the internal NavigationMesh vertices and polygons."));
	button_reset->connect(SCENE_NAME(pressed), member_callable(this, &NavigationRegion3DEditor::_clear_pressed));

	bake_info = heap_new(Label);
	bake_info->set_focus_mode(FOCUS_ACCESSIBILITY);
	bake_hbox->add_child(bake_info);

	err_dialog = heap_new(AcceptDialog);
	err_dialog->set_flag(Window::FLAG_RESIZE_DISABLED, true);
	add_child(err_dialog);

	multibake_dialog = heap_new(ConfirmationDialog);
	add_child(multibake_dialog);
	multibake_dialog->connect(SCENE_NAME(confirmed), member_callable(this, &NavigationRegion3DEditor::_on_navmesh_multibake_confirmed));
	multibake_dialog->connect(CACHED_NAME("canceled"), member_callable(this, &NavigationRegion3DEditor::_on_navmesh_multibake_canceled));
	multibake_dialog->set_hide_on_ok(false);
	multibake_dialog->set_title(TTR("Baking NavigationMesh ..."));
}

void NavigationRegion3DEditorPlugin::edit(Object *in_object) {
	LocalVector<NavigationRegion3D *> regions;

	{
		NavigationRegion3D *region = Object::cast_to<NavigationRegion3D>(in_object);
		if (region) {
			regions.push_back(region);
			navigation_region_editor->edit(std::move(regions));
			return;
		}
	}

	Ref<MultiEntityEdit> mne = Ref<MultiEntityEdit>(in_object);
	Entity *edited_scene = EditorNode::get_singleton()->get_edited_scene();
	if (mne.is_valid() && edited_scene) {
		for (int i = 0; i < mne->get_entity_count(); i++) {
			NavigationRegion3D *region = Object::cast_to<NavigationRegion3D>(edited_scene->get_entity(mne->get_entity(i)));
			if (region) {
				regions.push_back(region);
			}
		}
	}

	navigation_region_editor->edit(std::move(regions));
}

bool NavigationRegion3DEditorPlugin::handles(Object *in_object) const {
	if (Object::cast_to<NavigationRegion3D>(in_object)) {
		return true;
	}

	Ref<MultiEntityEdit> mne = Ref<MultiEntityEdit>(in_object);
	Entity *edited_scene = EditorNode::get_singleton()->get_edited_scene();
	if (mne.is_valid() && edited_scene) {
		for (int i = 0; i < mne->get_entity_count(); i++) {
			if (Object::cast_to<NavigationRegion3D>(edited_scene->get_entity(mne->get_entity(i)))) {
				return true;
			}
		}
	}
	return false;
}

void NavigationRegion3DEditorPlugin::make_visible(bool in_visible) {
	if (in_visible) {
		navigation_region_editor->show();
		navigation_region_editor->bake_hbox->show();
	} else {
		navigation_region_editor->hide();
		navigation_region_editor->bake_hbox->hide();
		navigation_region_editor->edit(LocalVector<NavigationRegion3D *>());
	}
}

NavigationRegion3DEditorPlugin::NavigationRegion3DEditorPlugin() {
	navigation_region_editor = heap_new(NavigationRegion3DEditor);
	EditorNode::get_singleton()->get_gui_base()->add_child(navigation_region_editor);
	add_control_to_container(CONTAINER_SPATIAL_EDITOR_MENU, navigation_region_editor->bake_hbox);
	navigation_region_editor->hide();
	navigation_region_editor->bake_hbox->hide();

	gizmo_plugin.instantiate();
	Entity3DEditor::get_singleton()->add_gizmo_plugin(gizmo_plugin);
}
