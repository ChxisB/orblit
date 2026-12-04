/**************************************************************************/
/*  editor_validation_panel.cpp                                           */

#include "editor_validation_panel.h"

#include "core/object/callable_mp.h"
#include "editor/editor_string_names.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/box_container.h"
#include "scene/ui/button.h"
#include "scene/ui/label.h"

void EditorValidationPanel::_update() {
	for (const KeyValue<int, String> &E : valid_messages) {
		set_message(E.key, E.value, MSG_OK);
	}

	valid = true;
	update_callback.call();

	if (accept_button) {
		accept_button->set_disabled(!valid);
	}
	pending_update = false;
}

void EditorValidationPanel::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_TRANSLATION_CHANGED: {
			if (is_visible_in_stage()) {
				update();
			} else {
				pending_update = true;
			}
		} break;

		case NOTIFICATION_THEME_CHANGED: {
			theme_cache.valid_color = get_theme_color(CACHED_NAME("success_color"), EditorStringName(Editor));
			theme_cache.warning_color = get_theme_color(CACHED_NAME("warning_color"), EditorStringName(Editor));
			theme_cache.error_color = get_theme_color(CACHED_NAME("error_color"), EditorStringName(Editor));
		} break;

		case NOTIFICATION_VISIBILITY_CHANGED: {
			if (is_visible_in_stage() && pending_update) {
				_update();
			}
		} break;
	}
}

void EditorValidationPanel::add_line(int in_id_arg, const String &in_valid_message) {
	RETURN_IF(valid_messages.has(in_id_arg));

	Label *label = heap_new(Label);
	label->set_focus_mode(FOCUS_ACCESSIBILITY);
	label->set_custom_minimum_size(Size2(200 * EDSCALE, 0));
	label->set_vertical_alignment(VERTICAL_ALIGNMENT_CENTER);
	label->set_autowrap_mode(TextSystem::AUTOWRAP_WORD_SMART);
	label->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	message_container->add_child(label);

	valid_messages[in_id_arg] = in_valid_message;
	labels[in_id_arg] = label;
}

void EditorValidationPanel::set_accept_button(Button *in_button) {
	accept_button = in_button;
}

void EditorValidationPanel::set_update_callback(const Callable &in_callback) {
	update_callback = in_callback;
}

void EditorValidationPanel::update() {
	RETURN_IF(!update_callback.is_valid());

	if (pending_update) {
		return;
	}
	pending_update = true;

	if (is_visible_in_stage()) {
		member_callable(this, &EditorValidationPanel::_update).call_deferred();
	}
}

void EditorValidationPanel::set_message(int in_id_arg, const String &in_text, MessageType in_type_arg, bool in_auto_prefix) {
	RETURN_IF(!valid_messages.has(in_id_arg));

	Label *label = labels[in_id_arg];
	if (in_text.is_empty()) {
		label->hide();
		return;
	}
	label->show();

	if (in_auto_prefix) {
		label->set_text(String(U"•  ") + TTR(in_text));
	} else {
		label->set_text(TTR(in_text));
	}

	switch (in_type_arg) {
		case MSG_OK:
			label->add_theme_color_override(SCENE_NAME(font_color), theme_cache.valid_color);
			break;
		case MSG_WARNING:
			label->add_theme_color_override(SCENE_NAME(font_color), theme_cache.warning_color);
			break;
		case MSG_ERROR:
			label->add_theme_color_override(SCENE_NAME(font_color), theme_cache.error_color);
			valid = false;
			break;
		case MSG_INFO:
			label->remove_theme_color_override(SCENE_NAME(font_color));
			break;
	}
}

bool EditorValidationPanel::is_valid() const {
	return valid;
}

EditorValidationPanel::EditorValidationPanel() {
	set_v_size_flags(SIZE_EXPAND_FILL);

	message_container = heap_new(VBoxContainer);
	add_child(message_container);
}
