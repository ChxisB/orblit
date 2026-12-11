/**************************************************************************/
/*  stage_dock_scenes.cpp                                                 */

#include "core/config/project_settings.h"
#include "core/input/input.h"
#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "editor/debugger/editor_debugger_node.h"
#include "editor/docks/stage_dock.h"
#include "editor/docks/stage_dock_clipboard_rules.h"
#include "editor/editor_data.h"
#include "editor/editor_undo_redo_manager.h"
#include "scene/audio/audio_stream_player.h"
#include "scene/planar/entity_planar.h"
#include "scene/resources/prefab.h"
#include "scene/spatial/entity_spatial.h"

namespace {

// The connections that the scene file itself saves are already there on a fresh instance.
bool scenes_has_connection(const List<Object::Connection> &in_existing, const Object::Connection &in_wanted) {
	for (const Object::Connection &present : in_existing) {
		if (present.signal.get_name() == in_wanted.signal.get_name() && present.callable.get_method() == in_wanted.callable.get_method()) {
			return true;
		}
	}
	return false;
}

StringName scenes_audio_player_type(const Entity *in_parent) {
	if (Input::get_singleton()->is_key_pressed(Key::SHIFT)) {
		if (Object::cast_to<Entity2D>(in_parent)) {
			return "AudioStreamPlayer2D";
		}
		if (Object::cast_to<Entity3D>(in_parent)) {
			return "AudioStreamPlayer3D";
		}
	}
	return "AudioStreamPlayer";
}

} //namespace

void StageDock::instantiate(const String &in_file) {
	Vector<String> scenes;
	scenes.push_back(in_file);
	instantiate_scenes(scenes, scene_tree->get_selected());
}

void StageDock::instantiate_scenes(const Vector<String> &in_files_arg, Entity *in_parent) {
	Entity *parent = in_parent ? in_parent : scene_tree->get_selected();
	if (!parent) {
		parent = edited_scene;
	}
	if (!parent) {
		_notify(in_files_arg.size() == 1 ? TTR("No parent to instantiate a child at.") : TTR("No parent to instantiate the scenes at."));
		return;
	}

	_perform_instantiate_scenes(in_files_arg, parent, -1);
}

Entity *StageDock::_load_scene_instance(const String &in_file) {
	Ref<Prefab> packed = ResourceLoader::load(in_file);
	if (packed.is_null()) {
		current_option = -1;
		_notify(vformat(TTR("Error loading scene from %s"), in_file));
		return nullptr;
	}

	Entity *instance = packed->instantiate(Prefab::GEN_EDIT_STATE_INSTANCE);
	if (!instance) {
		current_option = -1;
		_notify(vformat(TTR("Error instantiating scene from %s"), in_file));
		return nullptr;
	}

	if (!edited_scene->get_scene_file_path().is_empty() && _cyclical_dependency_exists(edited_scene->get_scene_file_path(), instance)) {
		accept->set_text(vformat(TTR("Cannot instantiate the scene '%s' because the current scene exists within one of its nodes."), in_file));
		member_callable((Window *)accept, &Window::popup_centered).call_deferred(Size2i());
		heap_delete(instance);
		return nullptr;
	}

	instance->set_scene_file_path(ProjectSettings::get_singleton()->localize_path(in_file));
	return instance;
}

void StageDock::_queue_added_child(Entity *in_parent, Entity *in_child, int in_position) {
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->add_do_method(in_parent, "add_child", in_child, true);
	if (in_position >= 0) {
		history->add_do_method(in_parent, "move_child", in_child, in_position);
	}
	history->add_do_method(in_child, "set_owner", edited_scene);
	history->add_do_method(editor_selection, "add_entity", in_child);
	history->add_do_reference(in_child);
	history->add_undo_method(in_parent, "remove_child", in_child);
}

void StageDock::_queue_live_debug_add(Entity *in_parent, const StringName &in_method, const String &in_source, const String &in_name) {
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	EditorDebuggerNode *debugger = EditorDebuggerNode::get_singleton();
	history->add_do_method(debugger, in_method, edited_scene->get_path_to(in_parent), in_source, in_name);
	history->add_undo_method(debugger, "live_debug_remove_node", EntityPath(String(edited_scene->get_path_to(in_parent)).path_join(in_name)));
}

void StageDock::_perform_instantiate_scenes(const Vector<String> &in_files_arg, Entity *in_parent, int in_pos_arg) {
	RETURN_IF_NULL(in_parent);

	Vector<Entity *> instances;
	for (const String &file : in_files_arg) {
		Entity *instance = _load_scene_instance(file);
		if (instance) {
			instances.push_back(instance);
			continue;
		}
		for (Entity *loaded : instances) {
			heap_delete(loaded);
		}
		return;
	}

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->create_action_for_history(TPL(instances.size(), TTR("Instantiate Scene"), TTR("Instantiate Scenes")), editor_data->get_current_edited_scene_history_id(), UndoRedo::MERGE_ALL);
	history->add_do_method(editor_selection, "clear");

	for (int i = 0; i < instances.size(); i++) {
		_queue_added_child(in_parent, instances[i], in_pos_arg < 0 ? -1 : in_pos_arg + i);
		_queue_live_debug_add(in_parent, "live_debug_instantiate_node", in_files_arg[i], in_parent->validate_child_name(instances[i]));
	}

	history->commit_action();
	_push_item(instances[instances.size() - 1]);
}

