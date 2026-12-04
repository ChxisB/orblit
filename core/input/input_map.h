/**************************************************************************/
/*  input_map.h                                                           */

#pragma once

#include "core/containers/hash_map.h"
#include "core/input/input_event.h"
#include "core/object/object.h"

template <typename T>
class TypedArray;

// Maps action names to the input events that trigger them, plus the default
// shortcuts the engine and editor ship with.
class InputMap : public Object {
	ORBLIT_CLASS(InputMap, Object);

public:
	// Device id of a bound event that matches input from any device.
	static constexpr int ALL_DEVICES = -1;

	struct Action {
		int id;
		float deadzone;
		List<Ref<InputEvent>> inputs;
	};

	static constexpr float DEFAULT_DEADZONE = 0.2f;
	// Toggle actions (the default `ui_*` actions and axes used as buttons) need a larger deadzone (GH-103360).
	static constexpr float DEFAULT_TOGGLE_DEADZONE = 0.5f;

private:
	static inline InputMap *singleton = nullptr;

	// Mutable so that const queries can hand out an editable Action to the matching code.
	mutable HashMap<StringName, Action> input_map;
	HashMap<String, List<Ref<InputEvent>>> default_builtin_cache;
	HashMap<String, List<Ref<InputEvent>>> default_builtin_with_overrides_cache;

	// Returns null when no action has that name. It prints nothing, so a caller reports the miss itself.
	Action *find_action(const StringName &in_action) const;
	// Returns the bound event that matches, or null. The optional outputs describe that match.
	List<Ref<InputEvent>>::Element *find_matching_event(Action &in_action, const Ref<InputEvent> &in_event, bool in_exact_match = false, bool *out_pressed = nullptr, float *out_strength = nullptr, float *out_raw_strength = nullptr, int *out_event_index = nullptr) const;

	TypedArray<InputEvent> get_action_events_as_array(const StringName &in_action_arg);

protected:
	static void register_members();

public:
	static _FORCE_INLINE_ InputMap *get_singleton() { return singleton; }

	bool has_action(const StringName &in_action_arg) const;
	TypedArray<StringName> get_actions();
	void add_action(const StringName &in_action_arg, float in_deadzone = DEFAULT_DEADZONE);
	void erase_action(const StringName &in_action_arg);

	String get_action_description(const StringName &in_action_arg) const;

	float action_get_deadzone(const StringName &in_action_arg);
	void action_set_deadzone(const StringName &in_action_arg, float in_deadzone);
	void action_add_event(const StringName &in_action_arg, RequiredParam<InputEvent> in_event);
	bool action_has_event(const StringName &in_action_arg, RequiredParam<InputEvent> in_event);
	void action_erase_event(const StringName &in_action_arg, RequiredParam<InputEvent> in_event);
	void action_erase_events(const StringName &in_action_arg);

	const List<Ref<InputEvent>> *action_get_events(const StringName &in_action_arg);
	bool event_is_action(RequiredParam<InputEvent> in_event, const StringName &in_action_arg, bool in_exact_match = false) const;
	int event_get_index(const Ref<InputEvent> &in_event, const StringName &in_action_arg, bool in_exact_match = false) const;
	bool event_get_action_status(const Ref<InputEvent> &in_event, const StringName &in_action_arg, bool in_exact_match = false, bool *out_pressed = nullptr, float *out_strength = nullptr, float *out_raw_strength = nullptr, int *out_event_index = nullptr) const;

	const HashMap<StringName, Action> &get_action_map() const;
	void load_from_project_settings();
	void load_default();

	// The error text for a missing action. It names the closest existing action when one is similar enough.
	String suggest_actions(const StringName &in_action_arg) const;

#ifdef TOOLS_ENABLED
	virtual void get_argument_options(const StringName &in_function, int in_idx_arg, List<String> *out_options) const override;
#endif

	String get_builtin_display_name(const String &in_name_arg) const;
	// Not const because it fills the cache that get_builtins_with_feature_overrides_applied keeps.
	[[nodiscard]] String get_builtin_actions_text();
	// Insertion order is kept so that related shortcuts stay grouped when listed.
	const HashMap<String, List<Ref<InputEvent>>> &get_builtins();
	const HashMap<String, List<Ref<InputEvent>>> &get_builtins_with_feature_overrides_applied();

	InputMap();
	~InputMap();
};
