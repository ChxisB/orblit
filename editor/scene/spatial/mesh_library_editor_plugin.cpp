/**************************************************************************/
/*  mesh_library_editor_plugin.cpp                                        */

#include "mesh_library_editor_plugin.h"

#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "editor/doc/editor_help.h"
#include "editor/docks/editor_dock_manager.h"
#include "editor/docks/inspector_dock.h"
#include "editor/editor_interface.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/inspector/editor_inspector.h"
#include "editor/inspector/editor_resource_preview.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_file_dialog.h"
#include "editor/widgets/editor_zoom_widget.h"
#include "editor/widgets/filter_line_edit.h"
#include "scene/resources/prefab.h"
#include "scene/resources/spatial/mesh_library.h"
#include "scene/spatial/mesh_instance_spatial.h"
#include "scene/spatial/navigation/navigation_region_spatial.h"
#include "scene/spatial/physics/static_body_spatial.h"
#include "scene/stage/timer.h"
#include "scene/ui/button.h"
#include "scene/ui/item_list.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/separator.h"
#include "scene/ui/split_container.h"

bool MeshLibraryEditor::MeshLibraryItem::_set(const StringName &in_name_arg, const Variant &in_value) {
	RETURN_VALUE_IF(mesh_library.is_null(), false);
	RETURN_VALUE_IF(mesh_id == -1, false);
	RETURN_VALUE_IF(!mesh_library->has_item(mesh_id), false);

	if (in_name_arg == "name") {
		mesh_library->set_item_name(mesh_id, in_value);
	} else if (in_name_arg == "category") {
		mesh_library->set_item_category(mesh_id, in_value);
	} else if (in_name_arg == "mesh") {
		mesh_library->set_item_mesh(mesh_id, in_value);
	} else if (in_name_arg == "mesh_transform") {
		mesh_library->set_item_mesh_transform(mesh_id, in_value);
	} else if (in_name_arg == "mesh_cast_shadow") {
		switch ((int)in_value) {
			case 0: {
				mesh_library->set_item_mesh_cast_shadow(mesh_id, RenderingSystemEnums::ShadowCastingSetting::SHADOW_CASTING_SETTING_OFF);
			} break;
			case 1: {
				mesh_library->set_item_mesh_cast_shadow(mesh_id, RenderingSystemEnums::ShadowCastingSetting::SHADOW_CASTING_SETTING_ON);
			} break;
			case 2: {
				mesh_library->set_item_mesh_cast_shadow(mesh_id, RenderingSystemEnums::ShadowCastingSetting::SHADOW_CASTING_SETTING_DOUBLE_SIDED);
			} break;
			case 3: {
				mesh_library->set_item_mesh_cast_shadow(mesh_id, RenderingSystemEnums::ShadowCastingSetting::SHADOW_CASTING_SETTING_SHADOWS_ONLY);
			} break;
			default: {
				mesh_library->set_item_mesh_cast_shadow(mesh_id, RenderingSystemEnums::ShadowCastingSetting::SHADOW_CASTING_SETTING_ON);
			} break;
		}
#ifndef PHYSICS_SPATIAL_DISABLED
	} else if (in_name_arg == "shapes") {
		mesh_library->_set_item_shapes(mesh_id, in_value);
#endif // PHYSICS_SPATIAL_DISABLED
	} else if (in_name_arg == "preview") {
		mesh_library->set_item_preview(mesh_id, in_value);
	} else if (in_name_arg == "navigation_mesh") {
		mesh_library->set_item_navigation_mesh(mesh_id, in_value);
	} else if (in_name_arg == "navigation_mesh_transform") {
		mesh_library->set_item_navigation_mesh_transform(mesh_id, in_value);
	} else if (in_name_arg == "navigation_layers") {
		mesh_library->set_item_navigation_layers(mesh_id, in_value);
	} else {
		return false;
	}

	return false;
}

