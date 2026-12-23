/**************************************************************************/
/*  editor_node_save.cpp                                                  */

#include "core/config/project_settings.h"
#include "core/io/config_file.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/image.h"
#include "core/io/resource_saver.h"
#include "editor/animation/animation_player_editor_plugin.h"
#include "editor/editor_node.h"
#include "editor/editor_save_support.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/file_system/editor_paths.h"
#include "editor/file_system/project_card.h"
#include "editor/inspector/editor_preview_plugins.h"
#include "editor/inspector/editor_resource_preview.h"
#include "editor/run/editor_run_bar.h"
#include "editor/scene/canvas_item_editor_plugin.h"
#include "editor/scene/editor_scene_tabs.h"
#include "editor/scene/spatial/entity_spatial_editor_plugin.h"
#include "editor/scene/spatial/entity_spatial_editor_viewport.h"
#include "editor/script/script_editor_plugin.h"
#include "editor/settings/editor_feature_profile.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_file_dialog.h"
#include "editor/widgets/editor_toaster.h"
#include "scene/animation/animation_tree.h"
#include "scene/resources/prefab.h"

namespace {

using MixerBackup = Pair<AnimationMixer *, Ref<AnimatedValuesBackup>>;

// How many nodes of each kind decide which view takes the thumbnail.
struct NodeKindCounts {
	int canvas_items = 0;
	int spatials = 0;
};

NodeKindCounts count_node_kinds(const Entity *in_node, const Entity *in_scene_root) {
	NodeKindCounts counts;
	const bool belongs_to_scene = in_node == in_scene_root || in_node->get_owner() == in_scene_root;
	if (in_node->is_class("Viewport") || !belongs_to_scene) {
		return counts;
	}
	counts.canvas_items = in_node->is_class("CanvasItem") ? 1 : 0;
	counts.spatials = (counts.canvas_items == 0 && in_node->is_class("Entity3D")) ? 1 : 0;
	for (int i = 0; i < in_node->get_child_count(); i++) {
		const NodeKindCounts child = count_node_kinds(in_node->get_child(i), in_scene_root);
		counts.canvas_items += child.canvas_items;
		counts.spatials += child.spatials;
	}
	return counts;
}

// The project card shows the game's main scene. A project with no main scene yet shows the scene saved last.
bool is_card_scene(const String &in_file) {
	const String main_scene = ResourceUID::ensure_path_nocheck(GET_PROJECT_SETTING("application/run/main_scene"));
	return main_scene.is_empty() || main_scene == in_file;
}

// A square from the middle of the picture. A big picture is cut to a multiple of the target and scaled down.
void crop_to_thumbnail(Image &io_image, int in_target) {
	const int side = MIN(io_image.get_width(), io_image.get_height());
	const int crop = side < in_target ? side : in_target * MAX(1, side / in_target / 2);
	io_image.crop_from_point((io_image.get_width() - crop) / 2, (io_image.get_height() - crop) / 2, crop, crop);
	if (side >= in_target) {
		io_image.resize(in_target, in_target, Image::INTERPOLATE_LANCZOS);
	}
}

Ref<Prefab> prepare_scene_state(const String &in_file) {
	// Other scenes may reference the cached resource, so it is updated in place and drops its old state.
	Ref<Prefab> state = ResourceCache::get_ref(in_file);
	if (state.is_valid()) {
		state->recreate_state();
	} else {
		state.instantiate();
	}
	return state;
}

void warn_if_text_scene_is_large(const String &in_file) {
	if (!GET_EDITOR_SETTING("filesystem/on_save/warn_on_saving_large_text_resources")) {
		return;
	}
	if (!in_file.ends_with(".oscn") && !in_file.ends_with(".ores")) {
		return;
	}
	const int64_t size = FileAccess::get_size(in_file);
	if (size >= EditorSaveSupport::LARGE_TEXT_FILE_BYTES) {
		EditorToaster::get_singleton()->popup_str(
				vformat(TTR("The text-based scene at path \"%s\" is large on disk (%s), likely because it has embedded binary data.\nThis slows down scene saving and loading.\nConsider saving its binary subresource(s) to a binary `.oresb` file or saving the scene as a binary `.oscnb` file.\nThis warning can be disabled in the Editor Settings (FileSystem > On Save > Warn on Saving Large Text Resources)."), in_file, String::humanize_size(size)),
				EditorToaster::SEVERITY_WARNING);
	}
}

// A tree and its player would be reset twice, so the tree leaves it to the player.
bool is_reset_by_its_player(AnimationMixer *in_mixer) {
	const AnimationTree *tree = Object::cast_to<AnimationTree>(in_mixer);
	if (!tree) {
		return false;
	}
	const AnimationPlayer *player = Object::cast_to<AnimationPlayer>(tree->get_entity_or_null(tree->get_animation_player()));
	return player && player->is_active() && player->is_reset_on_save_enabled() && player->can_apply_reset();
}

// Animations play on top of the saved values, so they are reset to their first frame while the scene is written.
void reset_animation_mixers(const Entity *in_node, List<MixerBackup> &out_backups) {
	for (int i = 0; i < in_node->get_child_count(); i++) {
		Entity *child = in_node->get_child(i);
		AnimationMixer *mixer = Object::cast_to<AnimationMixer>(child);
		if (mixer && mixer->is_active() && mixer->is_reset_on_save_enabled() && mixer->can_apply_reset()) {
			if (is_reset_by_its_player(mixer)) {
				continue;
			}
			const Ref<AnimatedValuesBackup> backup = mixer->apply_reset();
			if (backup.is_valid()) {
				out_backups.push_back(MixerBackup(mixer, backup));
			}
		}
		reset_animation_mixers(child, out_backups);
	}
}

// Every file that holds an edited resource, found with one walk over the cache.
HashSet<String> collect_edited_resource_files() {
	List<Ref<Resource>> cached;
	ResourceCache::get_cached_resources(&cached);

	HashSet<String> files;
	for (const Ref<Resource> &resource : cached) {
		if (!resource->is_edited()) {
			continue;
		}
		const String path = resource->get_path();
		if (path.begins_with("res://")) {
			// A subresource is saved with the file that holds it.
			const int marker = path.find("::");
			files.insert(marker == -1 ? path : path.substr(0, marker));
		}
		resource->set_edited(false);
	}
	return files;
}

} //namespace

