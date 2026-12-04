/**************************************************************************/
/*  editor_interface.cpp                                                  */

#include "editor_interface.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "editor/docks/editor_dock_manager.h"
#include "editor/docks/filesystem_dock.h"
#include "editor/docks/inspector_dock.h"
#include "editor/editor_main_screen.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/file_system/editor_paths.h"
#include "editor/inspector/editor_preview_plugins.h"
#include "editor/inspector/editor_resource_preview.h"
#include "editor/inspector/property_selector.h"
#include "editor/run/editor_run_bar.h"
#include "editor/scene/editor_scene_tabs.h"
#include "editor/scene/planar/scene_paint_planar_editor_plugin.h"
#include "editor/scene/spatial/entity_spatial_editor_plugin.h"
#include "editor/scene/spatial/entity_spatial_editor_viewport.h"
#include "editor/scene/stage_editor.h"
#include "editor/settings/editor_command_palette.h"
#include "editor/settings/editor_feature_profile.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/create_dialog.h"
#include "editor/widgets/editor_quick_open_dialog.h"
#include "editor/widgets/editor_toaster.h"
#include "scene/resources/image_texture.h"
#include "scene/resources/prefab.h"
#include "scene/resources/theme.h"
#include "scene/spatial/light_spatial.h"
#include "scene/spatial/visual_instance_spatial.h"
#include "scene/stage/window.h"
#include "scene/ui/box_container.h"
#include "scene/ui/control.h"
#include "startup/main.h"
#include "systems/display/display_system.h"
#include "systems/rendering/rendering_system.h"

EditorInterface *EditorInterface::singleton = nullptr;

bool EditorInterface::is_exiting() const {
	return EditorNode::get_singleton()->is_exiting();
}

void EditorInterface::restart_editor(bool in_save) {
	if (in_save) {
		EditorNode::get_singleton()->save_all_scenes();
	}
	EditorNode::get_singleton()->restart_editor();
}

// Editor tools.

EditorCommandPalette *EditorInterface::get_command_palette() const {
	return EditorCommandPalette::get_singleton();
}

EditorFileSystem *EditorInterface::get_resource_filesystem() const {
	return EditorFileSystem::get_singleton();
}

EditorPaths *EditorInterface::get_editor_paths() const {
	return EditorPaths::get_singleton();
}

EditorResourcePreview *EditorInterface::get_resource_previewer() const {
	return EditorResourcePreview::get_singleton();
}

EditorSelection *EditorInterface::get_selection() const {
	return EditorNode::get_singleton()->get_editor_selection();
}

Ref<EditorSettings> EditorInterface::get_editor_settings() const {
	return EditorSettings::get_singleton();
}

EditorToaster *EditorInterface::get_editor_toaster() const {
	return EditorToaster::get_singleton();
}

EditorUndoRedoManager *EditorInterface::get_editor_undo_redo() const {
	return EditorUndoRedoManager::get_singleton();
}

ScenePaint2DEditor *EditorInterface::get_scene_paint_2d() const {
	return ScenePaint2DEditor::get_singleton();
}

AABB EditorInterface::_calculate_aabb_for_scene(Entity *in_node_arg, AABB &in_scene_aabb) {
	GeometryInstance3D *geom_node = Object::cast_to<GeometryInstance3D>(in_node_arg);
	if (geom_node != nullptr) {
		Transform3D accum_xform;
		Entity3D *base = geom_node;
		while (base) {
			accum_xform = base->get_transform() * accum_xform;
			base = Object::cast_to<Entity3D>(base->get_parent());
		}

		AABB aabb = accum_xform.xform(geom_node->get_aabb());
		in_scene_aabb.merge_with(aabb);
	}

	for (int i = 0; i < in_node_arg->get_child_count(); i++) {
		in_scene_aabb = _calculate_aabb_for_scene(in_node_arg->get_child(i), in_scene_aabb);
	}

	return in_scene_aabb;
}

TypedArray<Texture2D> EditorInterface::_make_mesh_previews(const TypedArray<Mesh> &in_meshes, int in_preview_size) {
	Vector<Ref<Mesh>> meshes;

	for (int i = 0; i < in_meshes.size(); i++) {
		meshes.push_back(in_meshes[i]);
	}

	Vector<Ref<Texture2D>> textures = make_mesh_previews(meshes, nullptr, in_preview_size);
	TypedArray<Texture2D> ret;
	for (int i = 0; i < textures.size(); i++) {
		ret.push_back(textures[i]);
	}

	return ret;
}

