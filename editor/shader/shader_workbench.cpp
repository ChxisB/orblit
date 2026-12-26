/**************************************************************************/
/*  shader_workbench.cpp                                                  */
/**************************************************************************/

#include "shader_workbench.h"

#include "core/io/file_access.h"
#include "core/io/resource_saver.h"
#include "core/object/callable_mp.h"
#include "editor/docks/inspector_dock.h"
#include "editor/editor_data.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/inspector/editor_inspector.h"
#include "editor/script/script_editor_base.h"
#include "editor/script/script_editor_plugin.h"
#include "editor/shader/shader_preview_viewport.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/code_editor.h"
#include "editor/widgets/editor_board.h"
#include "scene/resources/material.h"
#include "scene/spatial/mesh_instance_spatial.h"
#include "scene/ui/button.h"
#include "scene/ui/label.h"
#include "scene/ui/popup_menu.h"
#include "scene/ui/scroll_container.h"
#include "scene/ui/subviewport_container.h"

namespace {

constexpr int LOOK_SIZE = 64;
// Small enough that the panel fits between the side panels on a laptop.
constexpr int PREVIEW_SIZE = 160;
constexpr int SETTINGS_WIDTH = 224;
const char *const PARAMETER_PREFIX = "shader_parameter/";

String setting_name(const String &in_property) {
	return in_property.trim_prefix(PARAMETER_PREFIX).capitalize();
}

Entity *selected_node() {
	const List<Entity *> nodes = EditorNode::get_singleton()->get_editor_selection()->get_top_selected_node_list();
	return nodes.is_empty() ? nullptr : nodes.front()->get();
}

Ref<Mesh> mesh_of(Entity *in_node) {
	const MeshInstance3D *instance = Object::cast_to<MeshInstance3D>(in_node);
	return instance ? instance->get_mesh() : Ref<Mesh>();
}

Ref<Material> worn_by(Entity *in_node) {
	const MeshInstance3D *instance = Object::cast_to<MeshInstance3D>(in_node);
	if (instance && instance->get_mesh().is_valid() && instance->get_mesh()->get_surface_count() > 0) {
		return instance->get_active_material(0);
	}
	const GeometryInstance3D *geometry = Object::cast_to<GeometryInstance3D>(in_node);
	if (geometry) {
		return geometry->get_material_override();
	}
	const CanvasItem *item = Object::cast_to<CanvasItem>(in_node);
	return item ? item->get_material() : Ref<Material>();
}

Ref<ShaderMaterial> material_of(const Ref<Shader> &in_shader) {
	Ref<ShaderMaterial> made;
	made.instantiate();
	made->set_shader(in_shader);
	return made;
}

void put_on(Entity *in_node, const Ref<Shader> &in_shader) {
	GeometryInstance3D *geometry = Object::cast_to<GeometryInstance3D>(in_node);
	if (!geometry) {
		return;
	}
	EditorUndoRedoManager *undo = EditorUndoRedoManager::get_singleton();
	undo->create_action(TTR("Add a Shader to the Selection"));
	undo->add_do_property(geometry, "material_override", material_of(in_shader));
	undo->add_undo_property(geometry, "material_override", geometry->get_material_override());
	undo->commit_action();
}

} // namespace

void ShaderWorkbench::_build_header() {
	HBoxContainer *head = heap_new(HBoxContainer);
	add_child(head);
	title = heap_new(Label);
	title->set_theme_type_variation("BoardTitle");
	head->add_child(title);
	shown_on = heap_new(Label);
	shown_on->set_theme_type_variation("BoardNote");
	shown_on->set_h_size_flags(SIZE_EXPAND_FILL);
	shown_on->set_clip_text(true);
	head->add_child(shown_on);

	ball = heap_new(Button(TTRC("Show on a ball")));
	ball->set_toggle_mode(true);
	ball->connect(SCENE_NAME(pressed), member_callable(this, &ShaderWorkbench::_refresh));
	head->add_child(ball);
	open = heap_new(Button(TTRC("Open a file")));
	open->connect(SCENE_NAME(pressed), member_callable(this, &ShaderWorkbench::_open_file));
	head->add_child(open);
	back = heap_new(Button(TTRC("Back to the code")));
	back->connect(SCENE_NAME(pressed), member_callable(this, &ShaderWorkbench::_set_choosing).bind(false));
	head->add_child(back);

	EditorMoreButton *more = heap_new(EditorMoreButton);
	more->get_popup()->add_item(TTRC("New from a look"));
	more->get_popup()->connect("id_pressed", member_callable(this, &ShaderWorkbench::_set_choosing).bind(true).unbind(1));
	head->add_child(more);
}

