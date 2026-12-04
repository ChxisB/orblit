/**************************************************************************/
/*  undo_redo.h                                                           */

#pragma once

#include "core/object/ref_counted.h"
#include "core/variant/type_info.h"

class UndoRedo : public Object {
	ORBLIT_CLASS(UndoRedo, Object);
	OBJ_SAVE_TYPE(UndoRedo);

public:
	enum MergeMode {
		MERGE_DISABLE,
		MERGE_ENDS,
		MERGE_ALL
	};

	typedef void (*CommitNotifyCallback)(void *in_ud, const String &in_name_arg);

	typedef void (*MethodNotifyCallback)(void *in_ud, Object *in_base, const StringName &in_name_arg, const Variant **in_args, int in_argcount);
	typedef void (*PropertyNotifyCallback)(void *in_ud, Object *in_base, const StringName &in_property, const Variant &in_value);

private:
	struct Operation {
		enum Type {
			TYPE_METHOD,
			TYPE_PROPERTY,
			TYPE_REFERENCE
		} type;

		bool force_keep_in_merge_ends = false;
		Ref<RefCounted> ref;
		ObjectID object;
		StringName name;
		Callable callable;
		Variant value;

		void delete_reference();
	};

	struct Action {
		String name;
		List<Operation> do_ops;
		List<Operation> undo_ops;
		uint64_t last_tick = 0;
		bool backward_undo_ops = false;
	};

	Vector<Action> actions;
	int current_action = -1;
	bool force_keep_in_merge_ends = false;
	int action_level = 0;
	int max_steps = 0;
	MergeMode merge_mode = MERGE_DISABLE;
	bool merging = false;
	uint64_t version = 1;
	int merge_total = 0;

	void _pop_history_tail();
	void _process_operation_list(List<Operation>::Element *out_elements, bool in_execute);
	void _discard_redo();
	bool _redo(bool in_execute);

	CommitNotifyCallback callback = nullptr;
	void *callback_ud = nullptr;
	void *method_callback_ud = nullptr;
	void *prop_callback_ud = nullptr;

	MethodNotifyCallback method_callback = nullptr;
	PropertyNotifyCallback property_callback = nullptr;

	int committing = 0;

protected:
	static void register_members();

public:
	void create_action(const String &in_name_arg = "", MergeMode in_mode = MERGE_DISABLE, bool in_backward_undo_ops = false);

	void add_do_method(const Callable &in_callable);
	void add_undo_method(const Callable &in_callable);
	void add_do_property(Object *in_object, const StringName &in_property, const Variant &in_value);
	void add_undo_property(Object *in_object, const StringName &in_property, const Variant &in_value);
	void add_do_reference(Object *in_object);
	void add_undo_reference(Object *in_object);

	void start_force_keep_in_merge_ends();
	void end_force_keep_in_merge_ends();

	bool is_committing_action() const;
	void commit_action(bool in_execute = true);

	bool redo();
	bool undo();
	String get_current_action_name() const;
	int get_action_level() const;

	int get_history_count();
	int get_current_action();
	String get_action_name(int in_id_arg);
	void clear_history(bool in_increase_version = true);
	void discard_redo();

	bool has_undo() const;
	bool has_redo() const;

	bool is_merging() const;

	uint64_t get_version() const;

	void set_max_steps(int in_max_steps);
	int get_max_steps() const;

	void set_commit_notify_callback(CommitNotifyCallback in_callback, void *in_ud);

	void set_method_notify_callback(MethodNotifyCallback in_method_callback, void *in_ud);
	void set_property_notify_callback(PropertyNotifyCallback in_property_callback, void *in_ud);

	~UndoRedo();
};

DECLARE_VARIANT_ENUM(UndoRedo::MergeMode);
