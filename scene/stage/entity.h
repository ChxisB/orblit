/**************************************************************************/
/*  entity.h                                                              */

#pragma once

#include "core/containers/iterable.h"
#include "core/input/input_event.h"
#include "core/object/object.h"
#include "core/object/orblit_virtual.gen.h"
#include "core/object/ref_counted.h"
#include "core/os/thread_safe.h"
#include "scene/scene_string_names.h" // IWYU pragma: export. Make available to all Nodes.

class MultiplayerAPI;
class EntityPath;
class Resource;
class SceneState;
class Stage;
class Tween;
class Viewport;
class Window;
struct StageGroup;

SAFE_FLAG_TYPE_PUN_GUARANTEES
SAFE_NUMERIC_TYPE_PUN_GUARANTEES(uint32_t)

class Entity : public Object {
	ORBLIT_CLASS(Entity, Object);

protected:
	// Thread groups share these, so they go through `mt` while groups run.
	// The rest of the time `st` reads the same bytes without the cost of a sync.
	union MTFlag {
		SafeFlag mt{};
		bool st;
	};
	template <typename T>
	union MTNumeric {
		SafeNumeric<T> mt{};
		T st;
	};

public:
	static constexpr AncestralClass static_ancestral_class = AncestralClass::NODE;

	// N.B. Any enum stored as a bitfield should be specified as UNSIGNED to work around
	// some compilers trying to store it as signed, and requiring 1 more bit than necessary.
	enum RunMode : unsigned int {
		RUN_MODE_INHERIT, // same as parent node
		RUN_MODE_PAUSABLE, // process only if not paused
		RUN_MODE_WHEN_PAUSED, // process only if paused
		RUN_MODE_ALWAYS, // process always
		RUN_MODE_DISABLED, // never process
	};

	enum RunThreadGroup {
		RUN_THREAD_GROUP_INHERIT,
		RUN_THREAD_GROUP_MAIN_THREAD,
		RUN_THREAD_GROUP_SUB_THREAD,
	};

	enum RunThreadMessages {
		FLAG_RUN_THREAD_MESSAGES = 1,
		FLAG_RUN_THREAD_MESSAGES_PHYSICS = 2,
		FLAG_RUN_THREAD_MESSAGES_ALL = 3,
	};

	enum PhysicsInterpolationMode : unsigned int {
		PHYSICS_INTERPOLATION_MODE_INHERIT,
		PHYSICS_INTERPOLATION_MODE_ON,
		PHYSICS_INTERPOLATION_MODE_OFF,
	};

	enum DuplicateFlags {
		DUPLICATE_SIGNALS = 1,
		DUPLICATE_GROUPS = 2,
		DUPLICATE_SCRIPTS = 4,
		DUPLICATE_USE_INSTANTIATION = 8,
		DUPLICATE_INTERNAL_STATE = 16,
		DUPLICATE_DEFAULT = DUPLICATE_SIGNALS | DUPLICATE_GROUPS | DUPLICATE_SCRIPTS | DUPLICATE_USE_INSTANTIATION,
#ifdef TOOLS_ENABLED
		DUPLICATE_FROM_EDITOR = 32,
#endif
	};

	enum NameCasing {
		NAME_CASING_PASCAL_CASE,
		NAME_CASING_CAMEL_CASE,
		NAME_CASING_SNAKE_CASE,
		NAME_CASING_KEBAB_CASE,
	};

	enum InternalMode {
		INTERNAL_MODE_DISABLED,
		INTERNAL_MODE_FRONT,
		INTERNAL_MODE_BACK,
	};

	enum AutoTranslateMode : unsigned int {
		AUTO_TRANSLATE_MODE_INHERIT,
		AUTO_TRANSLATE_MODE_ALWAYS,
		AUTO_TRANSLATE_MODE_DISABLED,
	};

	struct Comparator {
		bool operator()(const Entity *in_a_arg, const Entity *in_b_arg) const { return in_b_arg->is_greater_than(in_a_arg); }
	};

#ifdef DEBUG_ENABLED
	static SafeNumeric<uint64_t> total_node_count;
#endif
	enum {
		UNIQUE_SCENE_ID_UNASSIGNED = 0
	};

	void _update_process(bool in_enable, bool in_for_children);

	// The children cache is contiguous, so a pointer walks it.
	using ChildrenIterator = Entity **;

private:
	struct GroupData {
		bool persistent = false;
		StageGroup *group = nullptr;
	};

	struct ComparatorByIndex {
		bool operator()(const Entity *in_left_arg, const Entity *in_right_arg) const {
			static const uint32_t order[3] = { 1, 0, 2 };
			uint32_t order_left = order[in_left_arg->data.internal_mode];
			uint32_t order_right = order[in_right_arg->data.internal_mode];
			if (order_left == order_right) {
				return in_left_arg->data.index < in_right_arg->data.index;
			}
			return order_left < order_right;
		}
	};

	struct ComparatorWithPriority {
		bool operator()(const Entity *in_a_arg, const Entity *in_b_arg) const { return in_b_arg->data.run_priority == in_a_arg->data.run_priority ? in_b_arg->is_greater_than(in_a_arg) : in_b_arg->data.run_priority > in_a_arg->data.run_priority; }
	};

