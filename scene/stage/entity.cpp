/**************************************************************************/
/*  entity.cpp                                                            */

#include "scene/stage/entity.h"

// Every file that includes `entity.h` pays for what it pulls in, so these stay out.
STATIC_ASSERT_INCOMPLETE_TYPE(class, Mesh);
STATIC_ASSERT_INCOMPLETE_TYPE(class, RenderingSystem);
STATIC_ASSERT_INCOMPLETE_TYPE(class, DisplaySystem);
STATIC_ASSERT_INCOMPLETE_TYPE(class, Shader);
STATIC_ASSERT_INCOMPLETE_TYPE(class, OS);
STATIC_ASSERT_INCOMPLETE_TYPE(class, Engine);

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/object/class_registry.h"
#include "core/object/script_language.h"
#include "scene/animation/tween.h"
#include "scene/resources/prefab.h"
#include "scene/stage/multiplayer_api.h"
#include "scene/stage/stage.h"
#include "scene/stage/viewport.h"
#include "scene/stage/window.h"
#include "systems/display/accessibility_system.h"

#ifdef DEBUG_ENABLED
SafeNumeric<uint64_t> Entity::total_node_count{ 0 };
#endif

thread_local Entity *Entity::current_run_thread_group = nullptr;

void Entity::_free_accessibility_element() {
	if (data.accessibility_element.is_valid()) {
		AccessibilitySystem::get_singleton()->free_element(data.accessibility_element);
		data.accessibility_element = RID();
	}
}

// A hidden or native window has a tree of its own, and the edited scene is not part of this UI.
static bool entity_is_exposed_child(Entity *in_child) {
	const Window *window = Object::cast_to<Window>(in_child);
	if (window && !(window->is_visible() && (window->is_embedded() || window->is_popup()))) {
		return false;
	}
	return !in_child->is_part_of_edited_scene();
}

void Entity::_update_accessibility_element() {
	const RID ae = get_accessibility_element();
	RETURN_IF(ae.is_null());

	AccessibilitySystem *accessibility = AccessibilitySystem::get_singleton();
	accessibility->update_set_name(ae, get_name());

	// Some nodes lay out their accessibility children themselves.
	if (accessibility_override_tree_hierarchy()) {
		return;
	}
	for (int i = 0; i < get_child_count(); i++) {
		Entity *child = get_child(i);
		if (entity_is_exposed_child(child)) {
			accessibility->update_add_child(ae, child->get_accessibility_element());
		}
	}
}

// The parent lists this node among its children, so it changes too. The root's window stands in as its parent.
void Entity::_notify_accessibility_change(bool in_removed) {
	data.tree->_accessibility_notify_change(this, in_removed);
	data.tree->_accessibility_notify_change(data.parent ? data.parent : static_cast<Entity *>(get_window()));
}

// An inheriting node runs as the nearest ancestor with a mode of its own says.
void Entity::_resolve_process_owner() {
	if (data.run_mode != RUN_MODE_INHERIT) {
		data.process_owner = this;
		return;
	}
	if (data.parent) {
		data.process_owner = data.parent->data.process_owner;
		return;
	}
	PRINT_ERROR("The root node can't be set to Inherit process mode, reverting to Pausable instead.");
	data.run_mode = RUN_MODE_PAUSABLE;
	data.process_owner = this;
}

void Entity::_join_thread_group() {
	if (data.run_thread_group != RUN_THREAD_GROUP_INHERIT) {
		data.run_thread_group_owner = this;
		_add_process_group();
	} else {
		if (data.parent) {
			data.run_thread_group_owner = data.parent->data.run_thread_group_owner;
		}
		// Without an owner the node runs in the main thread group.
		data.process_group = data.run_thread_group_owner ? data.run_thread_group_owner->data.process_group : &data.tree->default_process_group;
	}
	if (_is_any_processing()) {
		_add_to_run_thread_group();
	}
}

// The input flags outlive the stage. The viewport groups behind them exist only inside one.
void Entity::_apply_input_groups(bool in_listening) {
	const struct {
		bool wanted;
		const char *prefix;
	} groups[] = {
		{ data.input, "_vp_input" },
		{ data.shortcut_input, "_vp_shortcut_input" },
		{ data.unhandled_input, "_vp_unhandled_input" },
		{ data.unhandled_key_input, "_vp_unhandled_key_input" },
	};
	for (const auto &group : groups) {
		if (group.wanted) {
			_set_input_group(in_listening, group.prefix);
		}
	}
}

// Takes over what the node inherits from its parent. The parent has always entered first.
void Entity::_on_stage_entered() {
	RETURN_IF_NULL(get_viewport());
	RETURN_IF_NULL(data.tree);

	if (data.tree->is_accessibility_supported() && !is_part_of_edited_scene()) {
		data.tree->_accessibility_force_update();
		_notify_accessibility_change(false);
	}

	_resolve_process_owner();
	_join_thread_group();

	if (data.physics_interpolation_mode == PHYSICS_INTERPOLATION_MODE_INHERIT) {
		_propagate_physics_interpolated(_inherited_physics_interpolation());
	}
	if (!data.parent && data.auto_translate_mode == AUTO_TRANSLATE_MODE_INHERIT) {
		PRINT_ERROR("The root node can't be set to Inherit auto translate mode, reverting to Always instead.");
		data.auto_translate_mode = AUTO_TRANSLATE_MODE_ALWAYS;
	}
	// Both are looked up again from the new ancestors.
	data.is_auto_translate_dirty = true;
	data.is_translation_domain_dirty = true;

	_apply_input_groups(true);
	data.tree->nodes_in_tree_count++;
}

