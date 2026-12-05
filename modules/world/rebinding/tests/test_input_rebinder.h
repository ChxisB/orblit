/**************************************************************************/
/*  test_input_rebinder.h                                                 */

#pragma once

#include "../input_rebinder.h"
#include "test_binding_codec.h"

#include "core/input/input_map.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/object/callable_mp.h"
#include "core/os/keyboard.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "tests/signal_watcher.h"
#include "tests/test_macros.h"
#include "tests/test_utils.h"

namespace TestInputRebinder {

using TestBindingCodec::_key;
using TestBindingCodec::_mouse;
using TestBindingCodec::_pad_axis;
using TestBindingCodec::_pad_button;

constexpr const char *ACTIONS[] = { "rb_jump", "rb_fire", "rb_crouch", "rb_other" };
constexpr const char *SIGNALS[] = { "listening_started", "listening_stopped", "binding_changed", "binding_refused" };

Ref<InputEventKey> _phys(Key in_key, bool in_pressed = true) {
	return _key(in_key, Key::NONE, in_pressed);
}

// The arguments of one emission, then of every emission in order, in the shape SIGNAL_CHECK reads.
Array _call(std::initializer_list<const char *> in_args) {
	Array call;
	for (const char *arg : in_args) {
		call.push_back(StringName(arg));
	}
	return call;
}

Array _calls(std::initializer_list<Array> in_calls) {
	Array calls;
	for (const Array &call : in_calls) {
		calls.push_back(call);
	}
	return calls;
}

// Three listed actions and one that is not. rb_jump has a key and a touch, rb_fire a mouse button and a pad
// button, rb_crouch a key, and rb_other a key the rebinder must never touch.
struct Rig {
	InputRebinder *rebinder = heap_new(InputRebinder);

	Rig() {
		InputMap *map = InputMap::get_singleton();
		for (const char *action : ACTIONS) {
			map->add_action(action);
		}
		Ref<InputEventScreenTouch> touch;
		touch.instantiate();
		map->action_add_event("rb_jump", _phys(Key::SPACE));
		map->action_add_event("rb_jump", touch);
		map->action_add_event("rb_fire", _mouse(MouseButton::LEFT));
		map->action_add_event("rb_fire", _pad_button(JoyButton::A));
		map->action_add_event("rb_crouch", _phys(Key::C));
		map->action_add_event("rb_other", _phys(Key::V));

		PackedStringArray listed;
		listed.push_back("rb_jump");
		listed.push_back("rb_fire");
		listed.push_back("rb_crouch");
		rebinder->set_actions(listed);
		for (const char *name : SIGNALS) {
			SIGNAL_WATCH(rebinder, name);
		}
	}

	~Rig() {
		for (const char *name : SIGNALS) {
			SIGNAL_UNWATCH(rebinder, name);
		}
		heap_delete(rebinder);
		for (const char *action : ACTIONS) {
			InputMap::get_singleton()->erase_action(action);
		}
	}

	void enter() { Stage::get_singleton()->get_root()->add_child(rebinder); }

	void press(const Ref<InputEvent> &in_event) { Stage::get_singleton()->get_root()->push_input(in_event); }

	bool was_eaten() const { return Stage::get_singleton()->get_root()->is_input_handled(); }

	// Listens for in_action_arg and presses in_event, so the next check sees the result.
	void rebind(const char *in_action_arg, const Ref<InputEvent> &in_event) {
		rebinder->begin_listening(in_action_arg);
		press(in_event);
	}

	bool holds(const char *in_action_arg, const Ref<InputEvent> &in_probe) const {
		for (const Ref<InputEvent> &event : *InputMap::get_singleton()->action_get_events(in_action_arg)) {
			if (event->is_match(in_probe, true)) {
				return true;
			}
		}
		return false;
	}