	struct ComparatorWithPhysicsPriority {
		bool operator()(const Entity *in_a_arg, const Entity *in_b_arg) const { return in_b_arg->data.run_physics_priority == in_a_arg->data.run_physics_priority ? in_b_arg->is_greater_than(in_a_arg) : in_b_arg->data.run_physics_priority > in_a_arg->data.run_physics_priority; }
	};

	// Held in one struct so that derived classes see none of these names.
	struct Data {
		Stage *tree = nullptr;
		Viewport *viewport = nullptr;
		Entity *parent = nullptr;
		StringName name;
		int32_t depth = -1;
		int32_t unique_scene_id = UNIQUE_SCENE_ID_UNASSIGNED;
		mutable EntityPath *path_cache = nullptr; // Built on first use, dropped on rename and on exit.

		// The map keeps insertion order. The cache is the sorted view, rebuilt only when asked for.
		HashMap<StringName, Entity *> children;
		mutable LocalVector<Entity *> children_cache;
		mutable bool children_cache_dirty = false;
		// The cache holds internal front children, then ordinary ones, then internal back ones.
		mutable int internal_children_front_count_cache = 0;
		mutable int external_children_count_cache = 0;
		mutable int internal_children_back_count_cache = 0;
		mutable int index = -1; // Counted from the start of its own section.
		InternalMode internal_mode = INTERNAL_MODE_DISABLED;
		int blocked = 0; // Above zero, the child list must not change.

		// Ownership decides what a scene saves.
		Entity *owner = nullptr;
		List<Entity *>::Element *OW = nullptr; // This entity's place in `owner->data.owned`.
		List<Entity *> owned;
		bool unique_name_in_owner = false;
		HashMap<StringName, Entity *> owned_unique_nodes;

		// What the scene file said.
		String scene_file_path;
		Ref<SceneState> instance_state;
		Ref<SceneState> inherited_state;
		String editor_description;

		HashMap<StringName, GroupData> grouped;
		int multiplayer_authority = 1; // The server.
		Variant rpc_config;
		mutable RID accessibility_element;

		// The two owners are resolved when the entity enters the stage.
		Entity *process_owner = nullptr;
		Entity *run_thread_group_owner = nullptr;
		void *process_group = nullptr; // A `Stage::ProcessGroup`, which is private to the stage.
		RunThreadGroup run_thread_group = RUN_THREAD_GROUP_INHERIT;
		BitField<RunThreadMessages> run_thread_messages = {};
		int run_thread_group_order = 0;
		int run_priority = 0;
		int run_physics_priority = 0;

		// Bit fields stay together so that they pack. The constructor sets them.
		RunMode run_mode : 3;
		PhysicsInterpolationMode physics_interpolation_mode : 2;
		AutoTranslateMode auto_translate_mode : 2;

		bool process : 1;
		bool process_internal : 1;
		bool physics_process : 1;
		bool physics_process_internal : 1;

		bool input : 1;
		bool shortcut_input : 1;
		bool unhandled_input : 1;
		bool unhandled_key_input : 1;

		bool ready_first : 1; // `_start` is still owed.
		bool ready_notified : 1; // Later children ready themselves.

		bool use_placeholder : 1;
		bool editable_instance : 1;
		bool display_folded : 1;

		// Only counts while the stage has physics interpolation switched on.
		bool physics_interpolated : 1;
		// A new or moved entity has no older transform to blend from.
		bool physics_interpolation_reset_requested : 1;
		// The transform is in world space already, so none is sent for the instance.
		bool use_identity_transform : 1;

		// Looked up from the ancestors on first use and kept until something above changes.
		mutable bool is_auto_translating : 1;
		mutable bool is_auto_translate_dirty : 1;
		mutable bool is_translation_domain_inherited : 1;
		mutable bool is_translation_domain_dirty : 1;
	} data;

	friend class Stage;

	static thread_local Entity *current_run_thread_group;

	// The members below are grouped by the file that defines them.

	// entity.cpp
	void _free_accessibility_element();
	void _update_accessibility_element();
	void _notify_accessibility_change(bool in_removed);
	void _resolve_process_owner();
	void _join_thread_group();
	void _apply_input_groups(bool in_listening);
	void _on_stage_entered();
	void _clear_path_cache();
	void _on_stage_exiting();
	void _enable_overridden_callbacks();
	void _release_relations();
	void _on_predelete();
	// Only the editor listens for this.
#ifdef TOOLS_ENABLED
	void _emit_editor_state_changed();
#else
	void _emit_editor_state_changed() {}
#endif

	// entity_tree.cpp
	void _set_tree(Stage *in_tree_arg);
	void _attach_to_stage();
	void _detach_from_stage();
	void _emit_on_parent(const StringName &in_signal);
	void _call_if_present(const StringName &in_method, const Array &in_args);
	void _propagate_enter_tree();
	void _propagate_ready();
	void _propagate_exit_tree();
	void _propagate_after_exit_tree();

	// Runs `in_visit` on each child in the order added, with structural edits refused meanwhile.
	template <typename Visit>
	_FORCE_INLINE_ void _visit_children_blocked(Visit &&in_visit) {
		data.blocked++;
		for (const KeyValue<StringName, Entity *> &entry : data.children) {
			in_visit(entry.value);
		}
		data.blocked--;
	}

	template <typename Visit>
	_FORCE_INLINE_ void _visit_children_blocked_reversed(Visit &&in_visit) {
		data.blocked++;
		for (HashMap<StringName, Entity *>::Iterator I = data.children.last(); I; --I) {
			in_visit(I->value);
		}
		data.blocked--;
	}