void Entity::_clear_path_cache() {
	if (data.path_cache) {
		heap_delete(data.path_cache);
		data.path_cache = nullptr;
	}
}

void Entity::_on_stage_exiting() {
	RETURN_IF_NULL(get_viewport());
	RETURN_IF_NULL(data.tree);

	if (data.tree->is_accessibility_supported() && !is_part_of_edited_scene()) {
		_free_accessibility_element();
		_notify_accessibility_change(true);
	}
	data.tree->nodes_in_tree_count--;
	_apply_input_groups(false);

	// The processing lists let go of the node before its group goes.
	if (_is_any_processing()) {
		_remove_from_run_thread_group();
	}
	if (data.run_thread_group_owner == this) {
		_remove_process_group();
	}
	data.run_thread_group_owner = nullptr;
	data.process_owner = nullptr;

	_clear_path_cache();
}

// A script that defines a callback wants it called, so its switch is turned on.
void Entity::_enable_overridden_callbacks() {
	const struct {
		bool overridden;
		void (Entity::*enable)(bool);
	} callbacks[] = {
		{ ORBLIT_VIRTUAL_IS_OVERRIDDEN(_input), &Entity::set_input_enabled },
		{ ORBLIT_VIRTUAL_IS_OVERRIDDEN(_shortcut_input), &Entity::set_shortcut_input_enabled },
		{ ORBLIT_VIRTUAL_IS_OVERRIDDEN(_unhandled_input), &Entity::set_unhandled_input_enabled },
		{ ORBLIT_VIRTUAL_IS_OVERRIDDEN(_unhandled_key_input), &Entity::set_unhandled_key_input_enabled },
		{ ORBLIT_VIRTUAL_IS_OVERRIDDEN(_frame), &Entity::set_frame_enabled },
		{ ORBLIT_VIRTUAL_IS_OVERRIDDEN(_step), &Entity::set_step_enabled },
	};
	for (const auto &callback : callbacks) {
		if (callback.overridden) {
			(this->*callback.enable)(true);
		}
	}
}

// Cuts every tie to other nodes, then frees the children.
void Entity::_release_relations() {
	if (data.owner) {
		_clean_up_owner();
	}
	// Each call removes one entry, so the list can't be walked with an iterator.
	while (!data.owned.is_empty()) {
		data.owned.back()->get()->_clean_up_owner();
	}
	if (data.parent) {
		data.parent->remove_child(this);
	}
	// Youngest first, which is cheaper and mirrors creation.
	while (data.children.size()) {
		Entity *youngest = data.children.last()->value;
		heap_delete(youngest);
	}
}

void Entity::_on_predelete() {
	if (data.tree && !Thread::is_main_thread()) {
		cancel_free();
		PRINT_ERROR("Attempted to free a node that is currently added to the Stage from a thread. This is not permitted, use queue_destroy() instead. Entity has not been freed.");
		return;
	}
#ifdef TOOLS_ENABLED
	if (Engine::get_singleton()->is_editor_hint() && data.tree && this == data.tree->get_edited_scene_root()) {
		cancel_free();
		PRINT_ERROR(vformat("Something attempted to free the root Entity of a scene (\"%s\"). This is not supported inside the editor, so the Entity was not freed.", get_name()));
		return;
	}
#endif
	_release_relations();
}

void Entity::_notification(int in_notification) {
	switch (in_notification) {
		case NOTIFICATION_FRAME:
			ORBLIT_VIRTUAL_CALL(_frame, get_frame_delta());
			break;
		case NOTIFICATION_STEP:
			ORBLIT_VIRTUAL_CALL(_step, get_step_delta());
			break;
		case NOTIFICATION_ENTER_STAGE:
			_on_stage_entered();
			break;
		case NOTIFICATION_POST_ENTER_STAGE:
			notification(NOTIFICATION_TRANSLATION_CHANGED);
			break;
		case NOTIFICATION_EXIT_STAGE:
			_on_stage_exiting();
			break;
		case NOTIFICATION_START:
			_enable_overridden_callbacks();
			ORBLIT_VIRTUAL_CALL(_start);
			break;
		case NOTIFICATION_PREDELETE:
			_on_predelete();
			break;
		case NOTIFICATION_ACCESSIBILITY_INVALIDATE:
			_free_accessibility_element();
			break;
		case NOTIFICATION_ACCESSIBILITY_UPDATE:
			_update_accessibility_element();
			break;
		case NOTIFICATION_SUSPENDED:
		case NOTIFICATION_PAUSED:
			// Nothing moves from here on, so there is no older transform worth blending from.
			if (is_physics_interpolated_and_enabled() && is_inside_stage()) {
				reset_physics_interpolation();
			}
			break;
		case NOTIFICATION_PATH_RENAMED:
			_clear_path_cache();
			break;
		case NOTIFICATION_TRANSLATION_CHANGED:
			if (data.tree) {
				data.is_auto_translate_dirty = true;
			}
			break;
	}
}

RequiredResult<Tween> Entity::create_tween() {
	RETURN_VALUE_IF_WRONG_THREAD(Ref<Tween>());

	Stage *tree = data.tree ? data.tree : Stage::get_singleton();
	RETURN_VALUE_IF_NULL_MSG(tree, Ref<Tween>(), "No available Stage to create the Tween.");

	Ref<Tween> tween = tree->create_tween();
	tween->bind_entity(this);
	return tween;
}

void Entity::set_scene_file_path(const String &in_scene_file_path) {
	RETURN_IF_WRONG_THREAD
	data.scene_file_path = in_scene_file_path;
	_emit_editor_state_changed();
}

