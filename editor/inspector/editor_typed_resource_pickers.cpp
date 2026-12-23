/**************************************************************************/
/*  editor_typed_resource_pickers.cpp                                     */

// The pickers for scripts and shaders. Each adds "new" entries to the menu.

#include "core/object/class_registry.h"
#include "editor/docks/stage_dock.h"
#include "editor/editor_node.h"
#include "editor/inspector/editor_resource_picker.h"
#include "scene/ui/popup_menu.h"

void EditorScriptPicker::set_create_options(Object *p_menu) {
	PopupMenu *menu = Object::cast_to<PopupMenu>(p_menu);
	if (!menu) {
		return;
	}

	// An entity whose script defines its custom type cannot be given another one.
	const bool fixed_script = script_owner && script_owner->has_meta(SCENE_NAME(_custom_type_script));
	if (!fixed_script) {
		menu->add_icon_item(get_editor_theme_icon(CACHED_NAME("ScriptCreate")), TTR("New Script..."), OBJ_MENU_NEW_SCRIPT);
	}

	const Ref<Script> current = script_owner ? Ref<Script>(script_owner->get_script()) : Ref<Script>();
	if (current.is_valid()) {
		menu->add_icon_item(get_editor_theme_icon(CACHED_NAME("ScriptExtend")), TTR("Extend Script..."), OBJ_MENU_EXTEND_SCRIPT);
	}
	menu->add_separator();
}

bool EditorScriptPicker::handle_menu_selected(int p_id) {
	if (p_id != OBJ_MENU_NEW_SCRIPT && p_id != OBJ_MENU_EXTEND_SCRIPT) {
		return false;
	}
	if (script_owner) {
		StageDock::get_singleton()->open_script_dialog(script_owner, p_id == OBJ_MENU_EXTEND_SCRIPT);
	}
	return true;
}

void EditorScriptPicker::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_script_owner", "owner_node"), &EditorScriptPicker::set_script_owner);
	ClassRegistry::bind_method(D_METHOD("get_script_owner"), &EditorScriptPicker::get_script_owner);

	const PropertyInfo owner_property(Variant::OBJECT, "script_owner", PROPERTY_HINT_RESOURCE_TYPE, Entity::get_static_class_name(), PROPERTY_USAGE_NONE);
	ADD_PROPERTY(owner_property, "set_script_owner", "get_script_owner");
}

void EditorShaderPicker::set_create_options(Object *p_menu) {
	PopupMenu *menu = Object::cast_to<PopupMenu>(p_menu);
	if (!menu) {
		return;
	}

	menu->add_icon_item(get_editor_theme_icon(CACHED_NAME("Shader")), TTR("New Shader..."), OBJ_MENU_NEW_SHADER);
	menu->add_separator();
}

bool EditorShaderPicker::handle_menu_selected(int p_id) {
	const Ref<ShaderMaterial> shader_material(get_edited_material());
	if (p_id != OBJ_MENU_NEW_SHADER || shader_material.is_null()) {
		return false;
	}
	StageDock::get_singleton()->open_shader_dialog(shader_material, preferred_mode);
	return true;
}