	// entity_processing.cpp
	RunMode _effective_run_mode() const;
	_FORCE_INLINE_ bool _can_run(bool in_paused) const;
	_FORCE_INLINE_ bool _is_enabled() const;
	template <typename Change>
	void _change_while_listed(Change &&in_change);
	void _add_process_group();
	void _remove_process_group();
	void _add_to_run_thread_group();
	void _remove_from_run_thread_group();
	void _add_tree_to_run_thread_group(Entity *in_owner);
	void _remove_tree_from_run_thread_group();
	void _propagate_process_owner(Entity *in_owner, int in_pause_notification, int in_enabled_notification);
	void _propagate_pause_notification(bool in_enable);
	void _propagate_suspend_notification(bool in_enable);

	// entity_children.cpp and entity_queries.cpp
	_FORCE_INLINE_ int _section_start(InternalMode in_mode) const {
		switch (in_mode) {
			case INTERNAL_MODE_FRONT:
				return 0;
			case INTERNAL_MODE_DISABLED:
				return data.internal_children_front_count_cache;
			case INTERNAL_MODE_BACK:
				return data.internal_children_front_count_cache + data.external_children_count_cache;
		}
		return -1;
	}
	int _section_end(InternalMode in_mode) const;
	int *_section_count(InternalMode in_mode) const;
	bool _is_last_section(InternalMode in_mode) const;
	void _forget_cached_child(const Entity *in_child);
	void _collect_branch_owned_by(const Entity *in_owner, LocalVector<Entity *> &out_owned);
	void _propagate_order_dirty();
	_FORCE_INLINE_ void _update_children_cache() const {
		if (unlikely(data.children_cache_dirty)) {
			_update_children_cache_impl();
		}
	}
	void _update_children_cache_impl() const;
	void _find_children_into(const String &in_pattern, const String &in_type_arg, bool in_recursive, bool in_owned, TypedArray<Entity> &out_found) const;

	// entity_lookup.cpp
	Entity *_get_child_by_name(const StringName &in_name_arg) const;
	Entity *_resolve_path_step(const StringName &in_name) const;
	const Entity *_ancestor_at_depth(int in_depth) const;
	Array _get_node_and_resource(const EntityPath &in_path);

	// entity_names.cpp
	void _validate_child_name(Entity *in_child, bool in_force_human_readable = false);
	void _generate_serial_child_name(const Entity *in_child, StringName &name) const;

	// entity_ownership.cpp
	void _clean_up_owner();
	void _acquire_unique_name_in_owner();
	void _release_unique_name_in_owner();
	void _add_groups_to(Entity *in_node) const;
	void _hand_children_to(Entity *in_node);
	void _replace_connections_target(Entity *in_new_target);

	// entity_input.cpp
	void _set_input_group(bool in_listening, const char *in_prefix);
	bool _can_take_input() const;

	// entity_interpolation.cpp and entity_translation.cpp
	bool _inherited_physics_interpolation() const;
	void _propagate_physics_interpolated(bool in_interpolated);
	void _propagate_physics_interpolation_reset_requested(bool in_requested);
	void _propagate_translation_domain_dirty();

	// entity_network.cpp
	Error _rpc_forward(int in_peer_id, const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg);
	Error _rpc_bind(const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg);
	Error _rpc_id_bind(const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg);

	// entity_thread_calls.cpp
	Variant _call_deferred_thread_group_bind(const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg);
	Variant _call_thread_safe_bind(const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg);

	// entity_groups.cpp and entity_debug.cpp
	TypedArray<StringName> _get_groups() const;
	String _get_entity_tree_string_pretty(const String &in_prefix, bool in_last);
	String _get_entity_tree_string(const Entity *in_node_arg);

	// entity_duplicate.cpp
	Entity *_duplicate(int in_flags_arg, HashMap<const Entity *, Entity *> *out_duplimap = nullptr) const;
	Entity *_create_duplicate_shell(int in_flags_arg, bool &r_instantiated) const;
	void _survey_instance(LocalVector<const Entity *> &r_members, LocalVector<const Entity *> &r_strays) const;
	void _copy_editable_flags(Entity *in_copy, const LocalVector<const Entity *> &in_members) const;
	void _copy_groups_to_duplicate(Entity *in_copy, int in_flags_arg) const;
	[[nodiscard]] bool _duplicate_children_into(Entity *in_copy, bool in_instantiated, int in_flags_arg, HashMap<const Entity *, Entity *> *out_duplimap) const;
	[[nodiscard]] bool _duplicate_strays_into(Entity *in_copy, const LocalVector<const Entity *> &in_strays, int in_flags_arg, HashMap<const Entity *, Entity *> *out_duplimap) const;
	void _copy_scripts_and_properties(Entity *in_copy, int in_flags_arg) const;
	void _duplicate_scripts(const Entity *in_original, Entity *in_copy, int in_flags_arg) const;
	void _duplicate_properties(const Entity *in_root, const Entity *in_original, Entity *in_copy, int in_flags_arg) const;
	void _duplicate_signals(const Entity *in_original, Entity *in_copy) const;
#ifdef TOOLS_ENABLED
	void _remap_resource_property(Entity *in_node_arg, const StringName &in_property, Entity *in_local_scene, HashMap<Entity *, HashMap<Ref<Resource>, Ref<Resource>>> &in_resource_remap) const;
#endif

protected:
	// A blocked entity refuses changes to its child list, for code that walks it.
	void _block() { data.blocked++; }
	void _unblock() { data.blocked--; }