String Entity::get_scene_file_path() const {
	return data.scene_file_path;
}

void Entity::set_editor_description(const String &in_editor_description) {
	RETURN_IF_WRONG_THREAD
	if (data.editor_description != in_editor_description) {
		data.editor_description = in_editor_description;
		emit_signal(CACHED_NAME("editor_description_changed"), this);
	}
}

String Entity::get_editor_description() const {
	return data.editor_description;
}

void Entity::set_scene_instance_state(const Ref<SceneState> &in_state_arg) {
	RETURN_IF_WRONG_THREAD
	data.instance_state = in_state_arg;
}

Ref<SceneState> Entity::get_scene_instance_state() const {
	return data.instance_state;
}

void Entity::set_scene_inherited_state(const Ref<SceneState> &in_state_arg) {
	RETURN_IF_WRONG_THREAD
	data.inherited_state = in_state_arg;
	_emit_editor_state_changed();
}

Ref<SceneState> Entity::get_scene_inherited_state() const {
	return data.inherited_state;
}

void Entity::set_scene_instance_load_placeholder(bool in_enable) {
	data.use_placeholder = in_enable;
}

bool Entity::get_scene_instance_load_placeholder() const {
	return data.use_placeholder;
}

#ifdef TOOLS_ENABLED
// The stage editor refreshes on this. The game has no use for it, so it is not paid for there.
void Entity::_emit_editor_state_changed() {
	if (Engine::get_singleton()->is_editor_hint()) {
		emit_signal(CACHED_NAME("editor_state_changed"));
	}
}
#endif

void Entity::queue_destroy() {
	// A game can run several stages, so the node's own one is preferred.
	Stage *tree = data.tree ? data.tree : Stage::get_singleton();
	RETURN_IF_NULL_MSG(tree, "Can't queue a node for destruction when no Stage is available.");
	tree->queue_delete(this);
}

void Entity::clear_internal_tree_resource_paths() {
	clear_internal_resource_paths();
	for (const KeyValue<StringName, Entity *> &entry : data.children) {
		entry.value->clear_internal_tree_resource_paths();
	}
}

PackedStringArray Entity::get_accessibility_configuration_warnings() const {
	RETURN_VALUE_IF_WRONG_THREAD(PackedStringArray());
	Vector<String> warnings;
	ORBLIT_VIRTUAL_CALL(_get_accessibility_configuration_warnings, warnings);
	return warnings;
}

PackedStringArray Entity::get_configuration_warnings() const {
	RETURN_VALUE_IF_WRONG_THREAD(PackedStringArray());
	Vector<String> warnings;
	ORBLIT_VIRTUAL_CALL(_get_configuration_warnings, warnings);
	return warnings;
}

void Entity::update_configuration_warnings() {
	RETURN_IF_WRONG_THREAD
#ifdef TOOLS_ENABLED
	if (!data.tree) {
		return;
	}
	const Entity *root = data.tree->get_edited_scene_root();
	if (root && (root == this || root->is_ancestor_of(this))) {
		data.tree->emit_signal(SCENE_NAME(entity_configuration_warning_changed), this);
	}
#endif
}

void Entity::set_display_folded(bool in_folded) {
	RETURN_IF_WRONG_THREAD
	data.display_folded = in_folded;
}

bool Entity::is_displayed_folded() const {
	return data.display_folded;
}

bool Entity::is_ready() const {
	return !data.ready_first;
}

void Entity::request_start() {
	RETURN_IF_WRONG_THREAD
	data.ready_first = true;
}

String Entity::_to_string() {
	RETURN_VALUE_IF_WRONG_THREAD(String());
	const String prefix = get_name().is_empty() ? String() : String(get_name()) + ":";
	return prefix + Object::_to_string();
}

RID Entity::get_focused_accessibility_element() const {
	RID focused;
	if (ORBLIT_VIRTUAL_CALL(_get_focused_accessibility_element, focused)) {
		return focused;
	}
	return get_accessibility_element();
}

// Plain nodes have no transform, so the ancestors' one is passed down.
Transform2D Entity::get_accessibility_transform() const {
	if (!is_inside_stage() || !data.parent) {
		return Transform2D();
	}
	return data.parent->get_accessibility_transform();
}

void Entity::queue_accessibility_update() {
	const bool announced = is_inside_stage() && data.tree->is_accessibility_supported() && !is_part_of_edited_scene();
	if (announced) {
		data.tree->_accessibility_notify_change(this);
	}
}

RID Entity::get_accessibility_element() const {
	if (is_part_of_edited_scene()) {
		return RID();
	}
	if (unlikely(data.accessibility_element.is_null())) {
		// Elements belong to a native window, which has to be on screen already.
		const Window *host = get_non_popup_window();
		const bool on_screen = host && host->get_window_id() != DisplaySystemEnums::INVALID_WINDOW_ID && get_window()->is_visible();
		if (on_screen) {
			data.accessibility_element = AccessibilitySystem::get_singleton()->create_element(host->get_window_id(), AccessibilitySystemEnums::ROLE_CONTAINER);
		}
	}
	return data.accessibility_element;
}

