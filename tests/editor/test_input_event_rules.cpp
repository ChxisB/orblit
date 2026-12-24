/**************************************************************************/
/*  test_input_event_rules.cpp                                            */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_input_event_rules)

#ifdef TOOLS_ENABLED

#include "editor/settings/event_listener_line_edit.h"
#include "editor/settings/input_event_list.h"
#include "editor/settings/input_event_rules.h"
#include "scene/ui/tree.h"

namespace TestInputEventRules {

static Ref<InputEventKey> key_with(Key p_keycode, Key p_physical, Key p_label) {
	Ref<InputEventKey> key;
	key.instantiate();
	key->set_keycode(p_keycode);
	key->set_physical_keycode(p_physical);
	key->set_key_label(p_label);
	return key;
}

static bool has_codes(const Ref<InputEventKey> &p_key, Key p_keycode, Key p_physical, Key p_label) {
	return p_key->get_keycode() == p_keycode && p_key->get_physical_keycode() == p_physical && p_key->get_key_label() == p_label;
}

TEST_CASE("[Editor][InputEvents] Events are typed and found among an action's events") {
	const Ref<InputEventKey> key = key_with(Key::A, Key::NONE, Key::NONE);
	CHECK(InputEventRules::type_of(key) == INPUT_KEY);
	CHECK(InputEventRules::type_of(InputEventJoypadButton::create_reference(JoyButton::A)) == INPUT_JOY_BUTTON);
	CHECK(InputEventRules::type_of(InputEventJoypadMotion::create_reference(JoyAxis::LEFT_X, 1)) == INPUT_JOY_MOTION);
	CHECK(InputEventRules::type_of(Ref<InputEvent>()) == 0);

	Array events = { Variant(), key_with(Key::B, Key::NONE, Key::NONE), key };
	CHECK(InputEventRules::find_match(events, key_with(Key::A, Key::NONE, Key::NONE)) == 2);
	CHECK(InputEventRules::find_match(events, key_with(Key::C, Key::NONE, Key::NONE)) == -1);
}

TEST_CASE("[Editor][InputEvents] A key mode keeps one code") {
	CHECK(InputEventRules::mode_of(key_with(Key::A, Key::B, Key::C)) == InputEventRules::KEYMODE_KEYCODE);
	CHECK(InputEventRules::mode_of(key_with(Key::NONE, Key::B, Key::C)) == InputEventRules::KEYMODE_PHY_KEYCODE);
	CHECK(InputEventRules::mode_of(key_with(Key::NONE, Key::NONE, Key::C)) == InputEventRules::KEYMODE_UNICODE);
	CHECK(InputEventRules::mode_of(key_with(Key::NONE, Key::NONE, Key::NONE)) == InputEventRules::KEYMODE_NONE);

	const Ref<InputEventKey> source = key_with(Key::A, Key::B, Key::C);
	const Ref<InputEventKey> key = key_with(Key::A, Key::NONE, Key::NONE);
	InputEventRules::take_mode_code(key, source, InputEventRules::KEYMODE_PHY_KEYCODE);
	CHECK(has_codes(key, Key::NONE, Key::B, Key::NONE));
	InputEventRules::take_mode_code(key, source, InputEventRules::KEYMODE_UNICODE);
	CHECK(has_codes(key, Key::NONE, Key::NONE, Key::C));
	InputEventRules::keep_mode_code(key, -1);
	CHECK(has_codes(key, Key::NONE, Key::NONE, Key::C));
}

TEST_CASE("[Editor][InputEvents] Missing key codes come from the others") {
	const Ref<InputEventKey> from_keycode = key_with(Key::A, Key::NONE, Key::NONE);
	InputEventRules::complete_key_codes(from_keycode);
	CHECK(has_codes(from_keycode, Key::A, Key::A, Key::A));

	const Ref<InputEventKey> from_physical = key_with(Key::NONE, Key::B, Key::NONE);
	InputEventRules::complete_key_codes(from_physical);
	CHECK(has_codes(from_physical, Key::B, Key::B, Key::B));

	const Ref<InputEventKey> from_label = key_with(Key::NONE, Key::NONE, Key::C);
	InputEventRules::complete_key_codes(from_label);
	CHECK(has_codes(from_label, Key::C, Key::C, Key::C));

	// A label outranks the other code.
	const Ref<InputEventKey> labeled = key_with(Key::NONE, Key::B, Key::C);
	InputEventRules::complete_key_codes(labeled);
	CHECK(has_codes(labeled, Key::C, Key::B, Key::C));
}

TEST_CASE("[Editor][InputEvents] A captured event loses what a binding does not keep") {
	const Ref<InputEventKey> key = key_with(Key::A, Key::B, Key::C);
	key->set_pressed(true);
	key->set_window_id(3);
	key->set_location(KeyLocation::LEFT);
	InputEventRules::normalize_captured(key, InputEventRules::KEYMODE_KEYCODE, (int)KeyLocation::UNSPECIFIED);
	CHECK(has_codes(key, Key::A, Key::NONE, Key::NONE));
	CHECK_FALSE(key->is_pressed());
	CHECK(key->get_window_id() == 0);
	CHECK(key->get_location() == KeyLocation::UNSPECIFIED);

	const Ref<InputEventJoypadMotion> motion = InputEventJoypadMotion::create_reference(JoyAxis::LEFT_X, -0.4);
	InputEventRules::normalize_captured(motion, InputEventRules::KEYMODE_KEYCODE, 0);
	CHECK(motion->get_axis_value() == -1);
}

TEST_CASE("[SceneTree][Editor][InputEvents] The list shows the allowed types and reveals an event") {
	Tree *tree = heap_new(Tree);
	const InputEventList::Icons icons;
	InputEventList::fill(tree, { INPUT_KEY | INPUT_MOUSE_BUTTON | INPUT_JOY_MOTION, String() }, icons);
	REQUIRE(tree->get_root()->get_child_count() == 3);
	TreeItem *keys = tree->get_root()->get_child(0);
	TreeItem *mouse = tree->get_root()->get_child(1);
	TreeItem *axes = tree->get_root()->get_child(2);
	CHECK(keys->is_collapsed());
	CHECK(mouse->get_child_count() == InputEventList::MOUSE_BUTTON_COUNT);
	CHECK(axes->get_child_count() == (int)JoyAxis::MAX * 2);

	const Ref<InputEventJoypadMotion> motion = InputEventJoypadMotion::create_reference(JoyAxis::LEFT_Y, 1);
	mouse->set_collapsed(false);
	InputEventList::reveal(tree, motion);
	CHECK(mouse->is_collapsed());
	CHECK_FALSE(axes->is_collapsed());
	REQUIRE(tree->get_selected());
	CHECK(motion->is_match(InputEventList::event_of(tree->get_selected())));

	const Ref<InputEventKey> key = key_with(Key::NONE, Key::ESCAPE, Key::NONE);
	InputEventList::reveal(tree, key);
	CHECK_FALSE(keys->is_collapsed());
	const Ref<InputEventKey> listed = InputEventList::event_of(tree->get_selected());
	REQUIRE(listed.is_valid());
	CHECK(has_codes(listed, Key::ESCAPE, Key::ESCAPE, Key::ESCAPE));

	InputEventList::fill(tree, { INPUT_MOUSE_BUTTON, "no such input" }, icons);
	REQUIRE(tree->get_root()->get_child_count() == 1);
	CHECK(tree->get_root()->get_child(0)->get_child_count() == 0);
	CHECK_FALSE(tree->get_root()->get_child(0)->is_collapsed());
	heap_delete(tree);
}

} // namespace TestInputEventRules

#endif // TOOLS_ENABLED