Vector<Ref<Texture2D>> EditorInterface::make_mesh_previews(const Vector<Ref<Mesh>> &in_meshes, Vector<Transform3D> *in_transforms, int in_preview_size) {
	int size = in_preview_size;

	RID scenario = RS::get_singleton()->scenario_create();

	RID viewport = RS::get_singleton()->viewport_create();
	RS::get_singleton()->viewport_set_update_mode(viewport, RenderingSystemEnums::VIEWPORT_UPDATE_ALWAYS);
	RS::get_singleton()->viewport_set_scenario(viewport, scenario);
	RS::get_singleton()->viewport_set_size(viewport, size, size);
	RS::get_singleton()->viewport_set_transparent_background(viewport, true);
	RS::get_singleton()->viewport_set_active(viewport, true);
	RID viewport_texture = RS::get_singleton()->viewport_get_texture(viewport);

	RID camera = RS::get_singleton()->camera_create();
	RS::get_singleton()->viewport_attach_camera(viewport, camera);

	RID light = RS::get_singleton()->directional_light_create();
	RID light_instance = RS::get_singleton()->instance_create2(light, scenario);

	RID light2 = RS::get_singleton()->directional_light_create();
	RS::get_singleton()->light_set_color(light2, Color(0.7, 0.7, 0.7));
	RID light_instance2 = RS::get_singleton()->instance_create2(light2, scenario);

	EditorProgress ep("mlib", TTR("Creating Mesh Previews"), in_meshes.size());

	Vector<Ref<Texture2D>> textures;

	for (int i = 0; i < in_meshes.size(); i++) {
		const Ref<Mesh> &mesh = in_meshes[i];
		if (mesh.is_null()) {
			textures.push_back(Ref<Texture2D>());
			continue;
		}

		Transform3D mesh_xform;
		if (in_transforms != nullptr) {
			mesh_xform = (*in_transforms)[i];
		}

		RID inst = RS::get_singleton()->instance_create2(mesh->get_rid(), scenario);
		RS::get_singleton()->instance_set_transform(inst, mesh_xform);

		AABB aabb = mesh->get_aabb();
		Vector3 ofs = aabb.get_center();
		aabb.position -= ofs;
		Transform3D xform;
		xform.basis = Basis().rotated(Vector3(0, 1, 0), -Math::PI / 6);
		xform.basis = Basis().rotated(Vector3(1, 0, 0), Math::PI / 6) * xform.basis;
		AABB rot_aabb = xform.xform(aabb);
		float m = MAX(rot_aabb.size.x, rot_aabb.size.y) * 0.5;
		if (m == 0) {
			textures.push_back(Ref<Texture2D>());
			continue;
		}
		xform.origin = -xform.basis.xform(ofs); //-ofs*m;
		xform.origin.z -= rot_aabb.size.z * 2;
		xform.invert();
		xform = mesh_xform * xform;

		RS::get_singleton()->camera_set_transform(camera, xform * Transform3D(Basis(), Vector3(0, 0, 3)));
		RS::get_singleton()->camera_set_orthogonal(camera, m * 2, 0.01, 1000.0);

		RS::get_singleton()->instance_set_transform(light_instance, xform * Transform3D().looking_at(Vector3(-2, -1, -1), Vector3(0, 1, 0)));
		RS::get_singleton()->instance_set_transform(light_instance2, xform * Transform3D().looking_at(Vector3(+1, -1, -2), Vector3(0, 1, 0)));

		ep.step(TTR("Thumbnail..."), i);
		DisplaySystem::get_singleton()->process_events();
		Main::iteration();
		Main::iteration();
		Ref<Image> img = RS::get_singleton()->texture_2d_get(viewport_texture);
		CONTINUE_IF(img.is_null() || img->is_empty());
		Ref<ImageTexture> it = ImageTexture::create_from_image(img);

		RS::get_singleton()->free_rid(inst);

		textures.push_back(it);
	}

	RS::get_singleton()->free_rid(viewport);
	RS::get_singleton()->free_rid(light);
	RS::get_singleton()->free_rid(light_instance);
	RS::get_singleton()->free_rid(light2);
	RS::get_singleton()->free_rid(light_instance2);
	RS::get_singleton()->free_rid(camera);
	RS::get_singleton()->free_rid(scenario);

	return textures;
}