	void _notification(int in_notification);

	virtual void _physics_interpolated_changed();

	virtual void add_child_notify(Entity *in_child);
	virtual void remove_child_notify(Entity *in_child);
	virtual void move_child_notify(Entity *in_child);
	virtual void owner_changed_notify();

	void _propagate_replace_owner(Entity *in_owner, Entity *in_by_owner);

	static void register_members();
	static String _get_name_num_separator();

	friend class SceneState;

	void _add_child_nocheck(Entity *in_child, const StringName &in_name_arg, InternalMode in_internal_mode = INTERNAL_MODE_DISABLED);
	void _set_owner_nocheck(Entity *in_owner);
	void _set_name_nocheck(const StringName &in_name_arg);

	void _set_physics_interpolation_reset_requested(bool in_enable) { data.physics_interpolation_reset_requested = in_enable; }
	bool _is_physics_interpolation_reset_requested() const { return data.physics_interpolation_reset_requested; }

	void _set_use_identity_transform(bool in_enable) { data.use_identity_transform = in_enable; }
	bool _is_using_identity_transform() const { return data.use_identity_transform; }
	int32_t _get_scene_tree_depth() const { return data.depth; }

	// `Stage` delivers input through these.
	void _call_input(const Ref<InputEvent> &in_event);
	void _call_shortcut_input(const Ref<InputEvent> &in_event);
	void _call_unhandled_input(const Ref<InputEvent> &in_event);
	void _call_unhandled_key_input(const Ref<InputEvent> &in_event);

	void _validate_property(PropertyInfo &in_property) const;
	virtual String _to_string() override;

	// Localization

	virtual StringName _get_translation_context_with_override(const StringName &in_context_arg) const { return in_context_arg; }

	Variant _get_node_rpc_config_bind() const {
		return get_entity_rpc_config().duplicate(true);
	}

protected:
	virtual bool _uses_signal_mutex() const override { return false; } // Entity uses thread guards instead.

	virtual void input(const Ref<InputEvent> &in_event);
	virtual void shortcut_input(const Ref<InputEvent> &in_key_event);
	virtual void unhandled_input(const Ref<InputEvent> &in_event);
	virtual void unhandled_key_input(const Ref<InputEvent> &in_key_event);

	ORBLIT_VIRTUAL1(_frame, double)
	ORBLIT_VIRTUAL1(_step, double)
	ORBLIT_VIRTUAL0(_enter_stage)
	ORBLIT_VIRTUAL0(_exit_stage)
	ORBLIT_VIRTUAL0(_start)
	ORBLIT_VIRTUAL0RC(Vector<String>, _get_accessibility_configuration_warnings)
	ORBLIT_VIRTUAL0RC(Vector<String>, _get_configuration_warnings)

	ORBLIT_VIRTUAL1(_input, RequiredParam<InputEvent>)
	ORBLIT_VIRTUAL1(_shortcut_input, RequiredParam<InputEvent>)
	ORBLIT_VIRTUAL1(_unhandled_input, RequiredParam<InputEvent>)
	ORBLIT_VIRTUAL1(_unhandled_key_input, RequiredParam<InputEvent>)

	ORBLIT_VIRTUAL0RC(RID, _get_focused_accessibility_element)

public:
	enum {
		// Derived classes add their own. Each number must be unique among all a node can get.
		NOTIFICATION_ENTER_STAGE = 10,
		NOTIFICATION_EXIT_STAGE = 11,
		NOTIFICATION_START = 13,
		NOTIFICATION_PAUSED = 14,
		NOTIFICATION_UNPAUSED = 15,
		NOTIFICATION_STEP = 16,
		NOTIFICATION_FRAME = 17,
		NOTIFICATION_PARENTED = 18,
		NOTIFICATION_UNPARENTED = 19,
		NOTIFICATION_SCENE_INSTANTIATED = 20,
		NOTIFICATION_DRAG_BEGIN = 21,
		NOTIFICATION_DRAG_END = 22,
		NOTIFICATION_PATH_RENAMED = 23,
		NOTIFICATION_CHILD_ORDER_CHANGED = 24,
		NOTIFICATION_INTERNAL_FRAME = 25,
		NOTIFICATION_INTERNAL_STEP = 26,
		NOTIFICATION_POST_ENTER_STAGE = 27,
		NOTIFICATION_DISABLED = 28,
		NOTIFICATION_ENABLED = 29,
		NOTIFICATION_RESET_PHYSICS_INTERPOLATION = 2001,

		NOTIFICATION_ACCESSIBILITY_UPDATE = 3000,
		NOTIFICATION_ACCESSIBILITY_INVALIDATE = 3001,

		NOTIFICATION_WM_MOUSE_ENTER = 1002,
		NOTIFICATION_WM_MOUSE_EXIT = 1003,
		NOTIFICATION_WM_WINDOW_FOCUS_IN = 1004,
		NOTIFICATION_WM_WINDOW_FOCUS_OUT = 1005,
		NOTIFICATION_WM_CLOSE_REQUEST = 1006,
		NOTIFICATION_WM_GO_BACK_REQUEST = 1007,
		NOTIFICATION_WM_SIZE_CHANGED = 1008,
		NOTIFICATION_WM_DPI_CHANGE = 1009,
		NOTIFICATION_VP_MOUSE_ENTER = 1010,
		NOTIFICATION_VP_MOUSE_EXIT = 1011,
		NOTIFICATION_WM_POSITION_CHANGED = 1012,
		NOTIFICATION_WM_OUTPUT_MAX_LINEAR_VALUE_CHANGED = 1013,