void ShaderWorkbench::_build_gallery() {
	gallery = heap_new(EditorEmptyState("ShaderDock", TTRC("Pick a look to start from"), TTRC("You change it with sliders. The code is there when you want it.")));
	add_child(gallery);
	for (int i = 0; i < ShaderLooks::COUNT; i++) {
		const ShaderLook &look = ShaderLooks::get(i);
		Ref<Shader> sample;
		sample.instantiate();
		sample->set_code(look.code);
		looks[i] = heap_new(ShaderPreviewViewport);
		looks[i]->set_size(Size2i(Size2(LOOK_SIZE, LOOK_SIZE) * EDSCALE));
		looks[i]->show_material(material_of(sample), Ref<Mesh>());
		add_child(looks[i]);

		Button *card = heap_new(Button(look.title));
		card->set_button_icon(looks[i]->get_texture());
		card->set_icon_alignment(HORIZONTAL_ALIGNMENT_CENTER);
		card->set_vertical_icon_alignment(VERTICAL_ALIGNMENT_TOP);
		card->connect(SCENE_NAME(pressed), member_callable(this, &ShaderWorkbench::_use_look).bind(i));
		gallery->add_action(card);
	}
}

void ShaderWorkbench::_build_editing() {
	editing = heap_new(HBoxContainer);
	editing->set_v_size_flags(SIZE_EXPAND_FILL);
	add_child(editing);

	frame = heap_new(SubViewportContainer);
	frame->set_stretch(true);
	frame->set_custom_minimum_size(Size2(PREVIEW_SIZE, PREVIEW_SIZE) * EDSCALE);
	frame->set_v_size_flags(SIZE_SHRINK_BEGIN);
	editing->add_child(frame);
	preview = heap_new(ShaderPreviewViewport);
	frame->add_child(preview);

	settings = heap_new(EditorCard(TTRC("Settings")));
	settings->set_custom_minimum_size(Size2(SETTINGS_WIDTH * EDSCALE, 0));
	editing->add_child(settings);
	ScrollContainer *scroll = heap_new(ScrollContainer);
	scroll->set_horizontal_scroll_mode(ScrollContainer::SCROLL_MODE_DISABLED);
	scroll->set_v_size_flags(SIZE_EXPAND_FILL);
	settings->get_body()->add_child(scroll);
	sliders = heap_new(VBoxContainer);
	sliders->set_h_size_flags(SIZE_EXPAND_FILL);
	scroll->add_child(sliders);

	EditorCard *code = heap_new(EditorCard(TTRC("Code")));
	code->set_h_size_flags(SIZE_EXPAND_FILL);
	editing->add_child(code);
	container->set_v_size_flags(SIZE_EXPAND_FILL);
	code->get_body()->add_child(container);
}

// The code editor says nothing when its tab changes, so the panel looks.
void ShaderWorkbench::_follow() {
	ScriptEditorBase *tab = container->get_current_editor();
	const Ref<Resource> current = tab ? tab->get_edited_resource() : Ref<Resource>();
	if (current == shown) {
		return;
	}
	// The code shares the panel with the preview and the values, so it has a narrow column.
	if (TextEditorBase *text_tab = Object::cast_to<TextEditorBase>(tab)) {
		text_tab->get_code_editor()->fit_narrow_column();
	}
	_show(current);
}

void ShaderWorkbench::_show(const Ref<Resource> &in_resource) {
	const Callable changed = member_callable(this, &ShaderWorkbench::_refresh);
	if (shader.is_valid()) {
		shader->disconnect_changed(changed);
	}
	shown = in_resource;
	shader = in_resource;
	if (shader.is_valid() && shader->is_class("VisualShader")) {
		shader.unref();
	}
	if (shader.is_valid()) {
		shader->connect_changed(changed);
	}
	choosing = false;
	_refresh();
}

void ShaderWorkbench::_refresh_page() {
	const bool picking = shown.is_null() || choosing;
	gallery->set_visible(picking);
	editing->set_visible(!picking);
	open->set_visible(shown.is_null());
	back->set_visible(shown.is_valid() && choosing);
	ball->set_visible(!picking && shader.is_valid());
	frame->set_visible(shader.is_valid());
	settings->set_visible(shader.is_valid());
	title->set_text(picking ? TTR("Shaders") : shown->get_path().get_file().get_basename());
	shown_on->set_text(String());
	if (picking) {
		for (ShaderPreviewViewport *look : looks) {
			look->set_update_mode(SubViewport::UPDATE_ONCE);
		}
	}
}

void ShaderWorkbench::_refresh() {
	_refresh_page();
	if (shader.is_null() || choosing) {
		return;
	}

	Entity *node = selected_node();
	const Ref<ShaderMaterial> worn = worn_by(node);
	const bool used = worn.is_valid() && worn->get_shader() == shader;
	if (used) {
		material = worn;
		shown_on->set_text(vformat(TTR("Shown on %s"), node->get_name()));
	} else {
		scratch->set_shader(shader);
		material = scratch;
		shown_on->set_text(TTR("Preview only. Select a mesh that uses it."));
	}
	preview->show_material(material, ball->is_pressed() ? Ref<Mesh>() : mesh_of(node));
	_rebuild_settings();
}