void EditorInterface::make_scene_preview(const String &in_path, Entity *in_scene_arg, int in_preview_size) {
	if (!Engine::get_singleton()->is_editor_hint() || !DisplaySystem::get_singleton()->window_can_draw()) {
		return;
	}
	RETURN_IF_MSG(in_path.is_empty(), "Path is empty, cannot generate preview.");
	RETURN_IF_NULL_MSG(in_scene_arg, "The provided scene is null, cannot generate preview.");
	RETURN_IF_MSG(in_scene_arg->is_inside_stage(), "The scene must not be inside the tree.");
	RETURN_IF_NULL_MSG(EditorNode::get_singleton(), "EditorNode doesn't exist.");

	SubViewport *sub_viewport_node = heap_new(SubViewport);
	AABB scene_aabb = AABB(Vector3(-0.001f, -0.001f, -0.001f), Vector3(0.002f, 0.002f, 0.002f));
	scene_aabb = _calculate_aabb_for_scene(in_scene_arg, scene_aabb);

	sub_viewport_node->set_update_mode(SubViewport::UPDATE_ALWAYS);
	sub_viewport_node->set_size(Vector2i(in_preview_size, in_preview_size));
	sub_viewport_node->set_transparent_background(false);
	Ref<World3D> world;
	world.instantiate();
	sub_viewport_node->set_world_3d(world);

	EditorNode::get_singleton()->add_child(sub_viewport_node);
	Ref<Environment> env;
	env.instantiate();
	env->set_background(Environment::BG_CLEAR_COLOR);

	Ref<CameraAttributesPractical> camera_attributes;
	camera_attributes.instantiate();

	Entity3D *root = heap_new(Entity3D);
	root->set_name("Root");
	sub_viewport_node->add_child(root);

	Camera3D *camera = heap_new(Camera3D);
	camera->set_environment(env);
	camera->set_attributes(camera_attributes);
	camera->set_name("Camera3D");
	root->add_child(camera);
	camera->set_current(true);

	camera->set_position(Vector3(0.0, 0.0, 3.0));

	DirectionalLight3D *light = heap_new(DirectionalLight3D);
	light->set_name("Light");
	DirectionalLight3D *light2 = heap_new(DirectionalLight3D);
	light2->set_name("Light2");
	light2->set_color(Color(0.7, 0.7, 0.7, 1.0));

	root->add_child(light);
	root->add_child(light2);

	sub_viewport_node->add_child(in_scene_arg);

	// Calculate the camera and lighting position based on the size of the scene.
	Vector3 center = scene_aabb.get_center();
	float camera_size = scene_aabb.get_longest_axis_size();

	const float cam_rot_x = -Math::PI / 4;
	const float cam_rot_y = -Math::PI / 4;

	camera->set_orthogonal(camera_size * 2.0, 0.0001, camera_size * 2.0);

	Transform3D xf;
	xf.basis = Basis(Vector3(0, 1, 0), cam_rot_y) * Basis(Vector3(1, 0, 0), cam_rot_x);
	xf.origin = center;
	xf.translate_local(0, 0, camera_size);

	camera->set_transform(xf);

	Transform3D xform;
	xform.basis = Basis().rotated(Vector3(0, 1, 0), -Math::PI / 6);
	xform.basis = Basis().rotated(Vector3(1, 0, 0), Math::PI / 6) * xform.basis;

	light->set_transform(xform * Transform3D().looking_at(Vector3(-2, -1, -1), Vector3(0, 1, 0)));
	light2->set_transform(xform * Transform3D().looking_at(Vector3(+1, -1, -2), Vector3(0, 1, 0)));

	// Update the renderer to get the screenshot.
	DisplaySystem::get_singleton()->process_events();
	Main::iteration();
	Main::iteration();

	// Get the texture.
	Ref<Texture2D> texture = sub_viewport_node->get_texture();
	RETURN_IF_MSG(texture.is_null(), "Failed to get texture from sub_viewport_node.");

	// Remove the initial scene node.
	sub_viewport_node->remove_child(in_scene_arg);

	// Cleanup the viewport.
	if (sub_viewport_node) {
		if (sub_viewport_node->get_parent()) {
			sub_viewport_node->get_parent()->remove_child(sub_viewport_node);
		}
		sub_viewport_node->queue_destroy();
		sub_viewport_node = nullptr;
	}

	// Now generate the cache image.
	Ref<Image> img = texture->get_image();
	if (img.is_valid() && img->get_width() > 0 && img->get_height() > 0) {
		img = img->duplicate();

		int preview_size = GET_EDITOR_SETTING("filesystem/file_dialog/thumbnail_size");
		preview_size *= EDSCALE;

		int vp_size = MIN(img->get_width(), img->get_height());
		int x = (img->get_width() - vp_size) / 2;
		int y = (img->get_height() - vp_size) / 2;

		if (vp_size < preview_size) {
			img->crop_from_point(x, y, vp_size, vp_size);
		} else {
			int ratio = vp_size / preview_size;
			int size = preview_size * MAX(1, ratio / 2);

			x = (img->get_width() - size) / 2;
			y = (img->get_height() - size) / 2;

			img->crop_from_point(x, y, size, size);
			img->resize(preview_size, preview_size, Image::INTERPOLATE_LANCZOS);
		}
		img->convert(Image::FORMAT_RGB8);

		String temp_path = EditorPaths::get_singleton()->get_cache_dir();
		String cache_base = ProjectSettings::get_singleton()->globalize_path(in_path).md5_text();
		cache_base = temp_path.path_join("resthumb-" + cache_base);

		post_process_preview(img);
		img->save_png(cache_base + ".png");
	}

	EditorResourcePreview::get_singleton()->check_for_invalidation(in_path);
	EditorFileSystem::get_singleton()->filesystem_changed();
}

void EditorInterface::add_root_entity(Entity *in_node_arg) {
	if (EditorNode::get_singleton()->get_edited_scene()) {
		PRINT_ERROR("EditorInterface::add_root_entity: The current scene already has a root node.");
		return;
	}

	const String &scene_path = in_node_arg->get_scene_file_path();
	if (!scene_path.is_empty()) {
		Ref<Prefab> scene = ResourceLoader::load(scene_path);
		if (scene.is_valid()) {
			heap_free(scene->instantiate(Prefab::GEN_EDIT_STATE_INSTANCE)); // Ensure node cache.

			in_node_arg->set_scene_inherited_state(scene->get_state());
			in_node_arg->set_scene_file_path(String());
		}
	}

	EditorNode::get_singleton()->set_edited_scene(in_node_arg);
	EditorUndoRedoManager::get_singleton()->set_history_as_unsaved(EditorNode::get_editor_data().get_current_edited_scene_history_id());
	EditorSceneTabs::get_singleton()->update_scene_tabs();
}

void EditorInterface::set_plugin_enabled(const String &in_plugin, bool in_enabled) {
	EditorNode::get_singleton()->set_addon_plugin_enabled(in_plugin, in_enabled, true);
}

bool EditorInterface::is_plugin_enabled(const String &in_plugin) const {
	return EditorNode::get_singleton()->is_addon_plugin_enabled(in_plugin);
}

// Editor GUI.

Ref<Theme> EditorInterface::get_editor_theme() const {
	return EditorNode::get_singleton()->get_editor_theme();
}

Control *EditorInterface::get_base_control() const {
	return EditorNode::get_singleton()->get_gui_base();
}

ScriptEditor *EditorInterface::get_script_editor() const {
	return ScriptEditor::get_singleton();
}

SubViewport *EditorInterface::get_editor_viewport_2d() const {
	return EditorNode::get_singleton()->get_scene_root();
}

SubViewport *EditorInterface::get_editor_viewport_3d(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, static_cast<int>(Entity3DEditor::VIEWPORTS_COUNT), nullptr);
	return Entity3DEditor::get_singleton()->get_editor_viewport(in_idx_arg)->get_viewport_node();
}

