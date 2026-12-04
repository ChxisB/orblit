/**************************************************************************/
/*  test_input_event_key.cpp                                              */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_input_event_key)

#include "core/input/input_event.h"
#include "core/os/keyboard.h"

namespace TestInputEventKey {

// The modifier keys that a test case holds down, as bits.
enum HeldModifiers {
	HELD_NOTHING = 0,
	HELD_CTRL = 1,
	HELD_ALT = 2,
	HELD_SHIFT = 4,
};

static void hold_modifiers(InputEventKey &in_key, int in_held) {
	in_key.set_ctrl_pressed(in_held & HELD_CTRL);
	in_key.set_alt_pressed(in_held & HELD_ALT);
	in_key.set_shift_pressed(in_held & HELD_SHIFT);
}

// The Alt key is called Option on macOS.
static String alt_name() {
#ifdef MACOS_ENABLED
	return "Option";
#else
	return "Alt";
#endif
}

static String flag_text(bool in_flag) {
	return in_flag ? "true" : "false";
}

// The text that to_string() gives, written out one part at a time.
struct ExpectedState {
	String keycode;
	String modifiers = "none";
	bool physical = false;
	String location = "unspecified";
	bool pressed = false;
	bool echo = false;

	String text() const {
		return "InputEventKey: keycode=" + keycode + ", mods=" + modifiers + ", physical=" + flag_text(physical) + ", location=" + location + ", pressed=" + flag_text(pressed) + ", echo=" + flag_text(echo);
	}
};

TEST_CASE("[InputEventKey] pressed and echo are separate flags") {
	InputEventKey key;
	for (const bool flag : { true, false }) {
		key.set_pressed(flag);
		key.set_echo(!flag);
		CHECK(key.is_pressed() == flag);
		CHECK(key.is_echo() == !flag);
	}
}

TEST_CASE("[InputEventKey] the keycode and the physical keycode are stored apart") {
	InputEventKey key;
	key.set_keycode(Key::ENTER);
	key.set_physical_keycode(Key::BACKSPACE);

	CHECK(key.get_keycode() == Key::ENTER);
	CHECK(key.get_physical_keycode() == Key::BACKSPACE);
}

TEST_CASE("[InputEventKey] held modifiers are added to both keycodes") {
	InputEventKey key;
	key.set_keycode(Key::ENTER);
	key.set_physical_keycode(Key::SPACE);
	CHECK(key.get_keycode_with_modifiers() == Key::ENTER);
	CHECK(key.get_physical_keycode_with_modifiers() == Key::SPACE);

	key.set_ctrl_pressed(true);
	CHECK(key.get_keycode_with_modifiers() == (Key::ENTER | KeyModifierMask::CTRL));
	CHECK(key.get_physical_keycode_with_modifiers() == (Key::SPACE | KeyModifierMask::CTRL));

	key.set_shift_pressed(true);
	CHECK(key.get_keycode_with_modifiers() == (Key::ENTER | KeyModifierMask::CTRL | KeyModifierMask::SHIFT));
	CHECK(key.get_physical_keycode_with_modifiers() == (Key::SPACE | KeyModifierMask::CTRL | KeyModifierMask::SHIFT));
}

TEST_CASE("[InputEventKey] the unicode character is stored") {
	InputEventKey key;
	for (const char32_t character : { U'x', U'y' }) {
		key.set_unicode(character);
		CHECK(key.get_unicode() == character);
	}
}

TEST_CASE("[InputEventKey] the key location starts unspecified and can be set") {
	InputEventKey key;
	CHECK(key.get_location() == KeyLocation::UNSPECIFIED);

	for (const KeyLocation location : { KeyLocation::LEFT, KeyLocation::RIGHT, KeyLocation::UNSPECIFIED }) {
		key.set_location(location);
		CHECK(key.get_location() == location);
	}
}

TEST_CASE("[InputEventKey] as_text names the key and puts the modifiers first in a fixed order") {
	struct TextCase {
		Key keycode;
		Key physical_keycode;
		int held;
		String expected;
	};
	const String alt = alt_name();
	// A key with only a physical code gets the suffix " - Physical", except for
	// special keys such as Enter. Those have a name on every layout.
	const TextCase cases[] = {
		{ Key::NONE, Key::NONE, HELD_NOTHING, "(unset)" },
		{ Key::NONE, Key::NONE, HELD_CTRL, "Ctrl+(unset)" },
		{ Key::NONE, Key::ENTER, HELD_NOTHING, "Enter" },
		{ Key::NONE, Key::W, HELD_NOTHING, "W - Physical" },
		{ Key::NONE, Key::ENTER, HELD_CTRL, "Ctrl+Enter" },
		{ Key::NONE, Key::W, HELD_CTRL, "Ctrl+W - Physical" },
		{ Key::NONE, Key::ENTER, HELD_CTRL | HELD_ALT | HELD_SHIFT, "Ctrl+" + alt + "+Shift+Enter" },
		{ Key::NONE, Key::W, HELD_CTRL | HELD_ALT | HELD_SHIFT, "Ctrl+" + alt + "+Shift+W - Physical" },
		{ Key::SPACE, Key::NONE, HELD_NOTHING, "Space" },
		{ Key::SPACE, Key::NONE, HELD_CTRL, "Ctrl+Space" },
		{ Key::SPACE, Key::NONE, HELD_CTRL | HELD_ALT | HELD_SHIFT, "Ctrl+" + alt + "+Shift+Space" },
		{ Key::SPACE, Key::W, HELD_NOTHING, "Space" },
	};

	for (const TextCase &entry : cases) {
		InputEventKey key;
		key.set_keycode(entry.keycode);
		key.set_physical_keycode(entry.physical_keycode);
		hold_modifiers(key, entry.held);
		CAPTURE(entry.expected);
		CHECK(key.as_text() == entry.expected);
	}
}

TEST_CASE("[InputEventKey] a key with only a label is described as Unicode") {
	InputEventKey key;
	key.set_key_label(Key::A);
	CHECK(key.as_text() == "A - Unicode");
}

TEST_CASE("[InputEventKey] to_string lists every part of the state") {
	InputEventKey physical_only;
	ExpectedState expected_physical{ "(unset)" };
	CHECK(physical_only.to_string() == expected_physical.text());

	physical_only.set_physical_keycode(Key::ESCAPE);
	expected_physical.keycode = "4194305 (Escape)";
	expected_physical.physical = true;
	CHECK(physical_only.to_string() == expected_physical.text());

	// Each step below changes one part of the state and one part of the text.
	InputEventKey key;
	ExpectedState expected{ "32 (Space)" };
	key.set_keycode(Key::SPACE);
	CHECK(key.to_string() == expected.text());

	key.set_location(KeyLocation::RIGHT);
	expected.location = "right";
	CHECK(key.to_string() == expected.text());

	key.set_pressed(true);
	expected.pressed = true;
	CHECK(key.to_string() == expected.text());

	key.set_echo(true);
	expected.echo = true;
	CHECK(key.to_string() == expected.text());

	hold_modifiers(key, HELD_CTRL | HELD_ALT);
	expected.modifiers = "Ctrl+" + alt_name();
	CHECK(key.to_string() == expected.text());
}

TEST_CASE("[InputEventKey] to_string shows the character when only a unicode value is set") {
	InputEventKey key;
	key.set_unicode('x');
	CHECK(key.to_string() == ExpectedState{ "U+78 (x)" }.text());
}

TEST_CASE("[InputEventKey] create_reference sets the logical or the physical keycode") {
	const Ref<InputEventKey> logical = InputEventKey::create_reference(Key::ENTER);
	CHECK(logical->get_keycode() == Key::ENTER);
	CHECK(logical->get_physical_keycode() == Key::NONE);

	const Ref<InputEventKey> physical = InputEventKey::create_reference(Key::ENTER, true);
	CHECK(physical->get_keycode() == Key::NONE);
	CHECK(physical->get_physical_keycode() == Key::ENTER);
}

TEST_CASE("[InputEventKey] create_reference turns modifier masks into held modifiers") {
	const Ref<InputEventKey> key = InputEventKey::create_reference(Key::A | KeyModifierMask::SHIFT | KeyModifierMask::ALT);
	CHECK(key->is_shift_pressed());
	CHECK(key->is_alt_pressed());
	CHECK_FALSE(key->is_ctrl_pressed());
}

// Calls action_match and keeps the three result values.
struct ActionMatch {
	bool matched = false;
	bool pressed = false;
	float strength = 0.0f;
	float raw_strength = 0.0f;