		// `MainLoop` sends these under the same numbers.
		NOTIFICATION_OS_MEMORY_WARNING = 2009,
		NOTIFICATION_TRANSLATION_CHANGED = 2010,
		NOTIFICATION_WM_ABOUT = 2011,
		NOTIFICATION_CRASH = 2012,
		NOTIFICATION_OS_IME_UPDATE = 2013,
		NOTIFICATION_APPLICATION_RESUMED = 2014,
		NOTIFICATION_APPLICATION_PAUSED = 2015,
		NOTIFICATION_APPLICATION_FOCUS_IN = 2016,
		NOTIFICATION_APPLICATION_FOCUS_OUT = 2017,
		NOTIFICATION_TEXT_SYSTEM_CHANGED = 2018,
		NOTIFICATION_APPLICATION_PIP_MODE_ENTERED = 2019,
		NOTIFICATION_APPLICATION_PIP_MODE_EXITED = 2020,

		// Saving and suspending.
		NOTIFICATION_EDITOR_PRE_SAVE = 9001,
		NOTIFICATION_EDITOR_POST_SAVE = 9002,
		NOTIFICATION_SUSPENDED = 9003,
		NOTIFICATION_UNSUSPENDED = 9004
	};

	// Node and tree.

	StringName get_name() const;
	String get_description(bool in_show_not_in_tree = false) const;
	void set_name(const StringName &in_name_arg);

	InternalMode get_internal_mode() const;

	void add_child(RequiredParam<Entity> in_child, bool in_force_readable_name = false, InternalMode in_internal = INTERNAL_MODE_DISABLED);
	void add_sibling(RequiredParam<Entity> in_sibling, bool in_force_readable_name = false);
	void remove_child(RequiredParam<Entity> in_child);

	// Walks the children without copying them. The caller needs thread access to this entity,
	// and must not add, remove or move children during the walk.
	template <bool in_include_internal = true>
	Iterable<ChildrenIterator> iterate_children() const;

	int get_child_count(bool in_include_internal = true) const;
	Entity *get_child(int in_index, bool in_include_internal = true) const;
	TypedArray<Entity> get_children(bool in_include_internal = true) const;
	bool has_entity(const EntityPath &in_path) const;
	Entity *get_entity(const EntityPath &in_path) const;
	Entity *get_entity_or_null(const EntityPath &in_path) const;
	Entity *find_child(const String &in_pattern, bool in_recursive = true, bool in_owned = true) const;
	TypedArray<Entity> find_children(const String &in_pattern, const String &in_type_arg = "", bool in_recursive = true, bool in_owned = true) const;
	bool has_entity_and_resource(const EntityPath &in_path) const;
	Entity *get_entity_and_resource(const EntityPath &in_path, Ref<Resource> &out_res, Vector<StringName> &out_leftover_subpath, bool in_last_is_property = true) const;

	virtual void reparent(RequiredParam<Entity> in_parent, bool in_keep_global_transform = true);
	Entity *get_parent() const;
	Entity *find_parent(const String &in_pattern) const;

	void set_unique_scene_id(int32_t in_unique_id);
	int32_t get_unique_scene_id() const;

	Window *get_window() const;
	Window *get_non_popup_window() const;
	Window *get_last_exclusive_window() const;

	_FORCE_INLINE_ Stage *get_stage() const {
		RETURN_VALUE_IF_NULL(data.tree, nullptr);
		return data.tree;
	}

	_FORCE_INLINE_ bool is_inside_stage() const { return data.tree; }
	bool is_internal() const { return data.internal_mode != INTERNAL_MODE_DISABLED; }

	bool is_ancestor_of(RequiredParam<const Entity> in_node_arg) const;
	bool is_greater_than(RequiredParam<const Entity> in_node_arg) const;

	EntityPath get_path() const;
	EntityPath get_path_to(RequiredParam<const Entity> in_node_arg, bool in_use_unique_path = false) const;
	Entity *find_common_parent_with(const Entity *in_node_arg) const;

	void add_to_group(const StringName &in_identifier, bool in_persistent = false);
	void remove_from_group(const StringName &in_identifier);
	bool is_in_group(const StringName &in_identifier) const;

	struct GroupInfo {
		StringName name;
		bool persistent = false;
	};

	void get_groups(List<GroupInfo> *in_groups) const;
	int get_persistent_group_count() const;

	void move_child(RequiredParam<Entity> in_child, int in_index);
	void _move_child(Entity *in_child, int in_index, bool in_ignore_end = false);

	void set_owner(Entity *in_owner);
	Entity *get_owner() const;
	void get_owned_by(Entity *in_by, List<Entity *> *in_owned);

	void set_unique_name_in_owner(bool in_enabled);
	bool is_unique_name_in_owner() const;

	// The position among all children, or among those of this entity's own section.
	_FORCE_INLINE_ int get_index(bool in_include_internal = true) const {
		// An internal child has no position among the ordinary ones.
		RETURN_VALUE_IF_MSG(!in_include_internal && data.internal_mode != INTERNAL_MODE_DISABLED, -1, "Entity is internal. Can't get index with 'include_internal' being false.");
		if (!data.parent) {
			return data.index;
		}
		data.parent->_update_children_cache();
		if (!in_include_internal) {
			return data.index;
		}
		const int start = data.parent->_section_start(data.internal_mode);
		return start < 0 ? -1 : start + data.index;
	}