bool MeshLibraryEditor::MeshLibraryItem::_get(const StringName &in_name_arg, Variant &out_ret) const {
	RETURN_VALUE_IF(mesh_library.is_null(), false);
	RETURN_VALUE_IF(mesh_id == -1, false);
	RETURN_VALUE_IF(!mesh_library->has_item(mesh_id), false);

	if (in_name_arg == "name") {
		out_ret = mesh_library->get_item_name(mesh_id);
	} else if (in_name_arg == "category") {
		out_ret = mesh_library->get_item_category(mesh_id);
	} else if (in_name_arg == "mesh") {
		out_ret = mesh_library->get_item_mesh(mesh_id);
	} else if (in_name_arg == "mesh_transform") {
		out_ret = mesh_library->get_item_mesh_transform(mesh_id);
	} else if (in_name_arg == "mesh_cast_shadow") {
		out_ret = (int)mesh_library->get_item_mesh_cast_shadow(mesh_id);
#ifndef PHYSICS_SPATIAL_DISABLED
	} else if (in_name_arg == "shapes") {
		out_ret = mesh_library->_get_item_shapes(mesh_id);
#endif // PHYSICS_SPATIAL_DISABLED
	} else if (in_name_arg == "navigation_mesh") {
		out_ret = mesh_library->get_item_navigation_mesh(mesh_id);
	} else if (in_name_arg == "navigation_mesh_transform") {
		out_ret = mesh_library->get_item_navigation_mesh_transform(mesh_id);
	} else if (in_name_arg == "navigation_layers") {
		out_ret = mesh_library->get_item_navigation_layers(mesh_id);
	} else if (in_name_arg == "preview") {
		out_ret = mesh_library->get_item_preview(mesh_id);
	} else {
		return false;
	}

	return true;
}

void MeshLibraryEditor::MeshLibraryItem::_get_property_list(List<PropertyInfo> *in_list_arg) const {
	if (mesh_id == -1 || mesh_library.is_null() || !mesh_library->has_item(mesh_id)) {
		return;
	}

	in_list_arg->push_back(PropertyInfo(Variant::STRING, PNAME("name")));
	in_list_arg->push_back(PropertyInfo(Variant::STRING, PNAME("category")));
	in_list_arg->push_back(PropertyInfo(Variant::OBJECT, PNAME("mesh"), PROPERTY_HINT_RESOURCE_TYPE, Mesh::get_static_class_name()));
	in_list_arg->push_back(PropertyInfo(Variant::TRANSFORM3D, PNAME("mesh_transform"), PROPERTY_HINT_NONE, "suffix:m"));
	in_list_arg->push_back(PropertyInfo(Variant::INT, PNAME("mesh_cast_shadow"), PROPERTY_HINT_ENUM, "Off,On,Double-Sided,Shadows Only"));
	in_list_arg->push_back(PropertyInfo(Variant::ARRAY, PNAME("shapes")));
	in_list_arg->push_back(PropertyInfo(Variant::OBJECT, PNAME("navigation_mesh"), PROPERTY_HINT_RESOURCE_TYPE, NavigationMesh::get_static_class_name()));
	in_list_arg->push_back(PropertyInfo(Variant::TRANSFORM3D, PNAME("navigation_mesh_transform"), PROPERTY_HINT_NONE, "suffix:m"));
	in_list_arg->push_back(PropertyInfo(Variant::INT, PNAME("navigation_layers"), PROPERTY_HINT_LAYERS_3D_NAVIGATION));
	in_list_arg->push_back(PropertyInfo(Variant::OBJECT, PNAME("preview"), PROPERTY_HINT_RESOURCE_TYPE, Texture2D::get_static_class_name(), PROPERTY_USAGE_DEFAULT));
}

////////////////

void MeshLibraryEditor::edit(const Ref<MeshLibrary> &in_mesh_library) {
	if (mesh_library.is_valid()) {
		mesh_library->disconnect_changed(member_callable(update_items_delay, &Timer::start));
	}

	selected_item = -1;
	inspector->edit(nullptr);

	mesh_library = in_mesh_library;
	if (mesh_library.is_valid()) {
		// Avoid updating multiple times at once.
		mesh_library->connect_changed(member_callable(update_items_delay, &Timer::start).bind(UPDATE_ITEMS_DELAY_TIMEOUT));
		_update_mesh_items();

		bool read_only = EditorNode::get_singleton()->is_resource_read_only(mesh_library);
		add_item->set_disabled(read_only);
		if (read_only) {
			remove_item->set_disabled(true);
		}
		import_scene->set_disabled(read_only);
		inspector->set_read_only(read_only);
	}
}

Error MeshLibraryEditor::update_library_file(Entity *in_base_scene, Ref<MeshLibrary> ml, bool in_merge, bool in_apply_xforms) {
	_import_scene(in_base_scene, ml, in_merge, in_apply_xforms);
	return OK;
}