EditorDock *EditorInterface::get_dock_by_name(const String &in_name_arg) {
	return EditorDockManager::get_singleton()->get_dock_by_name(in_name_arg);
}

void EditorInterface::set_distraction_free_mode(bool in_enter) {
	EditorNode::get_singleton()->set_distraction_free_mode(in_enter);
}

bool EditorInterface::is_distraction_free_mode_enabled() const {
	return EditorNode::get_singleton()->is_distraction_free_mode_enabled();
}

bool EditorInterface::is_multi_window_enabled() const {
	return EditorNode::get_singleton()->is_multi_window_enabled();
}

float EditorInterface::get_editor_scale() const {
	return EDSCALE;
}

String EditorInterface::get_editor_language() const {
	return "en";
}

bool EditorInterface::is_entity_3d_snap_enabled() const {
	return Entity3DEditor::get_singleton()->is_snap_enabled();
}

real_t EditorInterface::get_entity_3d_translate_snap() const {
	return Entity3DEditor::get_singleton()->get_translate_snap();
}

real_t EditorInterface::get_entity_3d_rotate_snap() const {
	return Entity3DEditor::get_singleton()->get_rotate_snap();
}

real_t EditorInterface::get_entity_3d_scale_snap() const {
	return Entity3DEditor::get_singleton()->get_scale_snap();
}

void EditorInterface::popup_dialog(Window *in_dialog, const Rect2i &in_screen_rect) {
	in_dialog->popup_exclusive(EditorNode::get_singleton(), in_screen_rect);
}

void EditorInterface::popup_dialog_centered(Window *in_dialog, const Size2i &in_minsize) {
	in_dialog->popup_exclusive_centered(EditorNode::get_singleton(), in_minsize);
}

void EditorInterface::popup_dialog_centered_ratio(Window *in_dialog, float in_ratio) {
	in_dialog->popup_exclusive_centered_ratio(EditorNode::get_singleton(), in_ratio);
}

void EditorInterface::popup_dialog_centered_clamped(Window *in_dialog, const Size2i &in_size_arg, float in_fallback_ratio) {
	in_dialog->popup_exclusive_centered_clamped(EditorNode::get_singleton(), in_size_arg, in_fallback_ratio);
}

String EditorInterface::get_current_feature_profile() const {
	return EditorFeatureProfileManager::get_singleton()->get_current_profile_name();
}

void EditorInterface::set_current_feature_profile(const String &in_profile_name) {
	EditorFeatureProfileManager::get_singleton()->set_current_profile(in_profile_name, true);
}

// Editor dialogs.

void EditorInterface::popup_entity_selector(const Callable &in_callback, const TypedArray<StringName> &in_valid_types, Entity *in_current_value) {
	if (!node_selector) {
		node_selector = heap_new(StageDialog);
		get_base_control()->add_child(node_selector);
	}

	Vector<StringName> valid_types;
	int length = in_valid_types.size();
	valid_types.resize(length);
	for (int i = 0; i < length; i++) {
		valid_types.write[i] = in_valid_types[i];
	}
	node_selector->set_valid_types(valid_types);
	node_selector->popup_scenetree_dialog(in_current_value);

	const Callable callback = member_callable(this, &EditorInterface::_node_selected);
	node_selector->connect(CACHED_NAME("selected"), callback.bind(in_callback), CONNECT_DEFERRED);
	node_selector->connect(CACHED_NAME("canceled"), callback.bind(EntityPath(), in_callback), CONNECT_DEFERRED);
}

void EditorInterface::popup_property_selector(Object *in_object, const Callable &in_callback, const PackedInt32Array &in_type_filter, const String &in_current_value) {
	if (!property_selector) {
		property_selector = heap_new(PropertySelector);
		get_base_control()->add_child(property_selector);
	}

	Vector<Variant::Type> type_filter;
	int length = in_type_filter.size();
	type_filter.resize(length);
	for (int i = 0; i < length; i++) {
		type_filter.write[i] = (Variant::Type)in_type_filter[i];
	}
	property_selector->set_type_filter(type_filter);
	property_selector->select_property_from_instance(in_object, in_current_value);

	const Callable callback = member_callable(this, &EditorInterface::_property_selected);
	property_selector->connect(CACHED_NAME("selected"), callback.bind(in_callback), CONNECT_DEFERRED);
	property_selector->connect(CACHED_NAME("canceled"), callback.bind(String(), in_callback), CONNECT_DEFERRED);
}

void EditorInterface::popup_method_selector(Object *in_object, const Callable &in_callback, const String &in_current_value) {
	if (!method_selector) {
		method_selector = heap_new(PropertySelector);
		get_base_control()->add_child(method_selector);
	}

	method_selector->select_method_from_instance(in_object, in_current_value);

	const Callable callback = member_callable(this, &EditorInterface::_method_selected);
	method_selector->connect(CACHED_NAME("selected"), callback.bind(in_callback), CONNECT_DEFERRED);
	method_selector->connect(CACHED_NAME("canceled"), callback.bind(String(), in_callback), CONNECT_DEFERRED);
}