void EditorNode::_save_editor_states(const String &in_file, int in_idx_arg) {
	Entity *scene = editor_data.get_edited_scene_root(in_idx_arg);
	const bool is_current = in_idx_arg < 0 || editor_data.get_edited_scene() == in_idx_arg;
	if (is_current && !scene) {
		return;
	}

	Ref<ConfigFile> states;
	states.instantiate();
	Dictionary plugin_states;
	if (is_current) {
		plugin_states = editor_data.get_editor_plugin_states();
		TypedArray<EntityPath> selected_paths;
		for (Entity *selected : editor_selection->get_full_selected_node_list()) {
			selected_paths.push_back(scene->get_path_to(selected));
		}
		states->set_value("editor_states", "$selected_nodes", selected_paths);
	} else {
		plugin_states = editor_data.get_scene_editor_states_with_selection(in_idx_arg);
	}
	for (const KeyValue<Variant, Variant> &state : plugin_states) {
		states->set_value("editor_states", state.key, state.value);
	}

	const String path = EditorPaths::get_singleton()->get_project_settings_dir().path_join(in_file.get_file() + "-editstate-" + in_file.md5_text() + ".cfg");
	RETURN_IF_MSG(states->save(path) != OK, "Cannot save config file to '" + path + "'.");
}

bool EditorNode::_find_and_save_resource(Ref<Resource> in_res, HashMap<Ref<Resource>, bool> &processed, int32_t flags) {
	if (in_res.is_null()) {
		return false;
	}
	if (const bool *known = processed.getptr(in_res)) {
		return *known;
	}

	const bool edited = in_res->is_edited();
	in_res->set_edited(false);
	const bool subresource_edited = _find_and_save_edited_subresources(in_res.ptr(), processed, flags);

	// A resource with a file of its own is written here, and its owner has nothing left to save for it. A
	// built-in one reports its state to the owner, which writes it.
	const bool has_own_file = in_res->get_path().is_resource_file();
	if (has_own_file && (edited || subresource_edited)) {
		ResourceSaver::save(in_res, in_res->get_path(), flags);
	}
	const bool reported = !has_own_file && edited;
	processed[in_res] = reported;
	return reported;
}

bool EditorNode::_find_and_save_edited_subresources(Object *obj, HashMap<Ref<Resource>, bool> &processed, int32_t flags) {
	bool any_changed = false;
	const auto visit = [&](const Variant &in_value) {
		const Ref<Resource> resource = in_value;
		if (_find_and_save_resource(resource, processed, flags)) {
			any_changed = true;
		}
	};

	List<PropertyInfo> properties;
	obj->get_property_list(&properties);
	for (const PropertyInfo &property : properties) {
		if (!(property.usage & PROPERTY_USAGE_STORAGE)) {
			continue;
		}
		if (property.type == Variant::OBJECT) {
			visit(obj->get(property.name));
		} else if (property.type == Variant::ARRAY) {
			for (const Variant &item : Array(obj->get(property.name))) {
				visit(item);
			}
		} else if (property.type == Variant::DICTIONARY) {
			for (const KeyValue<Variant, Variant> &pair : Dictionary(obj->get(property.name))) {
				visit(pair.value);
			}
		}
	}
	return any_changed;
}