void MeshLibraryEditor::_update_mesh_items(bool in_reselect, Ref<MeshLibrary> in_lib_check) {
	if (in_lib_check.is_valid() && mesh_library != in_lib_check) {
		return;
	}

	mesh_library->set_edited(true);
	mesh_items->clear();
	remove_item->set_disabled(true);
	update_items_delay->stop();

	if (mesh_library->get_item_count() == 0) {
		_select_item(-1);

		item_split->hide();
		empty_lib->show();

		return;
	}

	empty_lib->hide();
	item_split->show();

	float min_size = GET_EDITOR_SETTING("editors/grid_map/preview_size");
	min_size *= EDSCALE;
	mesh_items->set_fixed_column_width(min_size * MAX(zoom_widget->get_zoom(), 1.5));
	mesh_items->set_fixed_icon_size(Size2(min_size, min_size));

	Vector<int> ids;
	ids = mesh_library->get_item_list();

	struct _CGMEItemSort {
		String name;
		int id = 0;
		_FORCE_INLINE_ bool operator<(const _CGMEItemSort &out_it) const { return name < out_it.name; }
	};

	List<_CGMEItemSort> il;
	for (const int &E : ids) {
		_CGMEItemSort is;
		is.id = E;
		is.name = mesh_library->get_item_name(E);
		il.push_back(is);
	}
	il.sort();

	int item = 0;
	bool selection_found = false;
	String filter = search_box->get_text().strip_edges();
	for (_CGMEItemSort &E : il) {
		int id = E.id;
		String name = mesh_library->get_item_name(id);

		if (!filter.is_empty() && !filter.is_subsequence_ofn(name)) {
			if (selected_item == id) {
				selection_found = true;
			}

			continue;
		}

		mesh_items->add_item("");

		Ref<Texture2D> preview = mesh_library->get_item_preview(id);
		if (preview.is_valid()) {
			mesh_items->set_item_icon(item, preview);
		} else {
			Ref<Mesh> mesh = mesh_library->get_item_mesh(id);
			if (mesh.is_valid()) {
				// Fallback to the item's mesh preview.
				EditorResourcePreview::get_singleton()->queue_edited_resource_preview(mesh, member_callable(this, &MeshLibraryEditor::_update_resource_preview).bind(item));
			}
		}

		String idx = "#" + itos(id);
		if (name.is_empty()) {
			name = idx;
		} else {
			mesh_items->set_item_tooltip(item, name + "\n" + idx);
		}

		mesh_items->set_item_text(item, name);
		mesh_items->set_item_metadata(item, id);

		if (selected_item == id) {
			selection_found = true;

			if (in_reselect) {
				_select_item(id);
				mesh_items->select(item);
				remove_item->set_disabled(false);
			}
		}

		item++;
	}

	if (!selection_found) {
		if (in_reselect && item > 0) {
			_select_item(mesh_items->get_item_metadata(0));
			mesh_items->select(0);
			remove_item->set_disabled(false);
		} else {
			_select_item(-1);
		}
	}
}

void MeshLibraryEditor::_update_resource_preview(const String &in_path, const Ref<Texture2D> &in_preview, const Ref<Texture2D> &in_small_preview, int in_idx_arg) {
	if (in_idx_arg < mesh_items->get_item_count()) {
		mesh_items->set_item_icon(in_idx_arg, in_preview);
	}
}

void MeshLibraryEditor::_select_item(int in_id_arg, Ref<MeshLibrary> in_lib_check) {
	if (in_lib_check.is_valid() && mesh_library != in_lib_check) {
		return;
	}

	selected_item = in_id_arg;
	if (selected_item == -1) {
		inspector->edit(nullptr);
		return;
	}

	Object *edited = inspector->get_edited_object();
	if (edited) {
		Ref<MeshLibraryItem> item(edited);
		if (item->mesh_id == selected_item) {
			return; // Already inspecting it.
		}
	}

	mesh_library_item.instantiate();
	mesh_library_item->mesh_library = mesh_library;
	mesh_library_item->mesh_id = selected_item;
	inspector->edit(*mesh_library_item);
}

void MeshLibraryEditor::_select_item_and_button(int in_id_arg, Ref<MeshLibrary> in_lib_check) {
	if (in_lib_check.is_valid() && mesh_library != in_lib_check) {
		return;
	}

	_select_item(in_id_arg);

	for (int i = 0; i < mesh_items->get_item_count(); i++) {
		int id = mesh_items->get_item_metadata(i);
		if (id == in_id_arg) {
			mesh_items->select(i);
			remove_item->set_disabled(false);
			return;
		}
	}
}

void MeshLibraryEditor::_select_prev_item_and_button(int in_id_arg, Ref<MeshLibrary> in_lib_check) {
	int idx = -1;
	for (int i = 0; i < mesh_items->get_item_count(); i++) {
		int id = mesh_items->get_item_metadata(i);
		if (id == in_id_arg) {
			idx = MAX(i - 1, 0);
			break;
		}
	}

	if (idx == -1 && mesh_items->get_item_count() > 0) {
		idx = 0;
	}

	if (idx > -1) {
		int id = mesh_items->get_item_metadata(idx);
		_select_item(id);
		mesh_items->select(idx);
		remove_item->set_disabled(false);
	}
}