void EditorInterface::popup_quick_open(const Callable &in_callback, const TypedArray<StringName> &in_base_types) {
	StringName required_type = CACHED_NAME("Resource");
	Vector<StringName> base_types;
	if (in_base_types.is_empty()) {
		base_types.append(required_type);
	} else {
		for (int i = 0; i < in_base_types.size(); i++) {
			StringName type = in_base_types[i];
			RETURN_IF_MSG(!(ClassRegistry::is_parent_class(type, required_type) || EditorNode::get_editor_data().script_class_is_parent(type, required_type)), "Only types deriving from Resource are supported in the quick open dialog.");
			base_types.append(type);
		}
	}

	EditorQuickOpenDialog *quick_open = EditorNode::get_singleton()->get_quick_open_dialog();
	quick_open->connect(CACHED_NAME("canceled"), member_callable(this, &EditorInterface::_quick_open).bind(String(), in_callback));
	quick_open->popup_dialog(base_types, member_callable(this, &EditorInterface::_quick_open).bind(in_callback));
}

void EditorInterface::popup_create_dialog(const Callable &in_callback, const StringName &in_base_type, const String &in_current_type, const String &in_dialog_title, const TypedArray<StringName> &in_custom_type_blocklist) {
	if (!create_dialog) {
		create_dialog = heap_new(CreateDialog);
		get_base_control()->add_child(create_dialog);
	}

	HashSet<StringName> blocklist;
	for (const Variant &E : in_custom_type_blocklist) {
		blocklist.insert(E);
	}
	create_dialog->set_type_blocklist(blocklist);

	String safe_base_type = in_base_type;
	if (in_base_type.is_empty() || (!ClassRegistry::class_exists(in_base_type) && !ScriptSystem::is_global_class(in_base_type))) {
		PRINT_ERROR(vformat("Invalid base type '%s'. The base type has fallen back to 'Object'.", in_base_type));
		safe_base_type = "Object";
	}

	create_dialog->set_base_type(safe_base_type);
	create_dialog->popup_create(false, true, in_current_type, "");
	create_dialog->set_title(in_dialog_title.is_empty() ? vformat(TTR("Create New %s"), in_base_type) : in_dialog_title);

	const Callable callback = member_callable(this, &EditorInterface::_create_dialog_item_selected);
	create_dialog->connect(CACHED_NAME("create"), callback.bind(false, in_callback), CONNECT_DEFERRED);
	create_dialog->connect(CACHED_NAME("canceled"), callback.bind(true, in_callback), CONNECT_DEFERRED);
}

void EditorInterface::_node_selected(const EntityPath &in_node_path, const Callable &in_callback) {
	const Callable callback = member_callable(this, &EditorInterface::_node_selected);
	node_selector->disconnect(CACHED_NAME("selected"), callback);
	node_selector->disconnect(CACHED_NAME("canceled"), callback);

	if (in_node_path.is_empty()) {
		_call_dialog_callback(in_callback, EntityPath(), "node selection canceled");
	} else {
		const EntityPath path = get_edited_scene_root()->get_path().rel_path_to(in_node_path);
		_call_dialog_callback(in_callback, path, "node selected");
	}
}

void EditorInterface::_property_selected(const String &in_property_name, const Callable &in_callback) {
	const Callable callback = member_callable(this, &EditorInterface::_property_selected);
	property_selector->disconnect(CACHED_NAME("selected"), callback);
	property_selector->disconnect(CACHED_NAME("canceled"), callback);

	if (in_property_name.is_empty()) {
		_call_dialog_callback(in_callback, EntityPath(in_property_name).get_as_property_path(), "property selection canceled");
	} else {
		_call_dialog_callback(in_callback, EntityPath(in_property_name).get_as_property_path(), "property selected");
	}
}

void EditorInterface::_method_selected(const String &in_method_name, const Callable &in_callback) {
	const Callable callback = member_callable(this, &EditorInterface::_method_selected);
	method_selector->disconnect(CACHED_NAME("selected"), callback);
	method_selector->disconnect(CACHED_NAME("canceled"), callback);

	if (in_method_name.is_empty()) {
		_call_dialog_callback(in_callback, in_method_name, "method selection canceled");
	} else {
		_call_dialog_callback(in_callback, in_method_name, "method selected");
	}
}

void EditorInterface::_quick_open(const String &in_file_path, const Callable &in_callback) {
	EditorQuickOpenDialog *quick_open = EditorNode::get_singleton()->get_quick_open_dialog();
	quick_open->disconnect(CACHED_NAME("canceled"), member_callable(this, &EditorInterface::_quick_open));
	_call_dialog_callback(in_callback, in_file_path, "quick open");
}

void EditorInterface::_create_dialog_item_selected(bool in_is_canceled, const Callable &in_callback) {
	const Callable callback = member_callable(this, &EditorInterface::_create_dialog_item_selected);
	create_dialog->disconnect(CACHED_NAME("create"), callback);
	create_dialog->disconnect(CACHED_NAME("canceled"), callback);
	_call_dialog_callback(in_callback, in_is_canceled ? "" : create_dialog->get_selected_type(), "create dialog");
}

void EditorInterface::_call_dialog_callback(const Callable &in_callback, const Variant &in_selected, const String &in_context_arg) {
	Callable::CallError ce;
	Variant ret;
	const Variant *args[1] = { &in_selected };
	in_callback.callp(args, 1, ret, ce);
	if (ce.error != Callable::CallError::CALL_OK) {
		PRINT_ERROR(vformat("Error calling %s callback: %s", in_context_arg, Variant::get_callable_error_text(in_callback, args, 1, ce)));
	}
}

// Editor docks.

FileSystemDock *EditorInterface::get_file_system_dock() const {
	return FileSystemDock::get_singleton();
}

void EditorInterface::select_file(const String &in_file) {
	FileSystemDock::get_singleton()->select_file(in_file);
}

Vector<String> EditorInterface::get_selected_paths() const {
	return FileSystemDock::get_singleton()->get_selected_paths();
}