void EditorNode::_save_edited_subresources(Entity *scene, HashMap<Ref<Resource>, bool> &processed, int32_t flags) {
	_find_and_save_edited_subresources(scene, processed, flags);
	for (int i = 0; i < scene->get_child_count(); i++) {
		Entity *child = scene->get_child(i);
		if (child->get_owner() == editor_data.get_edited_scene_root()) {
			_save_edited_subresources(child, processed, flags);
		}
	}
}

Ref<Image> EditorNode::_capture_scene_image(int in_count_2d, int in_count_3d) {
	Ref<Image> image;
	if (in_count_2d == 0 && in_count_3d == 0) {
		// One black pixel, because the 2D editor may never have drawn and would give an invalid texture.
		image.instantiate();
		image->initialize_data(1, 1, false, Image::FORMAT_RGB8);
	} else if (in_count_3d < in_count_2d) {
		const Ref<ViewportTexture> texture = scene_root->get_texture();
		if (texture->get_width() > 0 && texture->get_height() > 0) {
			image = texture->get_image();
		}
	} else {
		// A feature profile can disable the 3D editor while its scenes still open. Saving such a scene must not
		// replace the preview with an empty view. Without a profile the 3D editor is on.
		const Ref<EditorFeatureProfile> profile = feature_profile_manager->get_current_profile();
		if (profile.is_null() || !profile->is_feature_disabled(EditorFeatureProfile::FEATURE_3D)) {
			image = Entity3DEditor::get_singleton()->get_editor_viewport(0)->get_viewport_node()->get_texture()->get_image();
		}
	}
	return image;
}

void EditorNode::_write_scene_thumbnail(const String &in_file, int in_idx_arg) {
	save_scene_progress->step(TTR("Analyzing"), 0);
	const NodeKindCounts counts = count_node_kinds(editor_data.get_edited_scene_root(), editor_data.get_edited_scene_root());

	save_scene_progress->step(TTR("Creating Thumbnail"), 1);
	Ref<Image> image = _capture_scene_image(counts.canvas_items, counts.spatials);
	if (image.is_null() || image->get_width() <= 0 || image->get_height() <= 0) {
		return;
	}
	image = image->duplicate();

	// A view shows the saved scene only while its tab and its screen are open. A hidden view keeps an old frame.
	const bool use_canvas = counts.spatials < counts.canvas_items;
	const Control *view = use_canvas ? static_cast<Control *>(CanvasItemEditor::get_singleton()) : Entity3DEditor::get_singleton();
	const bool on_screen = (in_idx_arg == -1 || in_idx_arg == editor_data.get_edited_scene()) && view->is_visible_in_stage();
	if (counts.canvas_items + counts.spatials > 0 && on_screen && is_card_scene(in_file)) {
		ProjectCard::make_image(image)->save_png(ProjectSettings::get_singleton()->get_project_data_path().path_join(ProjectCard::FILE_NAME));
	}

	save_scene_progress->step(TTR("Creating Thumbnail"), 3);
	crop_to_thumbnail(*image.ptr(), int(int(GET_EDITOR_SETTING("filesystem/file_dialog/thumbnail_size")) * EDSCALE));
	image->convert(Image::FORMAT_RGB8);

	// The thumbnail is written directly, because the thumbnailer skips a scene whose content hash did not change.
	const String cache_name = "resthumb-" + ProjectSettings::get_singleton()->globalize_path(in_file).md5_text();
	post_process_preview(image);
	image->save_png(EditorPaths::get_singleton()->get_cache_dir().path_join(cache_name) + ".png");
}

void EditorNode::_save_scene_with_preview(String in_file, int in_idx_arg) {
	save_scene_progress = heap_new(EditorProgress("save", TTR("Saving Scene"), 4));
	if (editor_data.get_edited_scene_root() != nullptr) {
		_write_scene_thumbnail(in_file, in_idx_arg);
	}

	save_scene_progress->step(TTR("Saving Scene"), 4);
	_save_scene(in_file, in_idx_arg);
	if (!singleton->cmdline_mode) {
		EditorResourcePreview::get_singleton()->check_for_invalidation(in_file);
	}
	_close_save_scene_progress();
}