void MeshLibraryEditor::_mesh_items_cbk(int in_idx_arg) {
	int id = mesh_items->get_item_metadata(in_idx_arg);
	_select_item(id);
	remove_item->set_disabled(false);
}

void MeshLibraryEditor::_menu_cbk(int in_option) {
	switch (in_option) {
		case MENU_OPTION_ADD_ITEM: {
			EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
			undo_redo->create_action(TTR("Add MeshLibrary item"));

			int to_create = mesh_library->get_last_unused_item_id();
			undo_redo->add_do_method(*mesh_library, "create_item", to_create);
			undo_redo->add_undo_method(*mesh_library, "remove_item", to_create);

			undo_redo->add_do_method(this, "_update_mesh_items", false, *mesh_library);
			undo_redo->add_undo_method(this, "_update_mesh_items", false, *mesh_library);

			undo_redo->add_do_method(this, "_select_item_and_button", to_create, *mesh_library);
			if (mesh_library->get_item_count() > 0) {
				undo_redo->add_undo_method(this, "_select_prev_item_and_button", to_create, *mesh_library);
			}

			undo_redo->commit_action();
		} break;

		case MENU_OPTION_REMOVE_ITEM: {
			EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
			undo_redo->create_action(TTR("Remove MeshLibrary item"));

			if (mesh_library->get_item_count() - 1 > 0) {
				undo_redo->add_do_method(this, "_select_prev_item_and_button", selected_item, *mesh_library);
			}

			undo_redo->add_do_method(*mesh_library, "remove_item", selected_item);

			Ref<Mesh> mesh = mesh_library->get_item_mesh(selected_item);
			int mesh_shadow = mesh_library->get_item_mesh_cast_shadow(selected_item);
			Transform3D mesh_transform = mesh_library->get_item_mesh_transform(selected_item);
			String mesh_name = mesh_library->get_item_name(selected_item);
			int nav_layers = mesh_library->get_item_navigation_layers(selected_item);
			Ref<NavigationMesh> nav_mesh = mesh_library->get_item_navigation_mesh(selected_item);
			Transform3D nav_mesh_transform = mesh_library->get_item_navigation_mesh_transform(selected_item);
			Ref<Texture2D> preview = mesh_library->get_item_preview(selected_item);
			Array shapes = mesh_library->call("get_item_shapes", selected_item);

			undo_redo->add_undo_method(*mesh_library, "create_item", selected_item);
			undo_redo->add_undo_method(*mesh_library, "set_item_mesh", selected_item, mesh);
			undo_redo->add_undo_method(*mesh_library, "set_item_mesh_cast_shadow", selected_item, mesh_shadow);
			undo_redo->add_undo_method(*mesh_library, "set_item_mesh_transform", selected_item, mesh_transform);
			undo_redo->add_undo_method(*mesh_library, "set_item_name", selected_item, mesh_name);
			undo_redo->add_undo_method(*mesh_library, "set_item_navigation_layers", selected_item, nav_layers);
			undo_redo->add_undo_method(*mesh_library, "set_item_navigation_mesh", selected_item, nav_mesh);
			undo_redo->add_undo_method(*mesh_library, "set_item_navigation_mesh_transform", selected_item, nav_mesh_transform);
			undo_redo->add_undo_method(*mesh_library, "set_item_preview", selected_item, preview);
			undo_redo->add_undo_method(*mesh_library, "set_item_shapes", selected_item, shapes);

			undo_redo->add_do_method(this, "_update_mesh_items", true, *mesh_library);
			undo_redo->add_undo_method(this, "_update_mesh_items", false, *mesh_library);

			undo_redo->add_undo_method(this, "_select_item_and_button", selected_item, *mesh_library);

			undo_redo->commit_action();
		} break;

		case MENU_OPTION_IMPORT_FROM_SCENE: {
			apply_xforms = false;
			import_update = false;
			file->popup_file_dialog();
		} break;

		case MENU_OPTION_IMPORT_FROM_SCENE_APPLY_XFORMS: {
			apply_xforms = true;
			import_update = false;
			file->popup_file_dialog();
		} break;

		case MENU_OPTION_UPDATE_FROM_SCENE: {
			import_update = true;
			cd_update->set_text(vformat(TTR("Update from existing scene?:\n%s"), String(mesh_library->get_meta("_editor_source_scene"))));
			cd_update->popup_centered(Size2(500, 60));
		} break;
	}
}

void MeshLibraryEditor::_menu_update_confirm(bool in_apply_xforms) {
	cd_update->hide();
	apply_xforms = in_apply_xforms;
	String existing = mesh_library->get_meta("_editor_source_scene");
	RETURN_IF(existing.is_empty());
	_import_scene_cbk(existing);
}