String EditorInterface::get_current_path() const {
	return FileSystemDock::get_singleton()->get_current_path();
}

String EditorInterface::get_current_directory() const {
	return FileSystemDock::get_singleton()->get_current_directory();
}

EditorInspector *EditorInterface::get_inspector() const {
	return InspectorDock::get_inspector_singleton();
}

// Object/Resource/Entity editing.

void EditorInterface::inspect_object(Object *in_obj, const String &in_for_property, bool in_inspector_only) {
	EditorNode::get_singleton()->push_item(in_obj, in_for_property, in_inspector_only);
}

void EditorInterface::edit_resource(const Ref<Resource> &in_resource) {
	EditorNode::get_singleton()->edit_resource(in_resource);
}

void EditorInterface::edit_entity(Entity *in_node_arg) {
	EditorNode::get_singleton()->edit_entity(in_node_arg);
}

void EditorInterface::edit_script(const Ref<Script> &in_script, int in_line, int in_col, bool in_grab_focus) {
	ScriptEditor::get_singleton()->edit(in_script, in_line - 1, in_col - 1, in_grab_focus);
}

void EditorInterface::open_scene_from_path(const String &scene_path, bool in_set_inherited) {
	if (EditorNode::get_singleton()->is_changing_scene()) {
		return;
	}
	EditorNode::get_singleton()->open_scene(scene_path, false, in_set_inherited);
}

void EditorInterface::reload_scene_from_path(const String &scene_path) {
	if (EditorNode::get_singleton()->is_changing_scene()) {
		return;
	}

	EditorNode::get_singleton()->reload_scene(scene_path);
}

void EditorInterface::set_object_edited(Object *in_object, bool in_edited) {
	RETURN_IF_NULL_MSG(in_object, "Cannot change edited status on a null object.");
	in_object->set_edited(in_edited);
}

bool EditorInterface::is_object_edited(Object *in_object) const {
	RETURN_VALUE_IF_NULL_MSG(in_object, false, "Cannot check edit status on a null object.");
	return in_object->is_edited();
}

Entity *EditorInterface::get_edited_scene_root() const {
	return EditorNode::get_singleton()->get_edited_scene();
}

PackedStringArray EditorInterface::get_open_scenes() const {
	PackedStringArray ret;
	Vector<EditorData::EditedScene> scenes = EditorNode::get_editor_data().get_edited_scenes();

	for (EditorData::EditedScene &edited_scene : scenes) {
		ret.push_back(edited_scene.path);
	}
	return ret;
}

PackedStringArray EditorInterface::get_unsaved_scenes() const {
	PackedStringArray ret;
	Vector<EditorData::EditedScene> scenes = EditorNode::get_editor_data().get_edited_scenes();

	for (int i = 0; i < scenes.size(); i++) {
		if (EditorNode::get_singleton()->is_scene_unsaved(i)) {
			ret.push_back(scenes[i].path);
		}
	}
	return ret;
}

TypedArray<Entity> EditorInterface::get_open_scene_roots() const {
	TypedArray<Entity> ret;
	Vector<EditorData::EditedScene> scenes = EditorNode::get_editor_data().get_edited_scenes();

	for (EditorData::EditedScene &edited_scene : scenes) {
		if (edited_scene.root == nullptr) {
			continue;
		}
		ret.push_back(edited_scene.root);
	}
	return ret;
}

Error EditorInterface::save_scene() {
	if (!get_edited_scene_root()) {
		return ERR_CANT_CREATE;
	}
	if (get_edited_scene_root()->get_scene_file_path().is_empty()) {
		return ERR_CANT_CREATE;
	}

	save_scene_as(get_edited_scene_root()->get_scene_file_path());
	return OK;
}

void EditorInterface::save_scene_as(const String &in_scene_arg, bool in_with_preview) {
	EditorNode::get_singleton()->save_scene_to_path(in_scene_arg, in_with_preview);
}

void EditorInterface::mark_scene_as_unsaved() {
	EditorUndoRedoManager::get_singleton()->set_history_as_unsaved(EditorNode::get_editor_data().get_current_edited_scene_history_id());
	EditorSceneTabs::get_singleton()->update_scene_tabs();
}

void EditorInterface::save_all_scenes() {
	EditorNode::get_singleton()->save_all_scenes();
}

Error EditorInterface::close_scene() {
	return EditorNode::get_singleton()->close_scene() ? OK : ERR_DOES_NOT_EXIST;
}

// Scene playback.

void EditorInterface::play_main_scene() {
	EditorRunBar::get_singleton()->play_main_scene();
}

void EditorInterface::play_current_scene() {
	EditorRunBar::get_singleton()->play_current_scene();
}

void EditorInterface::play_custom_scene(const String &scene_path) {
	EditorRunBar::get_singleton()->play_custom_scene(scene_path);
}

void EditorInterface::stop_playing_scene() {
	EditorRunBar::get_singleton()->stop_playing();
}

bool EditorInterface::is_playing_scene() const {
	return EditorRunBar::get_singleton()->is_playing();
}

String EditorInterface::get_playing_scene() const {
	return EditorRunBar::get_singleton()->get_playing_scene();
}

void EditorInterface::set_movie_maker_enabled(bool in_enabled) {
	EditorRunBar::get_singleton()->set_movie_maker_enabled(in_enabled);
}

bool EditorInterface::is_movie_maker_enabled() const {
	return EditorRunBar::get_singleton()->is_movie_maker_enabled();
}