void EditorNode::_close_save_scene_progress() {
	heap_delete(save_scene_progress);
	save_scene_progress = nullptr;
}

bool EditorNode::_validate_scene_recursive(const String &in_filename, Entity *in_node_arg) {
	for (int i = 0; i < in_node_arg->get_child_count(); i++) {
		Entity *child = in_node_arg->get_child(i);
		if (child->get_scene_file_path() == in_filename || _validate_scene_recursive(in_filename, child)) {
			return true;
		}
	}
	return false;
}

int EditorNode::_save_external_resources(bool in_also_save_external_data) {
	const int flags = EditorSaveSupport::get_resource_save_flags();
	int saved = 0;
	bool script_was_saved = false;
	for (const String &path : collect_edited_resource_files()) {
		const Ref<Resource> resource = ResourceCache::get_ref(path);
		// The resource may have been freed by another thread since the walk.
		if (resource.is_null()) {
			continue;
		}
		// Saving a prefab here would break the editor, so scenes only save through their own path.
		if (Ref<Prefab>(resource).is_valid()) {
			continue;
		}

		script_was_saved = script_was_saved || Ref<Script>(resource).is_valid();
		ResourceSaver::save(resource, resource->get_path(), flags);
		saved++;
	}
	if (script_was_saved) {
		ScriptEditor::get_singleton()->update_script_times();
	}

	if (in_also_save_external_data) {
		for (int i = 0; i < editor_data.get_editor_plugin_count(); i++) {
			EditorPlugin *plugin = editor_data.get_editor_plugin(i);
			if (!plugin->get_unsaved_status().is_empty()) {
				plugin->save_external_data();
				saved++;
			}
		}
	}

	EditorSettings::get_singleton()->save_project_metadata();
	EditorUndoRedoManager::get_singleton()->set_history_as_saved(EditorUndoRedoManager::GLOBAL_HISTORY);
	_update_unsaved_cache();
	return saved;
}

void EditorNode::_save_scene_silently() {
	// No progress dialog here. It would raise errors about a parent that is busy setting up its children
	// when Save on Focus Loss kicks in.
	const Entity *scene = editor_data.get_edited_scene_root();
	if (scene && !scene->get_scene_file_path().is_empty() && FileAccess::exists(scene->get_scene_file_path())) {
		_save_scene(scene->get_scene_file_path());
		save_editor_layout_delayed();
	}
}

void EditorNode::_finish_scene_save(Entity *in_scene, const String &in_file, int in_idx) {
	in_scene->set_scene_file_path(ProjectSettings::get_singleton()->localize_path(in_file));
	editor_data.set_scene_as_saved(in_idx);
	editor_data.set_scene_modified_time(in_idx, FileAccess::get_modified_time(in_file));
	warn_if_text_scene_is_large(in_file);
	editor_folding.save_scene_folding(in_scene, in_file);
	_update_title();
	scene_tabs->update_scene_tabs();
}

void EditorNode::_save_scene(String in_file, int idx) {
	RETURN_IF_MSG(!saving_scene.is_empty() && saving_scene == in_file, "Scene saved while already being saved!");

	Entity *scene = editor_data.get_edited_scene_root(idx);
	if (!scene) {
		show_warning(TTR("This operation can't be done without a tree root."));
		return;
	}
	if (!scene->get_scene_file_path().is_empty() && _validate_scene_recursive(scene->get_scene_file_path(), scene)) {
		show_warning(TTR("This scene can't be saved because there is a cyclic instance inclusion.\nPlease resolve it and then attempt to save again."));
		return;
	}

	scene->propagate_notification(NOTIFICATION_EDITOR_PRE_SAVE);
	editor_data.apply_changes_in_editors();
	save_default_environment();
	List<MixerBackup> mixer_backups;
	reset_animation_mixers(scene, mixer_backups);
	_save_editor_states(in_file, idx);

	const Ref<Prefab> packed = prepare_scene_state(in_file);
	if (packed->pack(scene) != OK) {
		show_warning(TTR("Couldn't save scene. Likely dependencies (instances or inheritance) couldn't be satisfied."));
		return;
	}
	const Error err = ResourceSaver::save(packed, in_file, EditorSaveSupport::get_resource_save_flags());

	// External resources are saved after this signal, so listeners see the scene first.
	emit_signal(CACHED_NAME("scene_saved"), in_file);
	editor_data.notify_scene_saved(in_file);
	_save_external_resources();
	// Some editors keep scenes of built-in resources as external data. Marking this one stops it from saving again.
	saving_scene = in_file;
	editor_data.save_editor_external_data();
	saving_scene = "";

	for (const MixerBackup &backup : mixer_backups) {
		backup.first->restore(backup.second);
	}
	if (err == OK) {
		_finish_scene_save(scene, in_file, idx);
	} else {
		_dialog_display_save_error(in_file, err);
	}
	scene->propagate_notification(NOTIFICATION_EDITOR_POST_SAVE);
	_update_unsaved_cache();
}