void MeshLibraryEditor::_import_scene(Entity *in_scene_arg, Ref<MeshLibrary> in_library, bool in_merge, bool in_apply_xforms) {
	if (!in_merge) {
		in_library->clear();
	}

	HashMap<int, MeshInstance3D *> mesh_instances;
	for (int i = 0; i < in_scene_arg->get_child_count(); i++) {
		_import_scene_parse_node(in_library, mesh_instances, in_scene_arg->get_child(i), in_merge, in_apply_xforms);
	}

	// Generate previews.

	Vector<Ref<Mesh>> meshes;
	Vector<Transform3D> transforms;
	Vector<int> ids = in_library->get_item_list();
	for (const int &E : ids) {
		if (mesh_instances.find(E)) {
			meshes.push_back(in_library->get_item_mesh(E));
			transforms.push_back(mesh_instances[E]->get_transform());
		}
	}

	Vector<Ref<Texture2D>> textures = EditorInterface::get_singleton()->make_mesh_previews(meshes, &transforms, GET_EDITOR_SETTING("editors/grid_map/preview_size"));
	int idx = 0;
	for (const int &E : ids) {
		if (mesh_instances.find(E)) {
			in_library->set_item_preview(E, textures[idx]);
			idx++;
		}
	}
}

void MeshLibraryEditor::_import_scene_cbk(const String &in_str) {
	Ref<Prefab> ps = ResourceLoader::load(in_str, "Prefab");
	RETURN_IF(ps.is_null());

	Entity *scene = ps->instantiate();
	RETURN_IF_NULL_MSG(scene, "Cannot create an instance from Prefab '" + in_str + "'.");

	// Preserve the data from the current library.
	Ref<MeshLibrary> old_lib;
	old_lib = mesh_library->duplicate();

	_import_scene(scene, mesh_library, import_update, apply_xforms);

	heap_delete(scene);
	mesh_library->set_meta("_editor_source_scene", in_str);

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Import MeshLibrary from scene"));
	undo_redo->add_do_method(*mesh_library, "copy_from_resource", *mesh_library->duplicate());
	undo_redo->add_undo_method(*mesh_library, "copy_from_resource", old_lib);
	undo_redo->commit_action(false);

	import_scene->get_popup()->set_item_disabled(import_scene->get_popup()->get_item_index(MENU_OPTION_UPDATE_FROM_SCENE), false);
}