	ActionMatch(const InputEventKey &in_action, const Ref<InputEventKey> &in_event, bool in_exact) {
		matched = in_action.action_match(in_event, in_exact, 0.0f, &pressed, &strength, &raw_strength);
	}
};

TEST_CASE("[InputEventKey] action_match accepts only a real key event") {
	InputEventKey action;
	action.set_keycode(Key::SPACE);

	CHECK_FALSE(action.action_match(Ref<InputEvent>(), false, 0.0f, nullptr, nullptr, nullptr));
}

TEST_CASE("[InputEventKey] action_match compares the keycode and reports the press") {
	InputEventKey action;
	action.set_keycode(Key::SPACE);

	const Ref<InputEventKey> other_key = InputEventKey::create_reference(Key::ENTER);
	CHECK_FALSE(ActionMatch(action, other_key, false).matched);

	const Ref<InputEventKey> same_key = InputEventKey::create_reference(Key::SPACE);
	const ActionMatch released(action, same_key, false);
	CHECK(released.matched);
	CHECK_FALSE(released.pressed);
	CHECK(released.strength == 0.0f);
	CHECK(released.raw_strength == 0.0f);

	same_key->set_pressed(true);
	const ActionMatch pressed(action, same_key, false);
	CHECK(pressed.matched);
	CHECK(pressed.pressed);
	CHECK(pressed.strength == 1.0f);
	CHECK(pressed.raw_strength == 1.0f);
}

TEST_CASE("[InputEventKey] action_match falls back to the physical keycode when there is no keycode") {
	InputEventKey action;
	action.set_physical_keycode(Key::SPACE);

	const Ref<InputEventKey> same_key = InputEventKey::create_reference(Key::SPACE, true);
	const Ref<InputEventKey> other_key = InputEventKey::create_reference(Key::ENTER, true);
	CHECK(ActionMatch(action, same_key, false).matched);
	CHECK_FALSE(ActionMatch(action, other_key, false).matched);
}

TEST_CASE("[InputEventKey] an exact action_match needs the same modifiers") {
	InputEventKey action;
	action.set_keycode(Key::SPACE);
	hold_modifiers(action, HELD_CTRL | HELD_SHIFT);

	const Ref<InputEventKey> event = InputEventKey::create_reference(Key::SPACE);
	hold_modifiers(*event.ptr(), HELD_CTRL | HELD_SHIFT);
	CHECK(ActionMatch(action, event, true).matched);

	event->set_shift_pressed(false);
	CHECK_FALSE(ActionMatch(action, event, true).matched);
}

TEST_CASE("[InputEventKey] is_match accepts only a real key event") {
	InputEventKey action;
	action.set_keycode(Key::SPACE);
	CHECK_FALSE(action.is_match(Ref<InputEvent>(), false));
}

TEST_CASE("[InputEventKey] is_match compares physical keycodes when there is no keycode") {
	InputEventKey action;
	action.set_physical_keycode(Key::SPACE);

	const Ref<InputEventKey> event = InputEventKey::create_reference(Key::SPACE, true);
	CHECK(action.is_match(event, false));

	event->set_physical_keycode(Key::ENTER);
	CHECK_FALSE(action.is_match(event, false));
}

TEST_CASE("[InputEventKey] is_match checks the modifiers only when it must match exactly") {
	InputEventKey action;
	action.set_physical_keycode(Key::SPACE);
	action.set_ctrl_pressed(true);

	const Ref<InputEventKey> event = InputEventKey::create_reference(Key::SPACE, true);
	CHECK(action.is_match(event, false));
	CHECK_FALSE(action.is_match(event, true));

	event->set_ctrl_pressed(true);
	CHECK(action.is_match(event, true));
}

TEST_CASE("[InputEventKey] is_match on a keycode ignores which modifier differs only when not exact") {
	InputEventKey action;
	action.set_keycode(Key::SPACE);
	action.set_ctrl_pressed(true);

	const Ref<InputEventKey> same_modifier = InputEventKey::create_reference(Key::SPACE);
	same_modifier->set_ctrl_pressed(true);
	const Ref<InputEventKey> other_modifier = InputEventKey::create_reference(Key::SPACE);
	other_modifier->set_shift_pressed(true);

	CHECK(action.is_match(same_modifier, true));
	CHECK_FALSE(action.is_match(other_modifier, true));
	CHECK(action.is_match(other_modifier, false));
}

TEST_CASE("[InputEventKey] a keycode that differs never matches") {
	InputEventKey action;
	action.set_keycode(Key::SPACE);
	CHECK(action.is_match(InputEventKey::create_reference(Key::SPACE), false));
	CHECK_FALSE(action.is_match(InputEventKey::create_reference(Key::ENTER), false));
}

TEST_CASE("[InputEventKey] a set location must agree with the event, an unspecified one matches any") {
	InputEventKey action;
	action.set_physical_keycode(Key::SHIFT);

	const Ref<InputEventKey> event = InputEventKey::create_reference(Key::SHIFT, true);
	const KeyLocation locations[] = { KeyLocation::UNSPECIFIED, KeyLocation::LEFT, KeyLocation::RIGHT };
	for (const KeyLocation action_location : locations) {
		for (const KeyLocation event_location : locations) {
			action.set_location(action_location);
			event->set_location(event_location);
			CAPTURE(int(action_location));
			CAPTURE(int(event_location));
			CHECK(action.is_match(event, false) == (action_location == KeyLocation::UNSPECIFIED || action_location == event_location));
		}
	}
}

TEST_CASE("[InputEventKey] the location is ignored when the action uses a keycode") {
	InputEventKey action;
	action.set_keycode(Key::SHIFT);
	action.set_location(KeyLocation::RIGHT);

	const Ref<InputEventKey> event = InputEventKey::create_reference(Key::SHIFT);
	event->set_location(KeyLocation::LEFT);
	CHECK(action.is_match(event, false));
}

} // namespace TestInputEventKey