void EditorNode::save_all_scenes() {
	project_run_bar->stop_playing();
	_save_all_scenes();
}

void EditorNode::save_scene_if_open(const String &in_scene_path) {
	const int index = editor_data.get_edited_scene_from_path(in_scene_path);
	if (index >= 0) {
		_save_scene(in_scene_path, index);
	}
}

void EditorNode::save_scene_list(const HashSet<String> &in_scene_paths) {
	for (int i = 0; i < editor_data.get_edited_scene_count(); i++) {
		const Entity *scene = editor_data.get_edited_scene_root(i);
		if (scene && in_scene_paths.has(scene->get_scene_file_path())) {
			_save_scene(scene->get_scene_file_path(), i);
		}
	}
}

void EditorNode::save_before_run() {
	current_menu_option = SAVE_AND_RUN;
	_menu_option_confirm(SCENE_SAVE_AS_SCENE, true);
	file->set_title(TTR("Save scene before running..."));
}

void EditorNode::try_autosave() {
	if (!bool(GET_EDITOR_SETTING("run/auto_save/save_before_running"))) {
		return;
	}

	// Only a scene that has a path can be saved without asking.
	const Entity *scene = editor_data.get_edited_scene_root();
	if (unsaved_cache && scene && !scene->get_scene_file_path().is_empty()) {
		_save_scene_with_preview(scene->get_scene_file_path());
	}
	_menu_option(SCENE_SAVE_ALL_SCENES);
	editor_data.save_editor_external_data();
}

void EditorNode::restart_editor(bool in_goto_project_manager) {
	_menu_option_confirm(in_goto_project_manager ? PROJECT_QUIT_TO_PROJECT_MANAGER : PROJECT_RELOAD_CURRENT_PROJECT, false);
}

void EditorNode::_save_all_scenes() {
	scenes_to_save_as.clear(); // A cancelled save may have left entries behind.
	for (int i = 0; i < editor_data.get_edited_scene_count(); i++) {
		if (!is_scene_unsaved(i)) {
			continue;
		}

		const Entity *scene = editor_data.get_edited_scene_root(i);
		RETURN_IF_NULL(scene);
		const String &scene_path = scene->get_scene_file_path();
		if (scene_path.is_empty() || !DirAccess::exists(scene_path.get_base_dir())) {
			scenes_to_save_as.push_back(i);
		} else if (i == editor_data.get_edited_scene()) {
			_save_scene_with_preview(scene_path);
		} else {
			_save_scene(scene_path, i);
		}
	}
	save_default_environment();

	if (!scenes_to_save_as.is_empty()) {
		_proceed_save_asing_scene_tabs();
	}
}

void EditorNode::_mark_unsaved_scenes() {
	for (int i = 0; i < editor_data.get_edited_scene_count(); i++) {
		const Entity *scene = editor_data.get_edited_scene_root(i);
		if (!scene) {
			continue;
		}
		// A scene whose file is gone counts as unsaved.
		const String path = scene->get_scene_file_path();
		if (!path.is_empty() && !FileAccess::exists(path)) {
			EditorUndoRedoManager::get_singleton()->set_history_as_unsaved(editor_data.get_scene_history_id(i));
		}
	}
	_update_title();
	scene_tabs->update_scene_tabs();
}

bool EditorNode::is_scene_unsaved(int in_idx_arg) {
	const Entity *scene = editor_data.get_edited_scene_root(in_idx_arg);
	if (!scene) {
		return false;
	}
	if (EditorUndoRedoManager::get_singleton()->is_history_unsaved(editor_data.get_scene_history_id(in_idx_arg))) {
		return true;
	}

	// A built-in resource of the scene can have changes that the history does not know about.
	const String &scene_path = scene->get_scene_file_path();
	for (int i = 0; i < editor_data.get_editor_plugin_count() && !scene_path.is_empty(); i++) {
		if (!editor_data.get_editor_plugin(i)->get_unsaved_status(scene_path).is_empty()) {
			return true;
		}
	}
	return false;
}