void MeshLibraryEditor::_import_scene_parse_node(Ref<MeshLibrary> in_library, HashMap<int, MeshInstance3D *> &in_mesh_instances, Entity *in_node_arg, bool in_merge, bool in_apply_xforms) {
	MeshInstance3D *mesh_instance_node = Object::cast_to<MeshInstance3D>(in_node_arg);

	if (!mesh_instance_node) {
		// No MeshInstance so search deeper.
		for (int i = 0; i < in_node_arg->get_child_count(); i++) {
			_import_scene_parse_node(in_library, in_mesh_instances, in_node_arg->get_child(i), in_merge, in_apply_xforms);
		}
		return;
	}

	Ref<Mesh> source_mesh = mesh_instance_node->get_mesh();
	if (source_mesh.is_null()) {
		return;
	}

	int item_id = in_library->find_item_by_name(mesh_instance_node->get_name());
	if (item_id < 0) {
		item_id = in_library->get_last_unused_item_id();
		in_library->create_item(item_id);
		in_library->set_item_name(item_id, mesh_instance_node->get_name());
	} else if (!in_merge) {
		PRINT_WARNING(vformat("MeshLibrary export found a MeshInstance3D with a duplicated name '%s' in the exported scene that overrides a previously parsed MeshInstance3D item with the same name.", mesh_instance_node->get_name()));
	}
	in_mesh_instances[item_id] = mesh_instance_node;

	Ref<Mesh> item_mesh = source_mesh->duplicate();
	for (int i = 0; i < item_mesh->get_surface_count(); i++) {
		Ref<Material> surface_override_material = mesh_instance_node->get_surface_override_material(i);
		if (surface_override_material.is_valid()) {
			item_mesh->surface_set_material(i, surface_override_material);
		}
	}
	in_library->set_item_mesh(item_id, item_mesh);

	GeometryInstance3D::ShadowCastingSetting gi3d_cast_shadows_setting = mesh_instance_node->get_cast_shadows_setting();
	switch (gi3d_cast_shadows_setting) {
		case GeometryInstance3D::ShadowCastingSetting::SHADOW_CASTING_SETTING_OFF: {
			in_library->set_item_mesh_cast_shadow(item_id, RenderingSystemEnums::ShadowCastingSetting::SHADOW_CASTING_SETTING_OFF);
		} break;
		case GeometryInstance3D::ShadowCastingSetting::SHADOW_CASTING_SETTING_ON: {
			in_library->set_item_mesh_cast_shadow(item_id, RenderingSystemEnums::ShadowCastingSetting::SHADOW_CASTING_SETTING_ON);
		} break;
		case GeometryInstance3D::ShadowCastingSetting::SHADOW_CASTING_SETTING_DOUBLE_SIDED: {
			in_library->set_item_mesh_cast_shadow(item_id, RenderingSystemEnums::ShadowCastingSetting::SHADOW_CASTING_SETTING_DOUBLE_SIDED);
		} break;
		case GeometryInstance3D::ShadowCastingSetting::SHADOW_CASTING_SETTING_SHADOWS_ONLY: {
			in_library->set_item_mesh_cast_shadow(item_id, RenderingSystemEnums::ShadowCastingSetting::SHADOW_CASTING_SETTING_SHADOWS_ONLY);
		} break;
		default: {
			in_library->set_item_mesh_cast_shadow(item_id, RenderingSystemEnums::ShadowCastingSetting::SHADOW_CASTING_SETTING_ON);
		} break;
	}

	Transform3D item_mesh_transform;
	if (in_apply_xforms) {
		item_mesh_transform = mesh_instance_node->get_transform();
	}
	in_library->set_item_mesh_transform(item_id, item_mesh_transform);

	Vector<MeshLibrary::ShapeData> collisions;
	for (int i = 0; i < mesh_instance_node->get_child_count(); i++) {
		StaticBody3D *static_body_node = Object::cast_to<StaticBody3D>(mesh_instance_node->get_child(i));
		if (!static_body_node) {
			continue;
		}
		List<uint32_t> shapes;
		static_body_node->get_shape_owners(&shapes);
		for (uint32_t &E : shapes) {
			if (static_body_node->is_shape_owner_disabled(E)) {
				continue;
			}
			Transform3D shape_transform;
			if (in_apply_xforms) {
				shape_transform = mesh_instance_node->get_transform();
			}
			shape_transform *= static_body_node->get_transform() * static_body_node->shape_owner_get_transform(E);
			for (int k = 0; k < static_body_node->shape_owner_get_shape_count(E); k++) {
				Ref<Shape3D> collision_shape = static_body_node->shape_owner_get_shape(E, k);
				if (collision_shape.is_null()) {
					continue;
				}
				MeshLibrary::ShapeData shape_data;
				shape_data.shape = collision_shape;
				shape_data.local_transform = shape_transform;
				collisions.push_back(shape_data);
			}
		}
	}
	in_library->set_item_shapes(item_id, collisions);

	for (int i = 0; i < mesh_instance_node->get_child_count(); i++) {
		NavigationRegion3D *navigation_region_node = Object::cast_to<NavigationRegion3D>(mesh_instance_node->get_child(i));
		if (!navigation_region_node) {
			continue;
		}
		Ref<NavigationMesh> navigation_mesh = navigation_region_node->get_navigation_mesh();
		if (navigation_mesh.is_valid()) {
			Transform3D navigation_mesh_transform = navigation_region_node->get_transform();
			in_library->set_item_navigation_mesh(item_id, navigation_mesh);
			in_library->set_item_navigation_mesh_transform(item_id, navigation_mesh_transform);
			break;
		}
	}
}

void MeshLibraryEditor::_icon_size_changed(float in_value) {
	mesh_items->set_icon_scale(in_value);
	_update_mesh_items();
}

void MeshLibraryEditor::_mesh_items_input(const Ref<InputEvent> &in_event) {
	// Zoom in/out using Ctrl + mouse wheel.
	const Ref<InputEventMouseButton> mb = in_event;
	if (mb.is_valid() && mb->is_pressed() && mb->is_command_or_control_pressed()) {
		if (mb->is_pressed() && mb->get_button_index() == MouseButton::WHEEL_UP) {
			zoom_widget->set_zoom(zoom_widget->get_zoom() + 0.2);
			zoom_widget->emit_signal(CACHED_NAME("zoom_changed"), zoom_widget->get_zoom());
			accept_event();
		}

		if (mb->is_pressed() && mb->get_button_index() == MouseButton::WHEEL_DOWN) {
			zoom_widget->set_zoom(zoom_widget->get_zoom() - 0.2);
			zoom_widget->emit_signal(CACHED_NAME("zoom_changed"), zoom_widget->get_zoom());
			accept_event();
		}
	}
}