	int count(const char *in_action_arg) const {
		return InputMap::get_singleton()->action_get_events(in_action_arg)->size();
	}
};

void _write(const String &in_path, const String &in_text) {
	const Ref<FileAccess> file = FileAccess::open(in_path, FileAccess::WRITE);
	REQUIRE(file.is_valid());
	file->store_string(in_text);
}

TEST_CASE("[Stage][InputRebinder] Listening starts and stops with a signal each") {
	Rig rig;
	rig.enter();
	rig.rebinder->begin_listening("rb_jump");
	CHECK(rig.rebinder->is_listening());
	CHECK(rig.rebinder->get_listening_action() == StringName("rb_jump"));
	SIGNAL_CHECK("listening_started", _calls({ _call({ "rb_jump" }) }));

	rig.rebinder->cancel_listening();
	CHECK_FALSE(rig.rebinder->is_listening());
	SIGNAL_CHECK("listening_stopped", _calls({ _call({ "rb_jump" }) }));

	rig.rebinder->cancel_listening();
	SIGNAL_CHECK_FALSE("listening_stopped");
}

TEST_CASE("[Stage][InputRebinder] An action outside the list cannot be listened for") {
	Rig rig;
	MUTE_ERROR_PRINTING;
	rig.rebinder->begin_listening("rb_other");
	rig.rebinder->begin_listening("rb_missing");
	UNMUTE_ERROR_PRINTING;
	CHECK_FALSE(rig.rebinder->is_listening());
	SIGNAL_CHECK_FALSE("listening_started");
}

TEST_CASE("[Stage][InputRebinder] Listening for a second action stops the first") {
	Rig rig;
	rig.enter();
	rig.rebinder->begin_listening("rb_jump");
	rig.rebinder->begin_listening("rb_fire");
	CHECK(rig.rebinder->get_listening_action() == StringName("rb_fire"));
	SIGNAL_CHECK("listening_stopped", _calls({ _call({ "rb_jump" }) }));
	SIGNAL_CHECK("listening_started", _calls({ _call({ "rb_jump" }), _call({ "rb_fire" }) }));
}

TEST_CASE("[Stage][InputRebinder] A key press rebinds the action for every device") {
	Rig rig;
	rig.enter();
	rig.rebind("rb_jump", _key(Key::F, Key::F));

	CHECK(rig.holds("rb_jump", _phys(Key::F)));
	CHECK_FALSE(rig.holds("rb_jump", _phys(Key::SPACE)));
	CHECK(InputMap::get_singleton()->event_is_action(_key(Key::F, Key::F), "rb_jump"));
	CHECK_FALSE(InputMap::get_singleton()->event_is_action(_key(Key::SPACE, Key::SPACE), "rb_jump"));
	CHECK_FALSE(rig.rebinder->is_listening());
	CHECK(rig.was_eaten());
	SIGNAL_CHECK("binding_changed", _calls({ _call({ "rb_jump" }) }));
	SIGNAL_CHECK("listening_stopped", _calls({ _call({ "rb_jump" }) }));
}

TEST_CASE("[Stage][InputRebinder] Input is left alone while nothing is listening") {
	Rig rig;
	rig.enter();
	rig.press(_key(Key::F, Key::F));
	CHECK_FALSE(rig.was_eaten());
	CHECK(rig.holds("rb_jump", _phys(Key::SPACE)));
	CHECK_FALSE(rig.holds("rb_jump", _phys(Key::F)));
	SIGNAL_CHECK_FALSE("binding_changed");
}

TEST_CASE("[Stage][InputRebinder] A release, an echo and a small stick move are eaten and listening goes on") {
	Rig rig;
	rig.enter();
	rig.rebinder->begin_listening("rb_jump");

	rig.press(_key(Key::F, Key::F, false));
	CHECK(rig.was_eaten());
	Ref<InputEventKey> echo = _key(Key::F, Key::F);
	echo->set_echo(true);
	rig.press(echo);
	CHECK(rig.was_eaten());
	rig.press(_pad_axis(JoyAxis::LEFT_X, 0.2f));
	CHECK(rig.was_eaten());

	CHECK(rig.rebinder->is_listening());
	CHECK(rig.holds("rb_jump", _phys(Key::SPACE)));
	SIGNAL_CHECK_FALSE("binding_changed");
}

TEST_CASE("[Stage][InputRebinder] Escape cancels and leaves the binding as it was") {
	Rig rig;
	rig.enter();
	rig.rebind("rb_jump", _key(Key::ESCAPE, Key::ESCAPE));
	CHECK_FALSE(rig.rebinder->is_listening());
	CHECK(rig.was_eaten());
	CHECK(rig.holds("rb_jump", _phys(Key::SPACE)));
	SIGNAL_CHECK("listening_stopped", _calls({ _call({ "rb_jump" }) }));
	SIGNAL_CHECK_FALSE("binding_changed");
}

TEST_CASE("[Stage][InputRebinder] A binding replaces its own group and leaves the other one") {
	Rig rig;
	rig.enter();
	rig.rebind("rb_fire", _key(Key::F, Key::F));
	CHECK(rig.holds("rb_fire", _phys(Key::F)));
	CHECK_FALSE(rig.holds("rb_fire", _mouse(MouseButton::LEFT)));
	CHECK(rig.holds("rb_fire", _pad_button(JoyButton::A)));

	rig.rebind("rb_fire", _pad_button(JoyButton::B));
	CHECK(rig.holds("rb_fire", _pad_button(JoyButton::B)));
	CHECK_FALSE(rig.holds("rb_fire", _pad_button(JoyButton::A)));
	CHECK(rig.holds("rb_fire", _phys(Key::F)));
	CHECK(rig.count("rb_fire") == 2);
}

TEST_CASE("[Stage][InputRebinder] An event that is not a key or a button stays on the action") {
	Rig rig;
	rig.enter();
	rig.rebind("rb_jump", _key(Key::F, Key::F));
	CHECK(rig.count("rb_jump") == 2);
}

TEST_CASE("[Stage][InputRebinder] Steal takes the binding from the other action") {
	Rig rig;
	rig.enter();
	rig.rebind("rb_jump", _key(Key::C, Key::C));
	CHECK(rig.holds("rb_jump", _phys(Key::C)));
	CHECK(rig.count("rb_crouch") == 0);
	SIGNAL_CHECK("binding_changed", _calls({ _call({ "rb_crouch" }), _call({ "rb_jump" }) }));
}

TEST_CASE("[Stage][InputRebinder] Refuse keeps both actions and says who holds the key") {
	Rig rig;
	rig.enter();
	rig.rebinder->set_on_conflict(InputRebinder::CONFLICT_REFUSE);
	rig.rebind("rb_jump", _key(Key::C, Key::C));
	CHECK(rig.holds("rb_crouch", _phys(Key::C)));
	CHECK(rig.holds("rb_jump", _phys(Key::SPACE)));
	CHECK_FALSE(rig.holds("rb_jump", _phys(Key::C)));
	CHECK_FALSE(rig.rebinder->is_listening());
	SIGNAL_CHECK("binding_refused", _calls({ _call({ "rb_jump", "rb_crouch" }) }));
	SIGNAL_CHECK_FALSE("binding_changed");
}

TEST_CASE("[Stage][InputRebinder] Allow lets two actions share a binding") {
	Rig rig;
	rig.enter();
	rig.rebinder->set_on_conflict(InputRebinder::CONFLICT_ALLOW);
	rig.rebind("rb_jump", _key(Key::C, Key::C));
	CHECK(rig.holds("rb_jump", _phys(Key::C)));
	CHECK(rig.holds("rb_crouch", _phys(Key::C)));
	SIGNAL_CHECK("binding_changed", _calls({ _call({ "rb_jump" }) }));
}

TEST_CASE("[Stage][InputRebinder] An action that is not listed keeps its binding") {
	Rig rig;
	rig.enter();
	rig.rebind("rb_jump", _key(Key::V, Key::V));
	CHECK(rig.holds("rb_jump", _phys(Key::V)));
	CHECK(rig.holds("rb_other", _phys(Key::V)));
}

TEST_CASE("[Stage][InputRebinder] A stick pushed the other way is not a conflict") {
	Rig rig;
	rig.enter();
	rig.rebind("rb_jump", _pad_axis(JoyAxis::LEFT_X, 0.9f));
	rig.rebind("rb_crouch", _pad_axis(JoyAxis::LEFT_X, -0.9f));
	CHECK(rig.holds("rb_jump", _pad_axis(JoyAxis::LEFT_X, 1.0f)));
	CHECK(rig.holds("rb_crouch", _pad_axis(JoyAxis::LEFT_X, -1.0f)));

	rig.rebind("rb_fire", _pad_axis(JoyAxis::LEFT_X, 0.9f));
	CHECK(rig.holds("rb_fire", _pad_axis(JoyAxis::LEFT_X, 1.0f)));
	CHECK_FALSE(rig.holds("rb_jump", _pad_axis(JoyAxis::LEFT_X, 1.0f)));
	CHECK(rig.holds("rb_crouch", _pad_axis(JoyAxis::LEFT_X, -1.0f)));
}

TEST_CASE("[Stage][InputRebinder] The axis threshold decides when a stick binds") {
	Rig rig;
	rig.enter();
	rig.rebinder->set_axis_threshold(0.9f);
	rig.rebinder->begin_listening("rb_jump");
	rig.press(_pad_axis(JoyAxis::LEFT_X, 0.8f));
	CHECK(rig.rebinder->is_listening());
	rig.press(_pad_axis(JoyAxis::LEFT_X, 0.95f));
	CHECK_FALSE(rig.rebinder->is_listening());
	CHECK(rig.holds("rb_jump", _pad_axis(JoyAxis::LEFT_X, 1.0f)));
}

TEST_CASE("[Stage][InputRebinder] The threshold stays between a tenth and one") {
	InputRebinder *rebinder = heap_new(InputRebinder);
	rebinder->set_axis_threshold(0.0f);
	CHECK(rebinder->get_axis_threshold() == doctest::Approx(0.1f));
	rebinder->set_axis_threshold(5.0f);
	CHECK(rebinder->get_axis_threshold() == doctest::Approx(1.0f));
	heap_delete(rebinder);
}

TEST_CASE("[Stage][InputRebinder] A key shows as its label with no Physical suffix") {
	Rig rig;
	const String text = rig.rebinder->get_binding_text("rb_jump", InputRebinder::GROUP_KEYBOARD);
	CHECK(text == "Space");
}

TEST_CASE("[Stage][InputRebinder] A pad button shows its number and name") {
	Rig rig;
	const String text = rig.rebinder->get_binding_text("rb_fire", InputRebinder::GROUP_GAMEPAD);
	CHECK(text.begins_with("Joypad Button 0"));
}

TEST_CASE("[Stage][InputRebinder] A group with nothing to show gives an empty text") {
	Rig rig;
	CHECK(rig.rebinder->get_binding_text("rb_jump", InputRebinder::GROUP_GAMEPAD).is_empty());
	CHECK(rig.rebinder->get_binding_text("rb_missing", InputRebinder::GROUP_KEYBOARD).is_empty());
}

TEST_CASE("[Stage][InputRebinder] Reset puts back every original event, touch included") {
	Rig rig;
	rig.enter();
	rig.rebind("rb_fire", _key(Key::F, Key::F));
	rig.rebind("rb_jump", _key(Key::G, Key::G));
	SIGNAL_DISCARD("binding_changed");

	rig.rebinder->reset_action("rb_jump");
	CHECK(rig.holds("rb_jump", _phys(Key::SPACE)));
	CHECK_FALSE(rig.holds("rb_jump", _phys(Key::G)));
	CHECK(rig.count("rb_jump") == 2);
	CHECK(rig.holds("rb_fire", _phys(Key::F)));
	SIGNAL_CHECK("binding_changed", _calls({ _call({ "rb_jump" }) }));

	rig.rebinder->reset_action("rb_jump");
	SIGNAL_CHECK_FALSE("binding_changed");
}

TEST_CASE("[Stage][InputRebinder] Reset all undoes a steal on both actions") {
	Rig rig;
	rig.enter();
	rig.rebind("rb_jump", _key(Key::C, Key::C));
	rig.rebinder->reset_all();
	CHECK(rig.holds("rb_jump", _phys(Key::SPACE)));
	CHECK(rig.holds("rb_crouch", _phys(Key::C)));
	CHECK_FALSE(rig.holds("rb_jump", _phys(Key::C)));
	const Dictionary actions = rig.rebinder->get_bindings()["actions"];
	CHECK(actions.is_empty());
}

TEST_CASE("[Stage][InputRebinder] The saved data holds only the actions that changed") {
	Rig rig;
	rig.enter();
	const Dictionary before = rig.rebinder->get_bindings();
	const Dictionary none = before["actions"];
	CHECK(int(before["version"]) == 1);
	CHECK(none.is_empty());

	rig.rebind("rb_jump", _key(Key::F, Key::F));
	const Dictionary after = rig.rebinder->get_bindings();
	const Dictionary actions = after["actions"];
	CHECK(actions.size() == 1);
	REQUIRE(actions.has("rb_jump"));
	const Array saved = actions["rb_jump"];
	REQUIRE(saved.size() == 1);
	const Dictionary entry = saved[0];
	CHECK(entry["type"] == "key");
}

TEST_CASE("[Stage][InputRebinder] Saved bindings apply again and reset still reaches the originals") {
	Rig rig;
	rig.enter();
	rig.rebind("rb_jump", _key(Key::F, Key::F));
	rig.rebind("rb_fire", _key(Key::G, Key::G));
	const Dictionary saved = rig.rebinder->get_bindings();
	rig.rebinder->reset_all();
	REQUIRE(rig.holds("rb_jump", _phys(Key::SPACE)));

	rig.rebinder->set_bindings(saved);
	CHECK(rig.holds("rb_jump", _phys(Key::F)));
	CHECK_FALSE(rig.holds("rb_jump", _phys(Key::SPACE)));
	CHECK(rig.holds("rb_fire", _phys(Key::G)));
	CHECK(rig.holds("rb_fire", _pad_button(JoyButton::A)));

	rig.rebinder->reset_all();
	CHECK(rig.holds("rb_jump", _phys(Key::SPACE)));
	CHECK(rig.holds("rb_fire", _mouse(MouseButton::LEFT)));
}

TEST_CASE("[Stage][InputRebinder] A bad entry is skipped and the other entries still apply") {
	Rig rig;
	Dictionary good = TestBindingCodec::_entry("key", "physical_keycode", int(Key::F));

	Array too_many;
	for (int i = 0; i < 9; i++) {
		too_many.push_back(good);
	}
	Array one_bad;
	one_bad.push_back(good);
	one_bad.push_back(5);
	Array fine;
	fine.push_back(good);

	Dictionary actions;
	actions["rb_jump"] = fine;
	actions["rb_crouch"] = one_bad;
	actions["rb_fire"] = too_many;
	actions["rb_other"] = fine;
	actions["rb_missing"] = fine;
	actions[5] = fine;
	Dictionary data;
	data["version"] = 1;
	data["actions"] = actions;

	MUTE_ERROR_PRINTING;
	rig.rebinder->set_bindings(data);
	UNMUTE_ERROR_PRINTING;

	CHECK(rig.holds("rb_jump", _phys(Key::F)));
	CHECK(rig.holds("rb_crouch", _phys(Key::C)));
	CHECK(rig.count("rb_fire") == 2);
	CHECK(rig.holds("rb_fire", _mouse(MouseButton::LEFT)));
	CHECK(rig.holds("rb_other", _phys(Key::V)));
	CHECK_FALSE(rig.holds("rb_other", _phys(Key::F)));
	CHECK_FALSE(InputMap::get_singleton()->has_action("rb_missing"));
}

TEST_CASE("[Stage][InputRebinder] Data of another version or with no actions section changes nothing") {
	Rig rig;
	Dictionary actions;
	Array fine;
	fine.push_back(TestBindingCodec::_entry("key", "physical_keycode", int(Key::F)));
	actions["rb_jump"] = fine;

	Dictionary wrong_version;
	wrong_version["version"] = 2;
	wrong_version["actions"] = actions;
	Dictionary no_actions;
	no_actions["version"] = 1;

	MUTE_ERROR_PRINTING;
	rig.rebinder->set_bindings(wrong_version);
	rig.rebinder->set_bindings(no_actions);
	rig.rebinder->set_bindings(Dictionary());
	UNMUTE_ERROR_PRINTING;
	CHECK(rig.holds("rb_jump", _phys(Key::SPACE)));
	CHECK_FALSE(rig.holds("rb_jump", _phys(Key::F)));
}

TEST_CASE("[Stage][InputRebinder] A file keeps the changes between runs") {
	Rig rig;
	rig.enter();
	rig.rebind("rb_jump", _key(Key::F, Key::F));
	rig.rebind("rb_fire", _pad_axis(JoyAxis::RIGHT_Y, -0.9f));
	const String path = TestUtils::get_temp_path("rebinder_roundtrip.json");

	CHECK(rig.rebinder->save_file(path) == OK);
	rig.rebinder->reset_all();
	REQUIRE(rig.holds("rb_jump", _phys(Key::SPACE)));

	CHECK(rig.rebinder->load_file(path) == OK);
	CHECK(rig.holds("rb_jump", _phys(Key::F)));
	CHECK(rig.holds("rb_fire", _pad_axis(JoyAxis::RIGHT_Y, -1.0f)));
	CHECK_FALSE(rig.holds("rb_fire", _pad_button(JoyButton::A)));
	DirAccess::remove_file_or_error(path);
}

TEST_CASE("[Stage][InputRebinder] A file that is missing, not JSON, not an object or too big is an error") {
	Rig rig;
	const String path = TestUtils::get_temp_path("rebinder_bad.json");

	CHECK(rig.rebinder->load_file(TestUtils::get_temp_path("rebinder_missing.json")) != OK);

	_write(path, "not json");
	CHECK(rig.rebinder->load_file(path) == ERR_PARSE_ERROR);
	_write(path, "[]");
	CHECK(rig.rebinder->load_file(path) == ERR_PARSE_ERROR);
	_write(path, String(" ").repeat(1024 * 1024 + 1));
	CHECK(rig.rebinder->load_file(path) == ERR_FILE_CORRUPT);
	CHECK(rig.holds("rb_jump", _phys(Key::SPACE)));
	DirAccess::remove_file_or_error(path);
}

TEST_CASE("[Stage][InputRebinder] Leaving the stage ends listening") {
	Rig rig;
	rig.enter();
	rig.rebinder->begin_listening("rb_jump");
	Stage::get_singleton()->get_root()->remove_child(rig.rebinder);
	CHECK_FALSE(rig.rebinder->is_listening());
	SIGNAL_CHECK("listening_stopped", _calls({ _call({ "rb_jump" }) }));
}

class Relistener : public Object {
	ORBLIT_CLASS(Relistener, Object);

public:
	InputRebinder *rebinder = nullptr;
	StringName last_changed;

	void again(const StringName &in_action_arg) {
		last_changed = in_action_arg;
		rebinder->begin_listening("rb_fire");
	}
};

TEST_CASE("[Stage][InputRebinder] A handler of binding_changed can start the next bind") {
	Rig rig;
	rig.enter();
	Relistener *handler = heap_new(Relistener);
	handler->rebinder = rig.rebinder;
	rig.rebinder->connect("binding_changed", member_callable(handler, &Relistener::again));

	rig.rebind("rb_jump", _key(Key::F, Key::F));
	CHECK(rig.rebinder->is_listening());
	CHECK(rig.rebinder->get_listening_action() == StringName("rb_fire"));
	CHECK(handler->last_changed == StringName("rb_jump"));
	heap_delete(handler);
}

TEST_CASE("[Stage][InputRebinder] An empty list of actions is a configuration warning") {
	InputRebinder *rebinder = heap_new(InputRebinder);
	const int empty = rebinder->get_configuration_warnings().size();
	PackedStringArray listed;
	listed.push_back("rb_jump");
	rebinder->set_actions(listed);
	CHECK(rebinder->get_configuration_warnings().size() == empty - 1);
	heap_delete(rebinder);
}

} // namespace TestInputRebinder