Entity *StageDock::_make_audio_player(const String &in_path, const StringName &in_type) {
	Ref<AudioStream> stream = ResourceLoader::load(in_path);
	if (stream.is_null()) {
		current_option = -1;
		_notify(vformat(TTR("Error loading audio stream from %s"), in_path));
		return nullptr;
	}

	Entity *player = Object::cast_to<Entity>(ClassRegistry::instantiate(in_type));
	player->set("stream", stream);

	// The file name is expected in snake case. The project setting decides the casing of the entity name.
	const String name = Entity::adjust_name_casing(in_path.get_file().get_basename());
	if (!name.is_empty()) {
		player->set_name(name);
	}
	return player;
}

void StageDock::_perform_create_audio_stream_players(const Vector<String> &in_files_arg, Entity *in_parent, int in_pos_arg) {
	RETURN_IF_NULL(in_parent);

	const StringName player_type = scenes_audio_player_type(in_parent);
	Vector<Entity *> players;
	for (const String &path : in_files_arg) {
		Entity *player = _make_audio_player(path, player_type);
		if (player) {
			players.push_back(player);
			continue;
		}
		for (Entity *made : players) {
			heap_delete(made);
		}
		return;
	}

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->create_action_for_history(TPL(players.size(), TTR("Create AudioStreamPlayer"), TTR("Create AudioStreamPlayers")), editor_data->get_current_edited_scene_history_id());
	history->add_do_method(editor_selection, "clear");

	for (int i = 0; i < players.size(); i++) {
		_queue_added_child(in_parent, players[i], in_pos_arg < 0 ? -1 : in_pos_arg + i);
		_queue_live_debug_add(in_parent, "live_debug_create_node", players[i]->get_class(), in_parent->validate_child_name(players[i]));
	}
	history->commit_action();
}

void StageDock::_connect_persisted_signals(Entity *in_base, Entity *in_instance) {
	List<MethodInfo> signals;
	in_base->get_signal_list(&signals);
	for (const MethodInfo &signal_info : signals) {
		List<Object::Connection> wanted;
		in_base->get_signal_connection_list(signal_info.name, &wanted);
		List<Object::Connection> present;
		in_instance->get_signal_connection_list(signal_info.name, &present);

		for (const Object::Connection &connection : wanted) {
			if ((connection.flags & Object::CONNECT_PERSIST) && !scenes_has_connection(present, connection)) {
				in_instance->connect(connection.signal.get_name(), connection.callable, connection.flags);
			}
		}
	}
}

void StageDock::_replace_with_branch_scene(const String &in_file, Entity *in_base) {
	// `move_child` + `get_index` doesn't really work for internal nodes.
	RETURN_IF_MSG(in_base->is_internal(), "Trying to replace internal node, this is not supported.");

	Ref<Prefab> packed = ResourceLoader::load(in_file);
	if (packed.is_null()) {
		_notify(vformat(TTR("Error loading scene from %s"), in_file));
		return;
	}
	Entity *instance = packed->instantiate(Prefab::GEN_EDIT_STATE_INSTANCE);
	if (!instance) {
		_notify(vformat(TTR("Error instantiating scene from %s"), in_file));
		return;
	}

	instance->set_unique_name_in_owner(in_base->is_unique_name_in_owner());
	StageClipboardRules::carry_placement(in_base, instance);
	_connect_persisted_signals(in_base, instance);

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->create_action(TTR("Replace with Branch Scene"));

	Entity *parent = in_base->get_parent();
	const int position = in_base->get_index(false);
	history->add_do_method(parent, "remove_child", in_base);
	history->add_undo_method(parent, "remove_child", instance);
	history->add_do_method(parent, "add_child", instance, true);
	history->add_undo_method(parent, "add_child", in_base, true);
	history->add_do_method(parent, "move_child", instance, position);
	history->add_undo_method(parent, "move_child", in_base, position);

	List<Entity *> owned;
	in_base->get_owned_by(in_base->get_owner(), &owned);
	Array owners;
	for (Entity *entry : owned) {
		owners.push_back(entry);
	}
	history->add_do_method(instance, "set_owner", edited_scene);
	history->add_undo_method(this, "_set_owners", edited_scene, owners);

	history->add_do_method(editor_selection, "clear");
	history->add_undo_method(editor_selection, "clear");
	history->add_do_method(editor_selection, "add_entity", instance);
	history->add_undo_method(editor_selection, "add_entity", in_base);
	history->add_do_property(scene_tree, "set_selected", instance);
	history->add_undo_property(scene_tree, "set_selected", in_base);

	history->add_do_reference(instance);
	history->add_undo_reference(in_base);
	history->commit_action();
}

bool StageDock::_cyclical_dependency_exists(const String &in_target_scene_path, Entity *in_desired_node) {
	if (_track_inherit(in_target_scene_path, in_desired_node)) {
		return true;
	}

	for (int i = 0; i < in_desired_node->get_child_count(); i++) {
		if (_cyclical_dependency_exists(in_target_scene_path, in_desired_node->get_child(i))) {
			return true;
		}
	}
	return false;
}

bool StageDock::_track_inherit(const String &in_target_scene_path, Entity *in_desired_node) {
	// Walks up the chain of inherited scenes. Each step loads a throwaway instance of the base.
	Vector<Entity *> instances;
	bool found = false;

	for (Entity *current = in_desired_node; current;) {
		if (current->get_scene_file_path() == in_target_scene_path) {
			found = true;
			break;
		}

		const Ref<SceneState> inherited = current->get_scene_inherited_state();
		if (inherited.is_null()) {
			break;
		}
		const Ref<Prefab> base = ResourceLoader::load(inherited->get_path());
		if (base.is_null()) {
			break;
		}

		current = base->instantiate(Prefab::GEN_EDIT_STATE_INSTANCE);
		if (current) {
			instances.push_back(current);
		}
	}

	for (Entity *instance : instances) {
		heap_delete(instance);
	}
	return found;
}