	RequiredResult<Tween> create_tween();

	void print_entity_tree();
	void print_entity_tree_pretty();
	String get_entity_tree_string();
	String get_entity_tree_string_pretty();

	void set_scene_file_path(const String &in_scene_file_path);
	String get_scene_file_path() const;

	void set_editor_description(const String &in_editor_description);
	String get_editor_description() const;

	void set_editable_instance(RequiredParam<Entity> in_node_arg, bool in_editable);
	bool is_editable_instance(const Entity *in_node_arg) const;
	Entity *get_deepest_editable_node(Entity *in_start_node) const;

#ifdef TOOLS_ENABLED
	void set_property_pinned(const String &in_property, bool in_pinned);
	bool is_property_pinned(const StringName &in_property) const;
	virtual StringName get_property_store_alias(const StringName &in_property) const;
	bool is_part_of_edited_scene() const;
#else
	bool is_part_of_edited_scene() const { return false; }
#endif
	void get_storable_properties(HashSet<StringName> &out_storable_properties) const;

	// Notifications.

	void propagate_notification(int in_notification);

	void propagate_call(const StringName &in_method, const Array &in_args = Array(), const bool in_parent_first = false);

	// Processing.

	void set_step_enabled(bool in_process);
	double get_step_delta() const;
	bool is_step_enabled() const;

	void set_frame_enabled(bool in_process);
	double get_frame_delta() const;
	bool is_frame_enabled() const;

	void set_internal_step_enabled(bool in_process_internal);
	bool is_internal_step_enabled() const;

	void set_internal_frame_enabled(bool in_process_internal);
	bool is_internal_frame_enabled() const;

	void set_run_priority(int in_priority);
	int get_run_priority() const;

	void set_run_thread_group_order(int in_order_arg);
	int get_run_thread_group_order() const;

	void set_run_physics_priority(int in_priority);
	int get_run_physics_priority() const;

	void set_input_enabled(bool in_enable);
	bool is_input_enabled() const;

	void set_shortcut_input_enabled(bool in_enable);
	bool is_shortcut_input_enabled() const;

	void set_unhandled_input_enabled(bool in_enable);
	bool is_unhandled_input_enabled() const;

	void set_unhandled_key_input_enabled(bool in_enable);
	bool is_unhandled_key_input_enabled() const;

	_FORCE_INLINE_ bool _is_any_processing() const {
		return data.process || data.process_internal || data.physics_process || data.physics_process_internal;
	}
	// A thread group may touch only its own entities. Outside groups, a detached entity is free
	// to use and one in a stage needs a thread that is safe for nodes.
	_FORCE_INLINE_ bool is_accessible_from_caller_thread() const {
		if (current_run_thread_group) {
			return current_run_thread_group == data.run_thread_group_owner;
		}
		return !data.tree || is_current_thread_safe_for_nodes();
	}

	// Every thread group may read every entity.
	_FORCE_INLINE_ bool is_readable_from_caller_thread() const {
		return current_run_thread_group || is_current_thread_safe_for_nodes() || unlikely(!data.tree);
	}

	_FORCE_INLINE_ static bool is_group_processing() { return current_run_thread_group; }

	void set_run_thread_messages(BitField<RunThreadMessages> in_flags_arg);
	BitField<RunThreadMessages> get_run_thread_messages() const;

	void queue_accessibility_update();

	virtual RID get_accessibility_element() const;
	virtual RID get_focused_accessibility_element() const;
	virtual bool accessibility_override_tree_hierarchy() const { return false; }
	virtual Transform2D get_accessibility_transform() const;

	virtual PackedStringArray get_accessibility_configuration_warnings() const;

	Entity *duplicate(int in_flags_arg = DUPLICATE_GROUPS | DUPLICATE_SIGNALS | DUPLICATE_SCRIPTS) const;
#ifdef TOOLS_ENABLED
	Entity *duplicate_from_editor(HashMap<const Entity *, Entity *> &out_duplimap) const;
	Entity *duplicate_from_editor(HashMap<const Entity *, Entity *> &out_duplimap, Entity *in_scene_root, HashMap<Entity *, HashMap<Ref<Resource>, Ref<Resource>>> &in_resource_remap) const;
	void remap_node_resources(Entity *in_node_arg, Entity *in_scene_root, HashMap<Entity *, HashMap<Ref<Resource>, Ref<Resource>>> &in_resource_remap) const;
	void remap_nested_resources(Ref<Resource> in_resource, HashMap<Ref<Resource>, Ref<Resource>> &in_resource_remap) const;
#endif

	// used by editors, to save what has changed only
	void set_scene_instance_state(const Ref<SceneState> &in_state_arg);
	Ref<SceneState> get_scene_instance_state() const;

	void set_scene_inherited_state(const Ref<SceneState> &in_state_arg);
	Ref<SceneState> get_scene_inherited_state() const;

	void set_scene_instance_load_placeholder(bool in_enable);
	bool get_scene_instance_load_placeholder() const;

	template <typename... VarArgs>
	Vector<Variant> make_binds(VarArgs... in_args) {
		Vector<Variant> binds = { in_args... };
		return binds;
	}

