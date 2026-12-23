/**************************************************************************/
/*  editor_node_renderer.cpp                                              */

#include "core/config/project_settings.h"
#include "core/object/callable_mp.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "scene/ui/control.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/option_button.h"

void EditorNode::_update_renderer_color() {
	const String method = renderer->get_selected_metadata();
	const Color base = theme->get_color(method + "_color", EditorStringName(Editor));
	const Color mono = theme->get_color(CACHED_NAME("mono_color"), EditorStringName(Editor));

	renderer->add_theme_color_override(SCENE_NAME(font_color), base);
	renderer->add_theme_color_override("font_hover_color", base.lerp(mono, 0.3));
	renderer->add_theme_color_override("font_pressed_color", base.lerp(mono, 0.4));
	renderer->add_theme_color_override("font_hover_pressed_color", base.lerp(mono, 0.5));
}

void EditorNode::_renderer_selected(int in_index) {
	const String chosen = renderer->get_item_metadata(in_index);
	const String current = GET_PROJECT_SETTING("rendering/renderer/rendering_method");
	if (chosen == current) {
		return;
	}

	// The choice only applies after a restart, so the selector keeps showing the running renderer.
	for (int i = 0; i < renderer->get_item_count(); i++) {
		if (renderer->get_item_metadata(i) == current) {
			renderer->select(i);
			break;
		}
	}

	const Callable restart = member_callable(this, &EditorNode::_set_renderer_name_save_and_restart);
	if (video_restart_dialog == nullptr) {
		video_restart_dialog = heap_new(ConfirmationDialog);
		video_restart_dialog->set_ok_button_text(TTRC("Save & Restart"));
		video_restart_dialog->get_label()->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
		gui_base->add_child(video_restart_dialog);
	} else {
		video_restart_dialog->disconnect(SCENE_NAME(confirmed), restart);
	}

	const String mobile_method = chosen == "forward_plus" ? "mobile" : chosen;
	const String web_method = "gl_compatibility";
	video_restart_dialog->connect(SCENE_NAME(confirmed), restart.bind(chosen));
	video_restart_dialog->set_text(
			vformat(TTR("Changing the renderer requires restarting the editor.\n\nChoosing Save & Restart will change the renderer to:\n- Desktop platforms: %s\n- Mobile platforms: %s\n- Web platform: %s"),
					_to_rendering_method_display_name(chosen), _to_rendering_method_display_name(mobile_method), _to_rendering_method_display_name(web_method)));
	video_restart_dialog->popup_centered();

	_update_renderer_color();
}

String EditorNode::_to_rendering_method_display_name(const String &in_rendering_method) const {
	if (in_rendering_method == "forward_plus") {
		return TTR("Forward+");
	}
	if (in_rendering_method == "gl_compatibility") {
		return TTR("Compatibility");
	}
	return in_rendering_method == "mobile" ? TTR("Mobile") : in_rendering_method;
}

void EditorNode::_set_renderer_name_save_and_restart(const String &in_rendering_method) {
	ProjectSettings *settings = ProjectSettings::get_singleton();
	settings->set("rendering/renderer/rendering_method", in_rendering_method);

	// The mobile override follows the choice, so desktop and mobile do not drift apart. Forward+ is
	// paired with the Mobile renderer, so an old Compatibility override cannot stay behind.
	const bool follows_choice = in_rendering_method == "mobile" || in_rendering_method == "gl_compatibility";
	if (follows_choice) {
		settings->set("rendering/renderer/rendering_method.mobile", in_rendering_method);
	} else if (in_rendering_method == "forward_plus") {
		settings->set("rendering/renderer/rendering_method.mobile", "mobile");
	}

	settings->save();
	save_all_scenes();
	restart_editor();
}
