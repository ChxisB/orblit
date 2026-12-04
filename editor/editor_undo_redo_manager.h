/**************************************************************************/
/*  editor_undo_redo_manager.h                                            */

#pragma once

#include "core/object/object.h"
#include "core/object/undo_redo.h"

class EditorUndoRedoManager : public Object {
	ORBLIT_CLASS(EditorUndoRedoManager, Object);

	static EditorUndoRedoManager *singleton;

	static constexpr uint64_t UNSAVED_VERSION = 0;

public:
	enum SpecialHistory {
		GLOBAL_HISTORY = 0,
		REMOTE_HISTORY = -9,
		INVALID_HISTORY = -99,
	};

	struct Action {
		int history_id = INVALID_HISTORY;
		double timestamp = 0;
		String action_name;
		UndoRedo::MergeMode merge_mode = UndoRedo::MERGE_DISABLE;
		bool backward_undo_ops = false;
		bool mark_unsaved = true;
	};

	struct History {
		int id = INVALID_HISTORY;
		UndoRedo *undo_redo = nullptr;
		uint64_t saved_version = 1;
		List<Action> undo_stack;
		List<Action> redo_stack;
	};

private:
	HashMap<int, History> history_map;
	Action pending_action;

	bool forced_history = false;
	bool is_committing = false;

	History *_get_newest_undo();

protected:
	static void register_members();

public:
	History &get_or_create_history(int in_idx_arg);
	UndoRedo *get_history_undo_redo(int in_idx_arg) const;
	int get_history_id_for_object(Object *in_object) const;
	History &get_history_for_object(Object *in_object);
	void force_fixed_history();

	void create_action_for_history(const String &in_name_arg, int in_history_id, UndoRedo::MergeMode in_mode = UndoRedo::MERGE_DISABLE, bool in_backward_undo_ops = false, bool in_mark_unsaved = true);
	void create_action(const String &in_name_arg = "", UndoRedo::MergeMode in_mode = UndoRedo::MERGE_DISABLE, Object *in_custom_context = nullptr, bool in_backward_undo_ops = false, bool in_mark_unsaved = true);

	void add_do_methodp(Object *in_object, const StringName &in_method, const Variant **in_args, int in_argcount);
	void add_undo_methodp(Object *in_object, const StringName &in_method, const Variant **in_args, int in_argcount);

	template <typename... VarArgs>
	void add_do_method(Object *in_object, const StringName &in_method, VarArgs... in_args) {
		Variant args[sizeof...(in_args) + 1] = { in_args..., Variant() }; // +1 makes sure zero sized arrays are also supported.
		const Variant *argptrs[sizeof...(in_args) + 1];
		for (uint32_t i = 0; i < sizeof...(in_args); i++) {
			argptrs[i] = &args[i];
		}

		add_do_methodp(in_object, in_method, sizeof...(in_args) == 0 ? nullptr : (const Variant **)argptrs, sizeof...(in_args));
	}

	template <typename... VarArgs>
	void add_undo_method(Object *in_object, const StringName &in_method, VarArgs... in_args) {
		Variant args[sizeof...(in_args) + 1] = { in_args..., Variant() }; // +1 makes sure zero sized arrays are also supported.
		const Variant *argptrs[sizeof...(in_args) + 1];
		for (uint32_t i = 0; i < sizeof...(in_args); i++) {
			argptrs[i] = &args[i];
		}

		add_undo_methodp(in_object, in_method, sizeof...(in_args) == 0 ? nullptr : (const Variant **)argptrs, sizeof...(in_args));
	}

	void _add_do_method(const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg);
	void _add_undo_method(const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg);

	void add_do_property(Object *in_object, const StringName &in_property, const Variant &in_value);
	void add_undo_property(Object *in_object, const StringName &in_property, const Variant &in_value);
	void add_do_reference(Object *in_object);
	void add_undo_reference(Object *in_object);

	void commit_action(bool in_execute = true);
	bool is_committing_action() const;

	bool undo();
	bool undo_history(int in_id_arg);
	bool redo();
	bool redo_history(int in_id_arg);
	void clear_history(int in_idx_arg = INVALID_HISTORY, bool in_increase_version = true);

	void set_history_as_saved(int in_idx_arg);
	void set_history_as_unsaved(int in_idx_arg);
	bool is_history_unsaved(int in_idx_arg);
	bool has_undo();
	bool has_redo();
	bool has_history(int in_idx_arg) const;

	String get_current_action_name();
	int get_current_action_history_id();

	void discard_history(int in_idx_arg, bool in_erase_from_map = true);

	static EditorUndoRedoManager *get_singleton();
	EditorUndoRedoManager();
	~EditorUndoRedoManager();
};

DECLARE_VARIANT_ENUM(EditorUndoRedoManager::SpecialHistory);