void MeshLibraryEditor::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_TRANSLATION_CHANGED: {
			DocData::ClassDoc *meshlib_docs = EditorHelp::get_doc_data()->class_list.getptr("MeshLibrary");
			if (meshlib_docs) {
				for (const DocData::PropertyDoc &prop : meshlib_docs->properties) {
					inspector->add_custom_property_description("MeshLibraryItem", prop.name.replace_first("item/{index}/", ""), DTR(prop.description));
				}
			}
		} break;

		case NOTIFICATION_THEME_CHANGED: {
			add_item->set_button_icon(get_editor_theme_icon(CACHED_NAME("Add")));
			remove_item->set_button_icon(get_editor_theme_icon(CACHED_NAME("Remove")));
		} break;
	}
}

void MeshLibraryEditor::register_members() {
	ClassRegistry::bind_method(D_METHOD("_update_mesh_items", "reselect"), &MeshLibraryEditor::_update_mesh_items, DEFVAL(true));
	ClassRegistry::bind_method(D_METHOD("_select_item_and_button", "id", "library"), &MeshLibraryEditor::_select_item_and_button, DEFVAL(Ref<MeshLibrary>()));
	ClassRegistry::bind_method(D_METHOD("_select_prev_item_and_button", "id", "library"), &MeshLibraryEditor::_select_prev_item_and_button, DEFVAL(Ref<MeshLibrary>()));
}