	void replace_by(RequiredParam<Entity> in_node_arg, bool in_keep_groups = false);

	void set_run_mode(RunMode in_mode);
	RunMode get_run_mode() const;
	bool can_run() const;
	bool can_process_notification(int in_what) const;

	void set_physics_interpolation_mode(PhysicsInterpolationMode in_mode);
	PhysicsInterpolationMode get_physics_interpolation_mode() const { return data.physics_interpolation_mode; }
	_FORCE_INLINE_ bool is_physics_interpolated() const { return data.physics_interpolated; }
	bool is_physics_interpolated_and_enabled() const;
	void reset_physics_interpolation();

	bool is_enabled() const;
	bool is_ready() const;

	void request_start();

	void set_run_thread_group(RunThreadGroup in_mode);
	RunThreadGroup get_run_thread_group() const;

	static void print_orphan_entities();
	static TypedArray<int> get_orphan_entity_ids();

#ifdef TOOLS_ENABLED
	String validate_child_name(Entity *in_child);
	String prevalidate_child_name(Entity *in_child, StringName in_name_arg);
	void get_argument_options(const StringName &in_function, int in_idx_arg, List<String> *out_options) const override;
#endif
	static String adjust_name_casing(const String &in_name_arg);

	void queue_destroy();

	// Runs once at startup, before any entity is named.
	static void init_node_hrcr();

	void clear_internal_tree_resource_paths();

	_FORCE_INLINE_ Viewport *get_viewport() const { return data.viewport; }

	virtual PackedStringArray get_configuration_warnings() const;

	void update_configuration_warnings();

	void set_display_folded(bool in_folded);
	bool is_displayed_folded() const;

	// Network.

	virtual void set_multiplayer_authority(int in_peer_id, bool in_recursive = true);
	int get_multiplayer_authority() const;
	bool is_multiplayer_authority() const;

	void rpc_config(const StringName &in_method, const Variant &in_config); // How a method may be called over the network.
	const Variant get_entity_rpc_config() const;

	template <typename... VarArgs>
	Error rpc(const StringName &in_method, VarArgs... in_args);

	template <typename... VarArgs>
	Error rpc_id(int in_peer_id, const StringName &in_method, VarArgs... in_args);

	Error rpcp(int in_peer_id, const StringName &in_method, const Variant **in_arg, int in_argcount);

	Ref<MultiplayerAPI> get_multiplayer() const;

	// Internationalization.

	void set_auto_translate_mode(AutoTranslateMode in_mode);
	AutoTranslateMode get_auto_translate_mode() const;
	bool can_auto_translate() const;

	virtual StringName get_translation_domain() const override;
	virtual void set_translation_domain(const StringName &in_domain) override;
	void set_translation_domain_inherited();

	_FORCE_INLINE_ String atr(const String &in_message, const StringName &in_context_arg = "") const {
		return can_auto_translate() ? tr(in_message, _get_translation_context_with_override(in_context_arg)) : in_message;
	}
	_FORCE_INLINE_ String atr_n(const String &in_message, const StringName &in_message_plural, int in_n, const StringName &in_context_arg = "") const {
		if (can_auto_translate()) {
			return tr_n(in_message, in_message_plural, in_n, _get_translation_context_with_override(in_context_arg));
		}
		return in_n == 1 ? in_message : String(in_message_plural);
	}

	// Threading.

	void call_deferred_thread_groupp(const StringName &in_method, const Variant **in_args, int in_argcount, bool in_show_error = false);
	template <typename... VarArgs>
	void call_deferred_thread_group(const StringName &in_method, VarArgs... in_args) {
		Variant args[sizeof...(in_args) + 1] = { in_args..., Variant() }; // +1 makes sure zero sized arrays are also supported.
		const Variant *argptrs[sizeof...(in_args) + 1];
		for (uint32_t i = 0; i < sizeof...(in_args); i++) {
			argptrs[i] = &args[i];
		}
		call_deferred_thread_groupp(in_method, sizeof...(in_args) == 0 ? nullptr : (const Variant **)argptrs, sizeof...(in_args));
	}
	void set_deferred_thread_group(const StringName &in_property, const Variant &in_value);
	void notify_deferred_thread_group(int in_notification);

	void call_thread_safep(const StringName &in_method, const Variant **in_args, int in_argcount, bool in_show_error = false);
	template <typename... VarArgs>
	void call_thread_safe(const StringName &in_method, VarArgs... in_args) {
		Variant args[sizeof...(in_args) + 1] = { in_args..., Variant() }; // +1 makes sure zero sized arrays are also supported.
		const Variant *argptrs[sizeof...(in_args) + 1];
		for (uint32_t i = 0; i < sizeof...(in_args); i++) {
			argptrs[i] = &args[i];
		}
		call_deferred_thread_groupp(in_method, sizeof...(in_args) == 0 ? nullptr : (const Variant **)argptrs, sizeof...(in_args));
	}
	void set_thread_safe(const StringName &in_property, const Variant &in_value);
	void notify_thread_safe(int in_notification);

	// Helpers.

	bool is_instance() const { return !data.scene_file_path.is_empty(); }

	// These inherited functions need proper multithread locking when overridden in Entity.
#ifdef DEBUG_ENABLED

	virtual void set_script(const Variant &in_script) override;
	virtual Variant get_script() const override;