void Entity::register_members() {
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "editor/naming/node_name_num_separator", PROPERTY_HINT_ENUM, "None,Space,Underscore,Dash"), 0);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "editor/naming/node_name_casing", PROPERTY_HINT_ENUM, "PascalCase,camelCase,snake_case,kebab-case"), NAME_CASING_PASCAL_CASE);

	ClassRegistry::bind_static_method("Entity", D_METHOD("print_orphan_entities"), &Entity::print_orphan_entities);
	ClassRegistry::bind_static_method("Entity", D_METHOD("get_orphan_entity_ids"), &Entity::get_orphan_entity_ids);
	ClassRegistry::bind_method(D_METHOD("add_sibling", "sibling", "force_readable_name"), &Entity::add_sibling, DEFVAL(false));

	ClassRegistry::bind_method(D_METHOD("set_name", "name"), &Entity::set_name);
	ClassRegistry::bind_method(D_METHOD("get_name"), &Entity::get_name);
	ClassRegistry::bind_method(D_METHOD("add_child", "node", "force_readable_name", "internal"), &Entity::add_child, DEFVAL(false), DEFVAL(0));
	ClassRegistry::bind_method(D_METHOD("remove_child", "node"), &Entity::remove_child);
	ClassRegistry::bind_method(D_METHOD("reparent", "new_parent", "keep_global_transform"), &Entity::reparent, DEFVAL(true));
	ClassRegistry::bind_method(D_METHOD("get_child_count", "include_internal"), &Entity::get_child_count, DEFVAL(false)); // Note that the default value bound for include_internal is false, while the method is declared with true. This is because internal nodes are irrelevant for scripts.
	ClassRegistry::bind_method(D_METHOD("get_children", "include_internal"), &Entity::get_children, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("get_child", "idx", "include_internal"), &Entity::get_child, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("has_entity", "path"), &Entity::has_entity);
	ClassRegistry::bind_method(D_METHOD("get_entity", "path"), &Entity::get_entity);
	ClassRegistry::bind_method(D_METHOD("get_entity_or_null", "path"), &Entity::get_entity_or_null);
	ClassRegistry::bind_method(D_METHOD("get_parent"), &Entity::get_parent);
	ClassRegistry::bind_method(D_METHOD("find_child", "pattern", "recursive", "owned"), &Entity::find_child, DEFVAL(true), DEFVAL(true));
	ClassRegistry::bind_method(D_METHOD("find_children", "pattern", "type", "recursive", "owned"), &Entity::find_children, DEFVAL(""), DEFVAL(true), DEFVAL(true));
	ClassRegistry::bind_method(D_METHOD("find_parent", "pattern"), &Entity::find_parent);
	ClassRegistry::bind_method(D_METHOD("has_entity_and_resource", "path"), &Entity::has_entity_and_resource);
	ClassRegistry::bind_method(D_METHOD("get_entity_and_resource", "path"), &Entity::_get_node_and_resource);

	ClassRegistry::bind_method(D_METHOD("is_inside_stage"), &Entity::is_inside_stage);
	ClassRegistry::bind_method(D_METHOD("is_part_of_edited_scene"), &Entity::is_part_of_edited_scene);
	ClassRegistry::bind_method(D_METHOD("is_ancestor_of", "node"), &Entity::is_ancestor_of);
	ClassRegistry::bind_method(D_METHOD("is_greater_than", "node"), &Entity::is_greater_than);
	ClassRegistry::bind_method(D_METHOD("get_path"), &Entity::get_path);
	ClassRegistry::bind_method(D_METHOD("get_path_to", "node", "use_unique_path"), &Entity::get_path_to, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("add_to_group", "group", "persistent"), &Entity::add_to_group, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("remove_from_group", "group"), &Entity::remove_from_group);
	ClassRegistry::bind_method(D_METHOD("is_in_group", "group"), &Entity::is_in_group);
	ClassRegistry::bind_method(D_METHOD("move_child", "child_node", "to_index"), &Entity::move_child);
	ClassRegistry::bind_method(D_METHOD("get_groups"), &Entity::_get_groups);
	ClassRegistry::bind_method(D_METHOD("set_owner", "owner"), &Entity::set_owner);
	ClassRegistry::bind_method(D_METHOD("get_owner"), &Entity::get_owner);
	ClassRegistry::bind_method(D_METHOD("get_index", "include_internal"), &Entity::get_index, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("print_entity_tree"), &Entity::print_entity_tree);
	ClassRegistry::bind_method(D_METHOD("print_entity_tree_pretty"), &Entity::print_entity_tree_pretty);
	ClassRegistry::bind_method(D_METHOD("get_entity_tree_string"), &Entity::get_entity_tree_string);
	ClassRegistry::bind_method(D_METHOD("get_entity_tree_string_pretty"), &Entity::get_entity_tree_string_pretty);
	ClassRegistry::bind_method(D_METHOD("set_scene_file_path", "scene_file_path"), &Entity::set_scene_file_path);
	ClassRegistry::bind_method(D_METHOD("get_scene_file_path"), &Entity::get_scene_file_path);
	ClassRegistry::bind_method(D_METHOD("propagate_notification", "what"), &Entity::propagate_notification);
	ClassRegistry::bind_method(D_METHOD("propagate_call", "method", "args", "parent_first"), &Entity::propagate_call, DEFVAL(Array()), DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("set_step_enabled", "enable"), &Entity::set_step_enabled);
	ClassRegistry::bind_method(D_METHOD("get_step_delta"), &Entity::get_step_delta);
	ClassRegistry::bind_method(D_METHOD("is_step_enabled"), &Entity::is_step_enabled);
	ClassRegistry::bind_method(D_METHOD("get_frame_delta"), &Entity::get_frame_delta);
	ClassRegistry::bind_method(D_METHOD("set_frame_enabled", "enable"), &Entity::set_frame_enabled);
	ClassRegistry::bind_method(D_METHOD("set_run_priority", "priority"), &Entity::set_run_priority);
	ClassRegistry::bind_method(D_METHOD("get_run_priority"), &Entity::get_run_priority);
	ClassRegistry::bind_method(D_METHOD("set_run_physics_priority", "priority"), &Entity::set_run_physics_priority);
	ClassRegistry::bind_method(D_METHOD("get_run_physics_priority"), &Entity::get_run_physics_priority);
	ClassRegistry::bind_method(D_METHOD("is_frame_enabled"), &Entity::is_frame_enabled);
	ClassRegistry::bind_method(D_METHOD("set_input_enabled", "enable"), &Entity::set_input_enabled);
	ClassRegistry::bind_method(D_METHOD("is_input_enabled"), &Entity::is_input_enabled);
	ClassRegistry::bind_method(D_METHOD("set_shortcut_input_enabled", "enable"), &Entity::set_shortcut_input_enabled);
	ClassRegistry::bind_method(D_METHOD("is_shortcut_input_enabled"), &Entity::is_shortcut_input_enabled);
	ClassRegistry::bind_method(D_METHOD("set_unhandled_input_enabled", "enable"), &Entity::set_unhandled_input_enabled);
	ClassRegistry::bind_method(D_METHOD("is_unhandled_input_enabled"), &Entity::is_unhandled_input_enabled);
	ClassRegistry::bind_method(D_METHOD("set_unhandled_key_input_enabled", "enable"), &Entity::set_unhandled_key_input_enabled);
	ClassRegistry::bind_method(D_METHOD("is_unhandled_key_input_enabled"), &Entity::is_unhandled_key_input_enabled);
	ClassRegistry::bind_method(D_METHOD("set_run_mode", "mode"), &Entity::set_run_mode);
	ClassRegistry::bind_method(D_METHOD("get_run_mode"), &Entity::get_run_mode);
	ClassRegistry::bind_method(D_METHOD("can_run"), &Entity::can_run);

	ClassRegistry::bind_method(D_METHOD("set_run_thread_group", "mode"), &Entity::set_run_thread_group);
	ClassRegistry::bind_method(D_METHOD("get_run_thread_group"), &Entity::get_run_thread_group);

	ClassRegistry::bind_method(D_METHOD("set_run_thread_messages", "flags"), &Entity::set_run_thread_messages);
	ClassRegistry::bind_method(D_METHOD("get_run_thread_messages"), &Entity::get_run_thread_messages);

	ClassRegistry::bind_method(D_METHOD("set_run_thread_group_order", "order"), &Entity::set_run_thread_group_order);
	ClassRegistry::bind_method(D_METHOD("get_run_thread_group_order"), &Entity::get_run_thread_group_order);

	ClassRegistry::bind_method(D_METHOD("queue_accessibility_update"), &Entity::queue_accessibility_update);
	ClassRegistry::bind_method(D_METHOD("get_accessibility_element"), &Entity::get_accessibility_element);

	ClassRegistry::bind_method(D_METHOD("set_display_folded", "fold"), &Entity::set_display_folded);
	ClassRegistry::bind_method(D_METHOD("is_displayed_folded"), &Entity::is_displayed_folded);

	ClassRegistry::bind_method(D_METHOD("set_internal_frame_enabled", "enable"), &Entity::set_internal_frame_enabled);
	ClassRegistry::bind_method(D_METHOD("is_internal_frame_enabled"), &Entity::is_internal_frame_enabled);

	ClassRegistry::bind_method(D_METHOD("set_internal_step_enabled", "enable"), &Entity::set_internal_step_enabled);
	ClassRegistry::bind_method(D_METHOD("is_internal_step_enabled"), &Entity::is_internal_step_enabled);

	ClassRegistry::bind_method(D_METHOD("set_physics_interpolation_mode", "mode"), &Entity::set_physics_interpolation_mode);
	ClassRegistry::bind_method(D_METHOD("get_physics_interpolation_mode"), &Entity::get_physics_interpolation_mode);
	ClassRegistry::bind_method(D_METHOD("is_physics_interpolated"), &Entity::is_physics_interpolated);
	ClassRegistry::bind_method(D_METHOD("is_physics_interpolated_and_enabled"), &Entity::is_physics_interpolated_and_enabled);
	ClassRegistry::bind_method(D_METHOD("reset_physics_interpolation"), &Entity::reset_physics_interpolation);

	ClassRegistry::bind_method(D_METHOD("set_auto_translate_mode", "mode"), &Entity::set_auto_translate_mode);
	ClassRegistry::bind_method(D_METHOD("get_auto_translate_mode"), &Entity::get_auto_translate_mode);
	ClassRegistry::bind_method(D_METHOD("can_auto_translate"), &Entity::can_auto_translate);
	ClassRegistry::bind_method(D_METHOD("set_translation_domain_inherited"), &Entity::set_translation_domain_inherited);

	ClassRegistry::bind_method(D_METHOD("get_window"), &Entity::get_window);
	ClassRegistry::bind_method(D_METHOD("get_last_exclusive_window"), &Entity::get_last_exclusive_window);
	ClassRegistry::bind_method(D_METHOD("get_stage"), &Entity::get_stage);
	ClassRegistry::bind_method(D_METHOD("create_tween"), &Entity::create_tween);

	ClassRegistry::bind_method(D_METHOD("duplicate", "flags"), &Entity::duplicate, DEFVAL(DUPLICATE_DEFAULT));
	ClassRegistry::bind_method(D_METHOD("replace_by", "node", "keep_groups"), &Entity::replace_by, DEFVAL(false));

	ClassRegistry::bind_method(D_METHOD("set_scene_instance_load_placeholder", "load_placeholder"), &Entity::set_scene_instance_load_placeholder);
	ClassRegistry::bind_method(D_METHOD("get_scene_instance_load_placeholder"), &Entity::get_scene_instance_load_placeholder);
	ClassRegistry::bind_method(D_METHOD("set_editable_instance", "node", "is_editable"), &Entity::set_editable_instance);
	ClassRegistry::bind_method(D_METHOD("is_editable_instance", "node"), &Entity::is_editable_instance);

	ClassRegistry::bind_method(D_METHOD("get_viewport"), &Entity::get_viewport);

	ClassRegistry::bind_method(D_METHOD("queue_destroy"), &Entity::queue_destroy);

	ClassRegistry::bind_method(D_METHOD("request_start"), &Entity::request_start);
	ClassRegistry::bind_method(D_METHOD("is_entity_started"), &Entity::is_ready);

	ClassRegistry::bind_method(D_METHOD("set_multiplayer_authority", "id", "recursive"), &Entity::set_multiplayer_authority, DEFVAL(true));
	ClassRegistry::bind_method(D_METHOD("get_multiplayer_authority"), &Entity::get_multiplayer_authority);

	ClassRegistry::bind_method(D_METHOD("is_multiplayer_authority"), &Entity::is_multiplayer_authority);

	ClassRegistry::bind_method(D_METHOD("get_multiplayer"), &Entity::get_multiplayer);
	ClassRegistry::bind_method(D_METHOD("rpc_config", "method", "config"), &Entity::rpc_config);
	ClassRegistry::bind_method(D_METHOD("get_entity_rpc_config"), &Entity::_get_node_rpc_config_bind);

	ClassRegistry::bind_method(D_METHOD("set_editor_description", "editor_description"), &Entity::set_editor_description);
	ClassRegistry::bind_method(D_METHOD("get_editor_description"), &Entity::get_editor_description);

	ClassRegistry::bind_method(D_METHOD("set_unique_name_in_owner", "enable"), &Entity::set_unique_name_in_owner);
	ClassRegistry::bind_method(D_METHOD("is_unique_name_in_owner"), &Entity::is_unique_name_in_owner);

	ClassRegistry::bind_method(D_METHOD("atr", "message", "context"), &Entity::atr, DEFVAL(""));
	ClassRegistry::bind_method(D_METHOD("atr_n", "message", "plural_message", "n", "context"), &Entity::atr_n, DEFVAL(""));