void EditorInterface::get_argument_options(const StringName &in_function, int in_idx_arg, List<String> *out_options) const {
	const String pf = in_function;
	if (in_idx_arg == 0) {
		if (pf == "get_editor_viewport_3d") {
			for (uint32_t i = 0; i < Entity3DEditor::VIEWPORTS_COUNT; i++) {
				out_options->push_back(String::num_int64(i));
			}
		}
	}
	Object::get_argument_options(in_function, in_idx_arg, out_options);
}

// Base.

void EditorInterface::register_members() {
	ClassRegistry::bind_method(D_METHOD("is_exiting"), &EditorInterface::is_exiting);
	ClassRegistry::bind_method(D_METHOD("restart_editor", "save"), &EditorInterface::restart_editor, DEFVAL(true));

	// Editor tools.

	ClassRegistry::bind_method(D_METHOD("get_command_palette"), &EditorInterface::get_command_palette);
	ClassRegistry::bind_method(D_METHOD("get_resource_filesystem"), &EditorInterface::get_resource_filesystem);
	ClassRegistry::bind_method(D_METHOD("get_editor_paths"), &EditorInterface::get_editor_paths);
	ClassRegistry::bind_method(D_METHOD("get_resource_previewer"), &EditorInterface::get_resource_previewer);
	ClassRegistry::bind_method(D_METHOD("get_selection"), &EditorInterface::get_selection);
	ClassRegistry::bind_method(D_METHOD("get_editor_settings"), &EditorInterface::get_editor_settings);
	ClassRegistry::bind_method(D_METHOD("get_editor_toaster"), &EditorInterface::get_editor_toaster);
	ClassRegistry::bind_method(D_METHOD("get_editor_undo_redo"), &EditorInterface::get_editor_undo_redo);
	ClassRegistry::bind_method(D_METHOD("get_scene_paint_2d"), &EditorInterface::get_scene_paint_2d);

	ClassRegistry::bind_method(D_METHOD("make_mesh_previews", "meshes", "preview_size"), &EditorInterface::_make_mesh_previews);

	ClassRegistry::bind_method(D_METHOD("set_plugin_enabled", "plugin", "enabled"), &EditorInterface::set_plugin_enabled);
	ClassRegistry::bind_method(D_METHOD("is_plugin_enabled", "plugin"), &EditorInterface::is_plugin_enabled);

	// Editor GUI.

	ClassRegistry::bind_method(D_METHOD("get_editor_theme"), &EditorInterface::get_editor_theme);
	ClassRegistry::bind_method(D_METHOD("get_base_control"), &EditorInterface::get_base_control);
	ClassRegistry::bind_method(D_METHOD("get_script_editor"), &EditorInterface::get_script_editor);
	ClassRegistry::bind_method(D_METHOD("get_editor_viewport_2d"), &EditorInterface::get_editor_viewport_2d);
	ClassRegistry::bind_method(D_METHOD("get_editor_viewport_3d", "idx"), &EditorInterface::get_editor_viewport_3d, DEFVAL(0));

	ClassRegistry::bind_method(D_METHOD("get_dock_by_name", "name"), &EditorInterface::get_dock_by_name);
	ClassRegistry::bind_method(D_METHOD("set_distraction_free_mode", "enter"), &EditorInterface::set_distraction_free_mode);
	ClassRegistry::bind_method(D_METHOD("is_distraction_free_mode_enabled"), &EditorInterface::is_distraction_free_mode_enabled);
	ClassRegistry::bind_method(D_METHOD("is_multi_window_enabled"), &EditorInterface::is_multi_window_enabled);

	ClassRegistry::bind_method(D_METHOD("get_editor_scale"), &EditorInterface::get_editor_scale);
	ClassRegistry::bind_method(D_METHOD("get_editor_language"), &EditorInterface::get_editor_language);

	ClassRegistry::bind_method(D_METHOD("is_entity_3d_snap_enabled"), &EditorInterface::is_entity_3d_snap_enabled);
	ClassRegistry::bind_method(D_METHOD("get_entity_3d_translate_snap"), &EditorInterface::get_entity_3d_translate_snap);
	ClassRegistry::bind_method(D_METHOD("get_entity_3d_rotate_snap"), &EditorInterface::get_entity_3d_rotate_snap);
	ClassRegistry::bind_method(D_METHOD("get_entity_3d_scale_snap"), &EditorInterface::get_entity_3d_scale_snap);

	ClassRegistry::bind_method(D_METHOD("popup_dialog", "dialog", "rect"), &EditorInterface::popup_dialog, DEFVAL(Rect2i()));
	ClassRegistry::bind_method(D_METHOD("popup_dialog_centered", "dialog", "minsize"), &EditorInterface::popup_dialog_centered, DEFVAL(Size2i()));
	ClassRegistry::bind_method(D_METHOD("popup_dialog_centered_ratio", "dialog", "ratio"), &EditorInterface::popup_dialog_centered_ratio, DEFVAL(0.8));
	ClassRegistry::bind_method(D_METHOD("popup_dialog_centered_clamped", "dialog", "minsize", "fallback_ratio"), &EditorInterface::popup_dialog_centered_clamped, DEFVAL(Size2i()), DEFVAL(0.75));

	ClassRegistry::bind_method(D_METHOD("get_current_feature_profile"), &EditorInterface::get_current_feature_profile);
	ClassRegistry::bind_method(D_METHOD("set_current_feature_profile", "profile_name"), &EditorInterface::set_current_feature_profile);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "distraction_free_mode"), "set_distraction_free_mode", "is_distraction_free_mode_enabled");

	// Editor dialogs.

	ClassRegistry::bind_method(D_METHOD("popup_entity_selector", "callback", "valid_types", "current_value"), &EditorInterface::popup_entity_selector, DEFVAL(TypedArray<StringName>()), DEFVAL(Variant()));
	ClassRegistry::bind_method(D_METHOD("popup_property_selector", "object", "callback", "type_filter", "current_value"), &EditorInterface::popup_property_selector, DEFVAL(PackedInt32Array()), DEFVAL(String()));
	ClassRegistry::bind_method(D_METHOD("popup_method_selector", "object", "callback", "current_value"), &EditorInterface::popup_method_selector, DEFVAL(String()));
	ClassRegistry::bind_method(D_METHOD("popup_quick_open", "callback", "base_types"), &EditorInterface::popup_quick_open, DEFVAL(TypedArray<StringName>()));
	ClassRegistry::bind_method(D_METHOD("popup_create_dialog", "callback", "base_type", "current_type", "dialog_title", "type_blocklist"), &EditorInterface::popup_create_dialog, DEFVAL(""), DEFVAL(""), DEFVAL(""), DEFVAL(TypedArray<StringName>()));

	// Editor docks.

	ClassRegistry::bind_method(D_METHOD("get_file_system_dock"), &EditorInterface::get_file_system_dock);
	ClassRegistry::bind_method(D_METHOD("select_file", "file"), &EditorInterface::select_file);
	ClassRegistry::bind_method(D_METHOD("get_selected_paths"), &EditorInterface::get_selected_paths);
	ClassRegistry::bind_method(D_METHOD("get_current_path"), &EditorInterface::get_current_path);
	ClassRegistry::bind_method(D_METHOD("get_current_directory"), &EditorInterface::get_current_directory);

	ClassRegistry::bind_method(D_METHOD("get_inspector"), &EditorInterface::get_inspector);

	// Object/Resource/Entity editing.

	ClassRegistry::bind_method(D_METHOD("inspect_object", "object", "for_property", "inspector_only"), &EditorInterface::inspect_object, DEFVAL(String()), DEFVAL(false));

	ClassRegistry::bind_method(D_METHOD("edit_resource", "resource"), &EditorInterface::edit_resource);
	ClassRegistry::bind_method(D_METHOD("edit_entity", "node"), &EditorInterface::edit_entity);
	ClassRegistry::bind_method(D_METHOD("edit_script", "script", "line", "column", "grab_focus"), &EditorInterface::edit_script, DEFVAL(-1), DEFVAL(0), DEFVAL(true));
	ClassRegistry::bind_method(D_METHOD("open_scene_from_path", "scene_filepath", "set_inherited"), &EditorInterface::open_scene_from_path, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("reload_scene_from_path", "scene_filepath"), &EditorInterface::reload_scene_from_path);

	ClassRegistry::bind_method(D_METHOD("set_object_edited", "object", "edited"), &EditorInterface::set_object_edited);
	ClassRegistry::bind_method(D_METHOD("is_object_edited", "object"), &EditorInterface::is_object_edited);

	ClassRegistry::bind_method(D_METHOD("get_open_scenes"), &EditorInterface::get_open_scenes);
	ClassRegistry::bind_method(D_METHOD("get_unsaved_scenes"), &EditorInterface::get_unsaved_scenes);
	ClassRegistry::bind_method(D_METHOD("get_open_scene_roots"), &EditorInterface::get_open_scene_roots);
	ClassRegistry::bind_method(D_METHOD("get_edited_scene_root"), &EditorInterface::get_edited_scene_root);

	ClassRegistry::bind_method(D_METHOD("add_root_entity", "node"), &EditorInterface::add_root_entity);

	ClassRegistry::bind_method(D_METHOD("save_scene"), &EditorInterface::save_scene);
	ClassRegistry::bind_method(D_METHOD("save_scene_as", "path", "with_preview"), &EditorInterface::save_scene_as, DEFVAL(true));
	ClassRegistry::bind_method(D_METHOD("save_all_scenes"), &EditorInterface::save_all_scenes);
	ClassRegistry::bind_method(D_METHOD("close_scene"), &EditorInterface::close_scene);

	ClassRegistry::bind_method(D_METHOD("mark_scene_as_unsaved"), &EditorInterface::mark_scene_as_unsaved);

	// Scene playback.

	ClassRegistry::bind_method(D_METHOD("play_main_scene"), &EditorInterface::play_main_scene);
	ClassRegistry::bind_method(D_METHOD("play_current_scene"), &EditorInterface::play_current_scene);
	ClassRegistry::bind_method(D_METHOD("play_custom_scene", "scene_filepath"), &EditorInterface::play_custom_scene);
	ClassRegistry::bind_method(D_METHOD("stop_playing_scene"), &EditorInterface::stop_playing_scene);
	ClassRegistry::bind_method(D_METHOD("is_playing_scene"), &EditorInterface::is_playing_scene);
	ClassRegistry::bind_method(D_METHOD("get_playing_scene"), &EditorInterface::get_playing_scene);

	ClassRegistry::bind_method(D_METHOD("set_movie_maker_enabled", "enabled"), &EditorInterface::set_movie_maker_enabled);
	ClassRegistry::bind_method(D_METHOD("is_movie_maker_enabled"), &EditorInterface::is_movie_maker_enabled);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "movie_maker_enabled"), "set_movie_maker_enabled", "is_movie_maker_enabled");
}

void EditorInterface::create() {
	heap_new(EditorInterface);
}

void EditorInterface::free() {
	RETURN_IF_NULL(singleton);
	heap_delete(singleton);
}

EditorInterface::EditorInterface() {
	RETURN_IF(singleton != nullptr);
	singleton = this;
}
