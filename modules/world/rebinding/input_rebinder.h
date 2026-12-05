/**************************************************************************/
/*  input_rebinder.h                                                      */

#pragma once

#include "core/containers/hash_map.h"
#include "core/containers/local_vector.h"
#include "core/input/input_event.h"
#include "core/variant/dictionary.h"
#include "scene/stage/entity.h"

// Lets the player change which key, mouse button or pad input an action uses. It edits the InputMap, so every
// node that asks Input about the action sees the new binding. It costs nothing per frame. It listens for input
// only between begin_listening and the next press.
class InputRebinder final : public Entity {
	ORBLIT_CLASS(InputRebinder, Entity);

public:
	// What happens when the new binding is already used by another action in the list.
	enum ConflictRule {
		CONFLICT_ALLOW,
		CONFLICT_STEAL,
		CONFLICT_REFUSE,
	};

	// A press on one group replaces that group's bindings of the action and leaves the other group alone.
	enum BindingGroup {
		GROUP_KEYBOARD,
		GROUP_GAMEPAD,
	};

private:
	static constexpr int FILE_VERSION = 1;
	static constexpr int MAX_BINDINGS_PER_ACTION = 8;

	PackedStringArray actions;
	ConflictRule on_conflict = CONFLICT_STEAL;
	float axis_threshold = 0.6f;
	StringName listening;
	// The events an action had before the first change. Reset puts them back and the save file lists these actions.
	HashMap<StringName, LocalVector<Ref<InputEvent>>> originals;

	[[nodiscard]] bool _is_listed(const StringName &in_action_arg) const;
	[[nodiscard]] static BindingGroup _group_of(const Ref<InputEvent> &in_event);
	[[nodiscard]] static String _event_text(const Ref<InputEvent> &in_event);
	[[nodiscard]] LocalVector<Ref<InputEvent>> _bindable_events(const StringName &in_action_arg) const;
	[[nodiscard]] LocalVector<Ref<InputEvent>> _matching_events(const StringName &in_action_arg, const Ref<InputEvent> &in_binding) const;
	[[nodiscard]] LocalVector<StringName> _find_holders(const StringName &in_action_arg, const Ref<InputEvent> &in_binding) const;
	void _remember(const StringName &in_action_arg);
	void _erase_events(const StringName &in_action_arg, BindingGroup in_group_arg);
	void _assign(const StringName &in_action_arg, const Ref<InputEvent> &in_binding);
	void _load_action(const Variant &in_key, const Variant &in_saved);

protected:
	static void register_members();
	void _notification(int in_what);
	void input(const Ref<InputEvent> &in_event) override;

public:
	void set_actions(const PackedStringArray &in_actions) { actions = in_actions; }
	PackedStringArray get_actions() const { return actions; }
	void set_on_conflict(ConflictRule in_rule) { on_conflict = in_rule; }
	ConflictRule get_on_conflict() const { return on_conflict; }
	void set_axis_threshold(float in_threshold) { axis_threshold = CLAMP(in_threshold, 0.1f, 1.0f); }
	float get_axis_threshold() const { return axis_threshold; }

	// The next key, mouse button, pad button or pushed stick becomes the binding. Escape cancels.
	void begin_listening(const StringName &in_action_arg);
	void cancel_listening();
	bool is_listening() const { return listening != StringName(); }
	StringName get_listening_action() const { return listening; }

	// An empty string when the action has nothing in that group.
	String get_binding_text(const StringName &in_action_arg, BindingGroup in_group_arg) const;

	// Restores the events the action had before the player changed it. Other actions keep their bindings.
	void reset_action(const StringName &in_action_arg);
	void reset_all();

	// Plain data of every changed action. Bindings that are not keys, buttons or sticks are not in it.
	Dictionary get_bindings() const;
	// Skips an action that is unlisted, unknown or holds a bad entry. Call reset_all first to start from the defaults.
	void set_bindings(const Dictionary &in_data_arg);

	Error save_file(const String &in_path) const;
	Error load_file(const String &in_path);

	PackedStringArray get_configuration_warnings() const override;
};

DECLARE_VARIANT_ENUM(InputRebinder::ConflictRule);
DECLARE_VARIANT_ENUM(InputRebinder::BindingGroup);