#ifdef TOOLS_ENABLED
	ClassRegistry::bind_method(D_METHOD("_set_property_pinned", "property", "pinned"), &Entity::set_property_pinned);
#endif

	{
		MethodInfo mi;

		mi.arguments.push_back(PropertyInfo(Variant::STRING_NAME, "method"));

		mi.name = "rpc";
		ClassRegistry::bind_vararg_method(METHOD_FLAGS_DEFAULT, "rpc", &Entity::_rpc_bind, mi);
	}

	{
		MethodInfo mi;

		mi.arguments.push_back(PropertyInfo(Variant::INT, "peer_id"));
		mi.arguments.push_back(PropertyInfo(Variant::STRING_NAME, "method"));

		mi.name = "rpc_id";
		ClassRegistry::bind_vararg_method(METHOD_FLAGS_DEFAULT, "rpc_id", &Entity::_rpc_id_bind, mi);
	}

	ClassRegistry::bind_method(D_METHOD("update_configuration_warnings"), &Entity::update_configuration_warnings);

	{
		MethodInfo mi;
		mi.name = "call_deferred_thread_group";
		mi.arguments.push_back(PropertyInfo(Variant::STRING_NAME, "method"));

		ClassRegistry::bind_vararg_method(METHOD_FLAGS_DEFAULT, "call_deferred_thread_group", &Entity::_call_deferred_thread_group_bind, mi, varray(), false);
	}
	ClassRegistry::bind_method(D_METHOD("set_deferred_thread_group", "property", "value"), &Entity::set_deferred_thread_group);
	ClassRegistry::bind_method(D_METHOD("notify_deferred_thread_group", "what"), &Entity::notify_deferred_thread_group);

	{
		MethodInfo mi;
		mi.name = "call_thread_safe";
		mi.arguments.push_back(PropertyInfo(Variant::STRING_NAME, "method"));

		ClassRegistry::bind_vararg_method(METHOD_FLAGS_DEFAULT, "call_thread_safe", &Entity::_call_thread_safe_bind, mi, varray(), false);
	}
	ClassRegistry::bind_method(D_METHOD("set_thread_safe", "property", "value"), &Entity::set_thread_safe);
	ClassRegistry::bind_method(D_METHOD("notify_thread_safe", "what"), &Entity::notify_thread_safe);

	BIND_CONSTANT(NOTIFICATION_ENTER_STAGE);
	BIND_CONSTANT(NOTIFICATION_EXIT_STAGE);
	BIND_CONSTANT(NOTIFICATION_START);
	BIND_CONSTANT(NOTIFICATION_PAUSED);
	BIND_CONSTANT(NOTIFICATION_UNPAUSED);
	BIND_CONSTANT(NOTIFICATION_STEP);
	BIND_CONSTANT(NOTIFICATION_FRAME);
	BIND_CONSTANT(NOTIFICATION_PARENTED);
	BIND_CONSTANT(NOTIFICATION_UNPARENTED);
	BIND_CONSTANT(NOTIFICATION_SCENE_INSTANTIATED);
	BIND_CONSTANT(NOTIFICATION_DRAG_BEGIN);
	BIND_CONSTANT(NOTIFICATION_DRAG_END);
	BIND_CONSTANT(NOTIFICATION_PATH_RENAMED);
	BIND_CONSTANT(NOTIFICATION_CHILD_ORDER_CHANGED);
	BIND_CONSTANT(NOTIFICATION_INTERNAL_FRAME);
	BIND_CONSTANT(NOTIFICATION_INTERNAL_STEP);
	BIND_CONSTANT(NOTIFICATION_POST_ENTER_STAGE);
	BIND_CONSTANT(NOTIFICATION_DISABLED);
	BIND_CONSTANT(NOTIFICATION_ENABLED);
	BIND_CONSTANT(NOTIFICATION_RESET_PHYSICS_INTERPOLATION);

	BIND_CONSTANT(NOTIFICATION_EDITOR_PRE_SAVE);
	BIND_CONSTANT(NOTIFICATION_EDITOR_POST_SAVE);

	BIND_CONSTANT(NOTIFICATION_WM_MOUSE_ENTER);
	BIND_CONSTANT(NOTIFICATION_WM_MOUSE_EXIT);
	BIND_CONSTANT(NOTIFICATION_WM_WINDOW_FOCUS_IN);
	BIND_CONSTANT(NOTIFICATION_WM_WINDOW_FOCUS_OUT);
	BIND_CONSTANT(NOTIFICATION_WM_CLOSE_REQUEST);
	BIND_CONSTANT(NOTIFICATION_WM_GO_BACK_REQUEST);
	BIND_CONSTANT(NOTIFICATION_WM_SIZE_CHANGED);
	BIND_CONSTANT(NOTIFICATION_WM_DPI_CHANGE);
	BIND_CONSTANT(NOTIFICATION_VP_MOUSE_ENTER);
	BIND_CONSTANT(NOTIFICATION_VP_MOUSE_EXIT);
	BIND_CONSTANT(NOTIFICATION_WM_POSITION_CHANGED);
	BIND_CONSTANT(NOTIFICATION_WM_OUTPUT_MAX_LINEAR_VALUE_CHANGED);
	BIND_CONSTANT(NOTIFICATION_OS_MEMORY_WARNING);
	BIND_CONSTANT(NOTIFICATION_TRANSLATION_CHANGED);
	BIND_CONSTANT(NOTIFICATION_WM_ABOUT);
	BIND_CONSTANT(NOTIFICATION_CRASH);
	BIND_CONSTANT(NOTIFICATION_OS_IME_UPDATE);
	BIND_CONSTANT(NOTIFICATION_APPLICATION_RESUMED);
	BIND_CONSTANT(NOTIFICATION_APPLICATION_PAUSED);
	BIND_CONSTANT(NOTIFICATION_APPLICATION_FOCUS_IN);
	BIND_CONSTANT(NOTIFICATION_APPLICATION_FOCUS_OUT);
	BIND_CONSTANT(NOTIFICATION_TEXT_SYSTEM_CHANGED);
	BIND_CONSTANT(NOTIFICATION_APPLICATION_PIP_MODE_ENTERED);
	BIND_CONSTANT(NOTIFICATION_APPLICATION_PIP_MODE_EXITED);

	BIND_CONSTANT(NOTIFICATION_ACCESSIBILITY_UPDATE);
	BIND_CONSTANT(NOTIFICATION_ACCESSIBILITY_INVALIDATE);

	BIND_ENUM_VALUE(RUN_MODE_INHERIT);
	BIND_ENUM_VALUE(RUN_MODE_PAUSABLE);
	BIND_ENUM_VALUE(RUN_MODE_WHEN_PAUSED);
	BIND_ENUM_VALUE(RUN_MODE_ALWAYS);
	BIND_ENUM_VALUE(RUN_MODE_DISABLED);

	BIND_ENUM_VALUE(RUN_THREAD_GROUP_INHERIT);
	BIND_ENUM_VALUE(RUN_THREAD_GROUP_MAIN_THREAD);
	BIND_ENUM_VALUE(RUN_THREAD_GROUP_SUB_THREAD);

	BIND_FLAG_VALUE(FLAG_RUN_THREAD_MESSAGES);
	BIND_FLAG_VALUE(FLAG_RUN_THREAD_MESSAGES_PHYSICS);
	BIND_FLAG_VALUE(FLAG_RUN_THREAD_MESSAGES_ALL);

	BIND_ENUM_VALUE(PHYSICS_INTERPOLATION_MODE_INHERIT);
	BIND_ENUM_VALUE(PHYSICS_INTERPOLATION_MODE_ON);
	BIND_ENUM_VALUE(PHYSICS_INTERPOLATION_MODE_OFF);

	BIND_ENUM_VALUE(DUPLICATE_SIGNALS);
	BIND_ENUM_VALUE(DUPLICATE_GROUPS);
	BIND_ENUM_VALUE(DUPLICATE_SCRIPTS);
	BIND_ENUM_VALUE(DUPLICATE_USE_INSTANTIATION);
	BIND_ENUM_VALUE(DUPLICATE_INTERNAL_STATE);
	BIND_ENUM_VALUE(DUPLICATE_DEFAULT);

	BIND_ENUM_VALUE(INTERNAL_MODE_DISABLED);
	BIND_ENUM_VALUE(INTERNAL_MODE_FRONT);
	BIND_ENUM_VALUE(INTERNAL_MODE_BACK);

	BIND_ENUM_VALUE(AUTO_TRANSLATE_MODE_INHERIT);
	BIND_ENUM_VALUE(AUTO_TRANSLATE_MODE_ALWAYS);
	BIND_ENUM_VALUE(AUTO_TRANSLATE_MODE_DISABLED);

	ADD_SIGNAL(MethodInfo("started"));
	ADD_SIGNAL(MethodInfo("renamed"));
	ADD_SIGNAL(MethodInfo("stage_entered"));
	ADD_SIGNAL(MethodInfo("stage_exiting"));
	ADD_SIGNAL(MethodInfo("stage_exited"));
	ADD_SIGNAL(MethodInfo("child_entered_stage", PropertyInfo(Variant::OBJECT, "node", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT, "Entity")));
	ADD_SIGNAL(MethodInfo("child_exiting_stage", PropertyInfo(Variant::OBJECT, "node", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT, "Entity")));

	ADD_SIGNAL(MethodInfo("child_order_changed"));
	ADD_SIGNAL(MethodInfo("replacing_by", PropertyInfo(Variant::OBJECT, "node", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT, "Entity")));
	ADD_SIGNAL(MethodInfo("editor_description_changed", PropertyInfo(Variant::OBJECT, "node", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT, "Entity")));
	ADD_SIGNAL(MethodInfo("editor_state_changed"));

	ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "name", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "set_name", "get_name");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "unique_name_in_owner", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR), "set_unique_name_in_owner", "is_unique_name_in_owner");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "scene_file_path", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "set_scene_file_path", "get_scene_file_path");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "owner", PROPERTY_HINT_RESOURCE_TYPE, Entity::get_static_class_name(), PROPERTY_USAGE_NONE), "set_owner", "get_owner");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "multiplayer", PROPERTY_HINT_RESOURCE_TYPE, MultiplayerAPI::get_static_class_name(), PROPERTY_USAGE_NONE), "", "get_multiplayer");

	ADD_GROUP("Run", "run_");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "run_mode", PROPERTY_HINT_ENUM, "Inherit,Pausable,When Paused,Always,Disabled"), "set_run_mode", "get_run_mode");
	// The priority is a 32-bit integer, so the inspector must not accept more.
	ADD_PROPERTY(PropertyInfo(Variant::INT, "run_priority", PROPERTY_HINT_RANGE, "-2147483648,2147483647,1"), "set_run_priority", "get_run_priority");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "run_physics_priority", PROPERTY_HINT_RANGE, "-2147483648,2147483647,1"), "set_run_physics_priority", "get_run_physics_priority");

	ADD_SUBGROUP("Thread Group", "run_thread");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "run_thread_group", PROPERTY_HINT_ENUM, "Inherit,Main Thread,Sub Thread"), "set_run_thread_group", "get_run_thread_group");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "run_thread_group_order"), "set_run_thread_group_order", "get_run_thread_group_order");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "run_thread_messages", PROPERTY_HINT_FLAGS, "Process,Physics Process"), "set_run_thread_messages", "get_run_thread_messages");

	ADD_GROUP("Physics Interpolation", "physics_interpolation_");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "physics_interpolation_mode", PROPERTY_HINT_ENUM, "Inherit,On,Off"), "set_physics_interpolation_mode", "get_physics_interpolation_mode");

	ADD_GROUP("Auto Translate", "auto_translate_");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "auto_translate_mode", PROPERTY_HINT_ENUM, "Inherit,Always,Disabled"), "set_auto_translate_mode", "get_auto_translate_mode");

	ADD_GROUP("Editor Description", "editor_");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "editor_description", PROPERTY_HINT_MULTILINE_TEXT), "set_editor_description", "get_editor_description");

	ORBLIT_VIRTUAL_BIND(_frame, "delta");
	ORBLIT_VIRTUAL_BIND(_step, "delta");
	ORBLIT_VIRTUAL_BIND(_enter_stage);
	ORBLIT_VIRTUAL_BIND(_exit_stage);
	ORBLIT_VIRTUAL_BIND(_start);
	ORBLIT_VIRTUAL_BIND(_get_configuration_warnings);
	ORBLIT_VIRTUAL_BIND(_get_accessibility_configuration_warnings);
	ORBLIT_VIRTUAL_BIND(_input, "event");
	ORBLIT_VIRTUAL_BIND(_shortcut_input, "event");
	ORBLIT_VIRTUAL_BIND(_unhandled_input, "event");
	ORBLIT_VIRTUAL_BIND(_unhandled_key_input, "event");
	ORBLIT_VIRTUAL_BIND(_get_focused_accessibility_element);
}