MeshLibraryEditor::MeshLibraryEditor() {
	set_name(TTRC("MeshLibrary"));
	set_icon_name("MeshLibraryEditor");
	set_default_slot(EditorDock::DOCK_SLOT_BOTTOM);
	set_available_layouts(EditorDock::DOCK_LAYOUT_HORIZONTAL | EditorDock::DOCK_LAYOUT_FLOATING);
	set_global(false);
	set_transient(true);
	set_custom_minimum_size(Size2(0, 200 * EDSCALE));

	VBoxContainer *vb = heap_new(VBoxContainer);
	add_child(vb);

	HBoxContainer *toolbar = heap_new(HBoxContainer);
	vb->add_child(toolbar);

	add_item = heap_new(Button);
	add_item->set_text(TTRC("Add"));
	add_item->set_theme_type_variation(SCENE_NAME(FlatButton));
	add_item->connect(SCENE_NAME(pressed), member_callable(this, &MeshLibraryEditor::_menu_cbk).bind(MENU_OPTION_ADD_ITEM));
	toolbar->add_child(add_item);

	remove_item = heap_new(Button);
	remove_item->set_text(TTRC("Remove"));
	remove_item->set_disabled(true);
	remove_item->set_theme_type_variation(SCENE_NAME(FlatButton));
	remove_item->connect(SCENE_NAME(pressed), member_callable(this, &MeshLibraryEditor::_menu_cbk).bind(MENU_OPTION_REMOVE_ITEM));
	toolbar->add_child(remove_item);

	toolbar->add_child(heap_new(VSeparator));

	import_scene = heap_new(MenuButton);
	import_scene->set_text(TTRC("Import"));
	import_scene->set_flat(false);
	import_scene->set_theme_type_variation(SCENE_NAME(FlatButton));
	toolbar->add_child(import_scene);

	import_scene->get_popup()->add_item(TTRC("Import from Scene (Ignore Transforms)"), MENU_OPTION_IMPORT_FROM_SCENE);
	import_scene->get_popup()->add_item(TTRC("Import from Scene (Apply Transforms)"), MENU_OPTION_IMPORT_FROM_SCENE_APPLY_XFORMS);
	import_scene->get_popup()->add_separator();
	import_scene->get_popup()->add_item(TTRC("Update from Scene"), MENU_OPTION_UPDATE_FROM_SCENE);
	import_scene->get_popup()->set_item_disabled(-1, true);
	import_scene->get_popup()->connect(SCENE_NAME(id_pressed), member_callable(this, &MeshLibraryEditor::_menu_cbk));

	toolbar->add_spacer();

	update_items_delay = heap_new(Timer);
	update_items_delay->set_wait_time(UPDATE_ITEMS_DELAY_TIMEOUT);
	update_items_delay->set_one_shot(true);
	update_items_delay->connect("timeout", member_callable(this, &MeshLibraryEditor::_update_mesh_items).bind(true, Ref<MeshLibrary>()));
	add_child(update_items_delay);

	search_box = heap_new(FilterLineEdit);
	search_box->set_placeholder(TTRC("Filter Meshes"));
	search_box->set_accessibility_name(TTRC("Filter Meshes"));
	search_box->add_theme_constant_override("minimum_character_width", 10);
	search_box->set_h_size_flags(SIZE_EXPAND_FILL);
	toolbar->add_child(search_box);
	search_box->connect(SCENE_NAME(text_changed), member_callable(update_items_delay, &Timer::start).bind(UPDATE_ITEMS_DELAY_TIMEOUT).unbind(1));

	zoom_widget = heap_new(EditorZoomWidget);
	zoom_widget->setup_zoom_limits(0.2, 4);
	zoom_widget->connect("zoom_changed", member_callable(this, &MeshLibraryEditor::_icon_size_changed));
	zoom_widget->set_shortcut_context(this);
	toolbar->add_child(zoom_widget);

	item_split = heap_new(HSplitContainer);
	item_split->set_v_size_flags(SIZE_EXPAND_FILL);
	vb->add_child(item_split);
	item_split->hide();

	mesh_items = heap_new(ItemList);
	mesh_items->set_max_columns(0);
	mesh_items->set_icon_mode(ItemList::ICON_MODE_TOP);
	mesh_items->set_max_text_lines(2);
	mesh_items->set_theme_type_variation("ItemListSecondary");
	mesh_items->set_h_size_flags(SIZE_EXPAND_FILL);
	mesh_items->set_custom_minimum_size(Size2(100 * EDSCALE, 0));
	mesh_items->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	item_split->add_child(mesh_items);
	mesh_items->connect(SCENE_NAME(item_selected), member_callable(this, &MeshLibraryEditor::_mesh_items_cbk));
	mesh_items->connect(SCENE_NAME(gui_input), member_callable(this, &MeshLibraryEditor::_mesh_items_input));

	search_box->set_forward_control(mesh_items);

	inspector = heap_new(EditorInspector);
	inspector->set_use_doc_hints(true);
	inspector->set_theme_type_variation("ScrollContainerSecondary");
	inspector->set_h_size_flags(SIZE_EXPAND_FILL);
	inspector->set_stretch_ratio(0.3);
	inspector->set_custom_minimum_size(Size2(100 * EDSCALE, 0));
	item_split->add_child(inspector);

	empty_lib = heap_new(Label);
	empty_lib->set_text(TTRC("No items found inside the MeshLibrary.\nYou can add some by using the Add button on the left, or by importing them from a scene file via the Import menu."));
	empty_lib->set_focus_mode(FOCUS_ACCESSIBILITY);
	empty_lib->set_autowrap_mode(TextSystem::AUTOWRAP_WORD_SMART);
	empty_lib->set_text_overrun_behavior(TextSystem::OVERRUN_TRIM_ELLIPSIS);
	empty_lib->set_v_size_flags(SIZE_EXPAND_FILL);
	empty_lib->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	empty_lib->set_vertical_alignment(VERTICAL_ALIGNMENT_CENTER);
	vb->add_child(empty_lib);
	empty_lib->hide();

	file = heap_new(EditorFileDialog);
	file->set_file_mode(EditorFileDialog::FILE_MODE_OPEN_FILE);
	List<String> extensions;
	ResourceLoader::get_recognized_extensions_for_type("Prefab", &extensions);
	file->clear_filters();
	file->set_title(TTRC("Import Scene"));
	for (const String &extension : extensions) {
		file->add_filter("*." + extension, extension.to_upper());
	}
	add_child(file);
	file->connect("file_selected", member_callable(this, &MeshLibraryEditor::_import_scene_cbk));

	cd_update = heap_new(ConfirmationDialog);
	add_child(cd_update);
	cd_update->set_ok_button_text(TTRC("Apply without Transforms"));
	cd_update->get_ok_button()->connect(SCENE_NAME(pressed), member_callable(this, &MeshLibraryEditor::_menu_update_confirm).bind(false));
	cd_update->add_button(TTRC("Apply with Transforms"))->connect(SCENE_NAME(pressed), member_callable(this, &MeshLibraryEditor::_menu_update_confirm).bind(true));
}

////////////////

void MeshLibraryEditorPlugin::edit(Object *in_node_arg) {
	Ref<MeshLibrary> ml = Object::cast_to<MeshLibrary>(in_node_arg);
	if (ml.is_valid()) {
		mesh_library_editor->edit(ml);
	}
}

bool MeshLibraryEditorPlugin::handles(Object *in_object) const {
	return in_object && in_object->is_class("MeshLibrary");
}

void MeshLibraryEditorPlugin::make_visible(bool in_visible) {
	if (in_visible) {
		mesh_library_editor->make_visible();
	} else {
		mesh_library_editor->close();
	}
}

void MeshLibraryEditorPlugin::open_editor() {
	mesh_library_editor->open();
}

MeshLibraryEditorPlugin::MeshLibraryEditorPlugin() {
	singleton = this;

	mesh_library_editor = heap_new(MeshLibraryEditor);
	EditorDockManager::get_singleton()->add_dock(mesh_library_editor);
	mesh_library_editor->close();
}
