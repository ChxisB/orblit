/**************************************************************************/
/*  shader_editor_plugin.cpp                                              */

#include "shader_editor_plugin.h"

#include "core/object/callable_mp.h"
#include "core/variant/variant.h"
#include "editor/docks/editor_dock.h"
#include "editor/docks/editor_dock_manager.h"
#include "editor/editor_node.h"
#include "editor/script/script_editor_base.h"
#include "editor/settings/editor_command_palette.h"
#include "editor/settings/editor_settings.h"
#include "editor/shader/editor_shader_language_plugin.h"
#include "editor/shader/text_shader_language_plugin.h"
#include "editor/themes/editor_scale.h"
#include "scene/resources/shader.h"

void ShaderEditorPlugin::shortcut_input(const Ref<InputEvent> &in_event) {
	if (in_event.is_null() || !in_event->is_pressed() || in_event->is_echo()) {
		return;
	}

	if (make_floating_shortcut.is_valid() && make_floating_shortcut->matches_event(in_event)) {
		shader_dock->make_floating();
	}
}

void ShaderEditorPlugin::make_visible(bool in_visible) {
	if (in_visible) {
		shader_dock->open();
	}
}

void ShaderEditorPlugin::set_current() {
	shader_dock->make_visible();
	TextEditorBase *text_shader_editor = Object::cast_to<TextEditorBase>(shader_container->get_current_editor());
	if (text_shader_editor) {
		text_shader_editor->ensure_focus();
	}
}

void ShaderEditorPlugin::edit(Object *in_object) {
	if (!in_object) {
		return;
	}

	if (Object::cast_to<Shader>(in_object) || Object::cast_to<ShaderInclude>(in_object)) {
		shader_container->edit(Object::cast_to<Resource>(in_object), false);
	}
}

bool ShaderEditorPlugin::handles(Object *in_object) const {
	return Object::cast_to<Shader>(in_object) || Object::cast_to<ShaderInclude>(in_object);
}

void ShaderEditorPlugin::set_window_layout(Ref<ConfigFile> in_layout) {
	if (bool(GET_EDITOR_SETTING("editors/shader_editor/behavior/files/restore_shaders_on_load"))) {
		shader_container->set_window_layout(in_layout);
	}
}

void ShaderEditorPlugin::get_window_layout(Ref<ConfigFile> in_layout) {
	shader_container->get_window_layout(in_layout);
}

String ShaderEditorPlugin::get_unsaved_status(const String &in_for_scene) const {
	const PackedStringArray unsaved_scripts = shader_container->get_unsaved_scripts();
	if (unsaved_scripts.is_empty()) {
		return String();
	}

	PackedStringArray message;
	if (!in_for_scene.is_empty()) {
		PackedStringArray unsaved_built_in_scripts;

		const String scene_file = in_for_scene.get_file();
		for (const String &E : unsaved_scripts) {
			if (!E.is_resource_file() && E.contains(scene_file)) {
				unsaved_built_in_scripts.append(E);
			}
		}

		if (unsaved_built_in_scripts.is_empty()) {
			return String();
		} else {
			message.push_back(TTR("There are unsaved changes in the following built-in resource(s)"));
			message.append_array(unsaved_built_in_scripts);
			return String("\n").join(message);
		}
	}

	message.push_back(TTR("Save changes to the following file(s) before quitting?"));
	message.append_array(unsaved_scripts);
	return String("\n").join(message);
}

void ShaderEditorPlugin::save_external_data() {
	if (!EditorNode::get_singleton()->is_exiting()) {
		shader_container->save_all_scripts();
	}
}

ShaderEditorPlugin::ShaderEditorPlugin() {
	shader_editor_plugin = this;

	Ref<TextShaderLanguagePlugin> text_shader_lang;
	text_shader_lang.instantiate();
	EditorShaderLanguagePlugin::register_shader_language(text_shader_lang);

	set_shortcut_input_enabled(true);

	make_floating_shortcut = ED_SHORTCUT_AND_COMMAND("shader_editor/make_floating", TTRC("Make Floating"));

	shader_dock = heap_new(EditorDock);
	shader_dock->set_name(TTRC("Shader Editor"));
	shader_dock->set_icon_name("ShaderDock");
	shader_dock->set_dock_shortcut(ED_SHORTCUT_AND_COMMAND("bottom_panels/toggle_shader_editor_bottom_panel", TTRC("Toggle Shader Editor Dock"), KeyModifierMask::ALT | Key::S));
	shader_dock->set_default_slot(EditorDock::DOCK_SLOT_BOTTOM);
	shader_dock->set_available_layouts(EditorDock::DOCK_LAYOUT_HORIZONTAL | EditorDock::DOCK_LAYOUT_FLOATING);
	EditorDockManager::get_singleton()->add_dock(shader_dock);

	shader_container = heap_new(DocumentEditorContainer(false, config_section, "shader_editor_cache.cfg"));
	shader_container->set_handled_resource_types({ "Shader", "VisualShader", "ShaderInclude" });

	shader_dock->add_child(shader_container);
	shader_dock->connect("_focused", member_callable(shader_container, &DocumentEditorContainer::focus_active_editor));
}

ShaderEditorPlugin::~ShaderEditorPlugin() {
	EditorShaderLanguagePlugin::clear_registered_shader_languages();
}