Entity::Entity() {
	_define_ancestry(AncestralClass::NODE);
#ifdef DEBUG_ENABLED
	total_node_count.increment();
#endif
	// Bit fields can't have default member initializers before C++20.
	data.run_mode = RUN_MODE_INHERIT;
	data.physics_interpolation_mode = PHYSICS_INTERPOLATION_MODE_INHERIT;
	data.auto_translate_mode = AUTO_TRANSLATE_MODE_INHERIT;

	data.process = data.physics_process = false;
	data.process_internal = data.physics_process_internal = false;
	data.input = data.shortcut_input = data.unhandled_input = data.unhandled_key_input = false;
	data.physics_interpolation_reset_requested = data.use_identity_transform = false;
	data.use_placeholder = data.display_folded = data.editable_instance = false;

	// Until this entity is ready, children added to it wait for its ready pass.
	data.ready_notified = false;

	data.physics_interpolated = data.ready_first = true;
	data.is_auto_translating = data.is_auto_translate_dirty = true;
	data.is_translation_domain_inherited = data.is_translation_domain_dirty = true;
}

Entity::~Entity() {
	// `NOTIFICATION_PREDELETE` detaches the node. A node still attached stays counted.
	RETURN_IF(data.parent);

#ifdef DEBUG_ENABLED
	total_node_count.decrement();
#endif
}