void ShaderWorkbench::_rebuild_settings() {
	while (sliders->get_child_count() > 0) {
		Entity *old = sliders->get_child(0);
		sliders->remove_child(old);
		old->queue_destroy();
	}

	List<PropertyInfo> properties;
	material->get_property_list(&properties);
	for (const PropertyInfo &info : properties) {
		if (!info.name.begins_with(PARAMETER_PREFIX)) {
			continue;
		}
		EditorProperty *setting = EditorInspector::instantiate_property_editor(material.ptr(), info.type, info.name, info.hint, info.hint_string, info.usage);
		CONTINUE_IF(!setting);
		setting->set_object_and_property(material.ptr(), info.name);
		setting->set_label(setting_name(info.name));
		setting->connect("property_changed", member_callable(this, &ShaderWorkbench::_setting_changed));
		sliders->add_child(setting);
		setting->update_property();
	}

	if (sliders->get_child_count() == 0) {
		Label *none = heap_new(Label(TTRC("Add a uniform to the code to get a slider.")));
		none->set_theme_type_variation("BoardNote");
		none->set_autowrap_mode(TextSystem::AUTOWRAP_WORD_SMART);
		sliders->add_child(none);
	}
}

void ShaderWorkbench::_update_settings() {
	for (int i = 0; i < sliders->get_child_count(); i++) {
		EditorProperty *setting = Object::cast_to<EditorProperty>(sliders->get_child(i));
		if (setting) {
			setting->update_property();
		}
	}
}

void ShaderWorkbench::_setting_changed(const StringName &in_property, const Variant &in_value, const StringName &in_field, bool in_changing) {
	RETURN_IF(material.is_null());
	// Nothing is saved from the scratch material, so it stays out of the undo history.
	if (material == scratch) {
		material->set(in_property, in_value);
		return;
	}
	EditorUndoRedoManager *undo = EditorUndoRedoManager::get_singleton();
	undo->create_action(vformat(TTR("Set %s"), setting_name(in_property)), UndoRedo::MERGE_ENDS);
	undo->add_do_property(material.ptr(), in_property, in_value);
	undo->add_undo_property(material.ptr(), in_property, material->get(in_property));
	undo->commit_action();
}

void ShaderWorkbench::_set_choosing(bool in_choosing) {
	choosing = in_choosing;
	_refresh();
}

void ShaderWorkbench::_open_file() {
	InspectorDock::get_singleton()->open_resource("Shader");
}

void ShaderWorkbench::_use_look(int in_index) {
	const ShaderLook &look = ShaderLooks::get(in_index);
	const String path = ShaderLooks::free_path(look, &FileAccess::exists);
	EditorFileSystem::get_singleton()->make_dir_recursive(path.get_base_dir());
	Ref<Shader> made;
	made.instantiate();
	made->set_code(look.code);
	made->set_path(path);
	if (ResourceSaver::save(made, path, ResourceSaver::FLAG_CHANGE_PATH) != OK) {
		EditorNode::get_singleton()->show_warning(vformat(TTR("Could not save %s."), path));
		return;
	}
	EditorFileSystem::get_singleton()->update_file(path);
	put_on(selected_node(), made);
	container->edit(made);
	// The same file may be up already, which _follow would not see as a change.
	_set_choosing(false);
}

void ShaderWorkbench::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_START: {
			EditorNode::get_singleton()->get_editor_selection()->connect("selection_changed", member_callable(this, &ShaderWorkbench::_refresh));
			EditorUndoRedoManager::get_singleton()->connect("version_changed", member_callable(this, &ShaderWorkbench::_update_settings));
			// Undo changes the version. An edit in the Inspector only changes the history.
			EditorUndoRedoManager::get_singleton()->connect("history_changed", member_callable(this, &ShaderWorkbench::_update_settings));
			_refresh();
		} break;
		case NOTIFICATION_THEME_CHANGED: {
			open->set_button_icon(get_editor_theme_icon(CACHED_NAME("Load")));
		} break;
		case NOTIFICATION_VISIBILITY_CHANGED: {
			set_internal_frame_enabled(is_visible_in_stage());
			if (is_visible_in_stage()) {
				_refresh();
			}
		} break;
		case NOTIFICATION_INTERNAL_FRAME: {
			_follow();
		} break;
	}
}

ShaderWorkbench::ShaderWorkbench(DocumentEditorContainer *in_container) {
	container = in_container;
	scratch.instantiate();
	set_v_size_flags(SIZE_EXPAND_FILL);
	_build_header();
	_build_gallery();
	_build_editing();
}