	virtual bool has_meta(const StringName &in_name_arg) const override;
	virtual void set_meta(const StringName &in_name_arg, const Variant &in_value) override;
	virtual void remove_meta(const StringName &in_name_arg) override;
	virtual Variant get_meta(const StringName &in_name_arg, const Variant &in_default = Variant()) const override;
	virtual void get_meta_list(List<StringName> *in_list_arg) const override;

	virtual Error emit_signalp(const StringName &in_name_arg, const Variant **in_args, int in_argcount) override;
	virtual bool has_signal(const StringName &in_name_arg) const override;
	virtual void get_signal_list(List<MethodInfo> *in_signals) const override;
	virtual void get_signal_connection_list(const StringName &in_signal, List<Connection> *in_connections) const override;
	virtual void get_all_signal_connections(List<Connection> *in_connections) const override;
	virtual int get_persistent_signal_connection_count() const override;
	virtual uint32_t get_signal_connection_flags(const StringName &in_name_arg, const Callable &in_callable) const override;
	virtual void get_signals_connected_to_this(List<Connection> *in_connections) const override;

	virtual Error connect(const StringName &in_signal, const Callable &in_callable, uint32_t in_flags_arg = 0) override;
	virtual void disconnect(const StringName &in_signal, const Callable &in_callable) override;
	virtual bool is_connected(const StringName &in_signal, const Callable &in_callable) const override;
	virtual bool has_connections(const StringName &in_signal) const override;
#endif
	Entity();
	~Entity();
};

DECLARE_VARIANT_ENUM(Entity::DuplicateFlags);
DECLARE_VARIANT_ENUM(Entity::RunMode);
DECLARE_VARIANT_ENUM(Entity::RunThreadGroup);
DECLARE_VARIANT_BITFIELD(Entity::RunThreadMessages);
DECLARE_VARIANT_ENUM(Entity::InternalMode);
DECLARE_VARIANT_ENUM(Entity::PhysicsInterpolationMode);
DECLARE_VARIANT_ENUM(Entity::AutoTranslateMode);

typedef HashSet<Entity *, Entity::Comparator> NodeSet;

// Defined here so that every caller can instantiate them.

template <typename... VarArgs>
Error Entity::rpc(const StringName &in_method, VarArgs... in_args) {
	return rpc_id(0, in_method, in_args...);
}

template <typename... VarArgs>
Error Entity::rpc_id(int in_peer_id, const StringName &in_method, VarArgs... in_args) {
	Variant args[sizeof...(in_args) + 1] = { in_args..., Variant() }; // +1 makes sure zero sized arrays are also supported.
	const Variant *argptrs[sizeof...(in_args) + 1];
	for (uint32_t i = 0; i < sizeof...(in_args); i++) {
		argptrs[i] = &args[i];
	}
	return rpcp(in_peer_id, in_method, sizeof...(in_args) == 0 ? nullptr : (const Variant **)argptrs, sizeof...(in_args));
}

#ifdef DEBUG_ENABLED
#define RETURN_IF_WRONG_THREAD RETURN_IF_MSG(!is_accessible_from_caller_thread(), vformat("%s: The caller thread can't call the function `%s()` on this node. Use `call_deferred()` or `call_deferred_thread_group()` instead.", get_description(), FUNCTION_STR));
#define RETURN_VALUE_IF_WRONG_THREAD(m_ret) RETURN_VALUE_IF_MSG(!is_accessible_from_caller_thread(), (m_ret), vformat("%s: The caller thread can't call the function `%s()` on this node. Use `call_deferred()` or `call_deferred_thread_group()` instead.", get_description(), FUNCTION_STR));
#define ERR_MAIN_THREAD_GUARD RETURN_IF_MSG(is_inside_stage() && !is_current_thread_safe_for_nodes(), vformat("%s: The function `%s()` on this node can only be accessed from the main thread. Use `call_deferred()` instead.", get_description(), FUNCTION_STR));
#define ERR_MAIN_THREAD_GUARD_V(m_ret) RETURN_VALUE_IF_MSG(is_inside_stage() && !is_current_thread_safe_for_nodes(), (m_ret), vformat("%s: The function `%s()` on this node can only be accessed from the main thread. Use `call_deferred()` instead.", get_description(), FUNCTION_STR));
#define ERR_READ_THREAD_GUARD RETURN_IF_MSG(!is_readable_from_caller_thread(), vformat("%s: The function `%s()` on this node can only be accessed from either the main thread or a thread group. Use `call_deferred()` instead.", get_description(), FUNCTION_STR));
#define ERR_READ_THREAD_GUARD_V(m_ret) RETURN_VALUE_IF_MSG(!is_readable_from_caller_thread(), (m_ret), vformat("%s: The function `%s()` on this node can only be accessed from either the main thread or a thread group. Use `call_deferred()` instead.", get_description(), FUNCTION_STR));
#else
#define RETURN_IF_WRONG_THREAD
#define RETURN_VALUE_IF_WRONG_THREAD(m_ret)
#define ERR_MAIN_THREAD_GUARD
#define ERR_MAIN_THREAD_GUARD_V(m_ret)
#define ERR_READ_THREAD_GUARD
#define ERR_READ_THREAD_GUARD_V(m_ret)
#endif

// For `get_configuration_warnings()`. The warning then shows in the scene tree.
#define EXPERIMENTAL_NODE_WARNING warnings.push_back(RTR("This node is marked as experimental and may be subject to removal or major changes in future versions."));
