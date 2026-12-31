/**************************************************************************/
/*  shader_globals_editor.cpp                                             */

#include "shader_globals_editor.h"

#include "core/config/project_settings.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/inspector/editor_inspector.h"
#include "scene/resources/world_clouds.h"
#include "scene/resources/world_weather.h"
#include "scene/resources/world_wind.h"
#include "scene/ui/label.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/margin_container.h"
#include "systems/rendering/rendering_system.h"
#include "systems/rendering/shader_language.h"

static const char *global_var_type_names[RenderingSystemEnums::GLOBAL_VAR_TYPE_MAX] = {
	"bool",
	"bvec2",
	"bvec3",
	"bvec4",
	"int",
	"ivec2",
	"ivec3",
	"ivec4",
	"rect2i",
	"uint",
	"uvec2",
	"uvec3",
	"uvec4",
	"float",
	"vec2",
	"vec3",
	"vec4",
	"color",
	"rect2",
	"mat2",
	"mat3",
	"mat4",
	"transform_2d",
	"transform",
	"sampler2D",
	"sampler2DArray",
	"sampler3D",
	"samplerCube",
	"samplerExternalOES",
};

class ShaderGlobalsEditorInterface : public Object {
	ORBLIT_CLASS(ShaderGlobalsEditorInterface, Object)

	void _set_var(const StringName &in_name_arg, const Variant &in_value, const Variant &in_prev_value) {
		EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();

		undo_redo->create_action(TTR("Set Shader Global Variable"));
		undo_redo->add_do_method(RS::get_singleton(), "global_shader_parameter_set", in_name_arg, in_value);
		undo_redo->add_undo_method(RS::get_singleton(), "global_shader_parameter_set", in_name_arg, in_prev_value);
		RenderingSystemEnums::GlobalShaderParameterType type = RS::get_singleton()->global_shader_parameter_get_type(in_name_arg);
		Dictionary gv;
		gv["type"] = global_var_type_names[type];
		if (type >= RenderingSystemEnums::GLOBAL_VAR_TYPE_SAMPLER2D) {
			Ref<Resource> res = in_value;
			if (res.is_valid()) {
				gv["value"] = res->get_path();
			} else {
				gv["value"] = "";
			}
		} else {
			gv["value"] = in_value;
		}

		String path = "shader_globals/" + String(in_name_arg);
		undo_redo->add_do_property(ProjectSettings::get_singleton(), path, gv);
		undo_redo->add_undo_property(ProjectSettings::get_singleton(), path, GET_PROJECT_SETTING(path));
		undo_redo->add_do_method(this, "_var_changed");
		undo_redo->add_undo_method(this, "_var_changed");
		block_update = true;
		undo_redo->commit_action();
		block_update = false;
	}

	void _var_changed() {
		emit_signal(CACHED_NAME("var_changed"));
	}

protected:
	static void register_members() {
		ClassRegistry::bind_method("_var_changed", &ShaderGlobalsEditorInterface::_var_changed);
		ADD_SIGNAL(MethodInfo("var_changed"));
	}

	bool _set(const StringName &in_name_arg, const Variant &in_value) {
		Variant existing = RS::get_singleton()->global_shader_parameter_get(in_name_arg);

		if (existing.get_type() == Variant::NIL) {
			return false;
		}

		member_callable(this, &ShaderGlobalsEditorInterface::_set_var).call_deferred(in_name_arg, in_value, existing);

		return true;
	}

	bool _get(const StringName &in_name_arg, Variant &out_ret) const {
		out_ret = RS::get_singleton()->global_shader_parameter_get(in_name_arg);
		return out_ret.get_type() != Variant::NIL;
	}
	void _get_property_list(List<PropertyInfo> *in_list_arg) const {
		Vector<StringName> variables;
		variables = RS::get_singleton()->global_shader_parameter_get_list();
		for (int i = 0; i < variables.size(); i++) {
			if (WorldWind::is_shader_value(variables[i]) || WorldWeather::is_engine_value(variables[i]) || WorldClouds::is_engine_value(variables[i])) {
				continue;
			}
			PropertyInfo pinfo;
			pinfo.name = variables[i];

			switch (RS::get_singleton()->global_shader_parameter_get_type(variables[i])) {
				case RenderingSystemEnums::GLOBAL_VAR_TYPE_BOOL: {
					pinfo.type = Variant::BOOL;
				} break;
				case RenderingSystemEnums::GLOBAL_VAR_TYPE_BVEC2: {
					pinfo.type = Variant::INT;
					pinfo.hint = PROPERTY_HINT_FLAGS;
					pinfo.hint_string = "x,y";
				} break;
				case RenderingSystemEnums::GLOBAL_VAR_TYPE_BVEC3: {
					pinfo.type = Variant::INT;
					pinfo.hint = PROPERTY_HINT_FLAGS;
					pinfo.hint_string = "x,y,z";
				} break;
				case RenderingSystemEnums::GLOBAL_VAR_TYPE_BVEC4: {
					pinfo.type = Variant::INT;
					pinfo.hint = PROPERTY_HINT_FLAGS;
					pinfo.hint_string = "x,y,z,w";
				} break;
				case RenderingSystemEnums::GLOBAL_VAR_TYPE_INT: {
					pinfo.type = Variant::INT;
				} break;
				case RenderingSystemEnums::GLOBAL_VAR_TYPE_IVEC2: {
					pinfo.type = Variant::VECTOR2I;
				} break;
				case RenderingSystemEnums::GLOBAL_VAR_TYPE_IVEC3: {
					pinfo.type = Variant::VECTOR3I;
				} break;
				case RenderingSystemEnums::GLOBAL_VAR_TYPE_IVEC4: {
					pinfo.type = Variant::VECTOR4I;
				} break;
				case RenderingSystemEnums::GLOBAL_VAR_TYPE_RECT2I: {
					pinfo.type = Variant::RECT2I;
				} break;
				case RenderingSystemEnums::GLOBAL_VAR_TYPE_UINT: {
					pinfo.type = Variant::INT;
				} break;
				case RenderingSystemEnums::GLOBAL_VAR_TYPE_UVEC2: {
					pinfo.type = Variant::VECTOR2I;
				} break;
				case RenderingSystemEnums::GLOBAL_VAR_TYPE_UVEC3: {
					pinfo.type = Variant::VECTOR3I;
				} break;
				case RenderingSystemEnums::GLOBAL_VAR_TYPE_UVEC4: {
					pinfo.type = Variant::VECTOR4I;
				} break;
				case RenderingSystemEnums::GLOBAL_VAR_TYPE_FLOAT: {
					pinfo.type = Variant::FLOAT;
				} break;
				case RenderingSystemEnums::GLOBAL_VAR_TYPE_VEC2: {
					pinfo.type = Variant::VECTOR2;
				} break;
				case RenderingSystemEnums::GLOBAL_VAR_TYPE_VEC3: {
					pinfo.type = Variant::VECTOR3;
				} break;
				case RenderingSystemEnums::GLOBAL_VAR_TYPE_VEC4: {
					pinfo.type = Variant::VECTOR4;
				} break;
				case RenderingSystemEnums::GLOBAL_VAR_TYPE_RECT2: {
					pinfo.type = Variant::RECT2;
				} break;
				case RenderingSystemEnums::GLOBAL_VAR_TYPE_COLOR: {
					pinfo.type = Variant::COLOR;
				} break;
				case RenderingSystemEnums::GLOBAL_VAR_TYPE_MAT2: {
					pinfo.type = Variant::PACKED_FLOAT32_ARRAY;
				} break;
				case RenderingSystemEnums::GLOBAL_VAR_TYPE_MAT3: {
					pinfo.type = Variant::BASIS;
				} break;
				case RenderingSystemEnums::GLOBAL_VAR_TYPE_TRANSFORM_2D: {
					pinfo.type = Variant::TRANSFORM2D;
				} break;
				case RenderingSystemEnums::GLOBAL_VAR_TYPE_TRANSFORM: {
					pinfo.type = Variant::TRANSFORM3D;
				} break;
				case RenderingSystemEnums::GLOBAL_VAR_TYPE_MAT4: {
					pinfo.type = Variant::PROJECTION;
				} break;
				case RenderingSystemEnums::GLOBAL_VAR_TYPE_SAMPLER2D: {
					pinfo.type = Variant::OBJECT;
					pinfo.hint = PROPERTY_HINT_RESOURCE_TYPE;
					pinfo.hint_string = "Texture2D";
				} break;
				case RenderingSystemEnums::GLOBAL_VAR_TYPE_SAMPLER2DARRAY: {
					pinfo.type = Variant::OBJECT;
					pinfo.hint = PROPERTY_HINT_RESOURCE_TYPE;
					pinfo.hint_string = "Texture2DArray,CompressedTexture2DArray";
				} break;
				case RenderingSystemEnums::GLOBAL_VAR_TYPE_SAMPLER3D: {
					pinfo.type = Variant::OBJECT;
					pinfo.hint = PROPERTY_HINT_RESOURCE_TYPE;
					pinfo.hint_string = "Texture3D";
				} break;
				case RenderingSystemEnums::GLOBAL_VAR_TYPE_SAMPLERCUBE: {
					pinfo.type = Variant::OBJECT;
					pinfo.hint = PROPERTY_HINT_RESOURCE_TYPE;
					pinfo.hint_string = "Cubemap,CompressedCubemap";
				} break;
				case RenderingSystemEnums::GLOBAL_VAR_TYPE_SAMPLEREXT: {
					pinfo.type = Variant::OBJECT;
					pinfo.hint = PROPERTY_HINT_RESOURCE_TYPE;
					pinfo.hint_string = "ExternalTexture";
				} break;
				default: {
				} break;
			}

			in_list_arg->push_back(pinfo);
		}
	}

public:
	bool block_update = false;

	ShaderGlobalsEditorInterface() {
	}
};

static Variant create_var(RenderingSystemEnums::GlobalShaderParameterType in_type_arg) {
	switch (in_type_arg) {
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_BOOL: {
			return false;
		}
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_BVEC2: {
			return 0; //bits
		}
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_BVEC3: {
			return 0; //bits
		}
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_BVEC4: {
			return 0; //bits
		}
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_INT: {
			return 0; //bits
		}
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_IVEC2: {
			return Vector2i();
		}
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_IVEC3: {
			return Vector3i();
		}
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_IVEC4: {
			return Vector4i();
		}
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_RECT2I: {
			return Rect2i();
		}
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_UINT: {
			return 0;
		}
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_UVEC2: {
			return Vector2i();
		}
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_UVEC3: {
			return Vector3i();
		}
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_UVEC4: {
			return Vector4i();
		}
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_FLOAT: {
			return 0.0;
		}
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_VEC2: {
			return Vector2();
		}
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_VEC3: {
			return Vector3();
		}
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_VEC4: {
			return Vector4();
		}
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_RECT2: {
			return Rect2();
		}
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_COLOR: {
			return Color();
		}
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_MAT2: {
			Vector<float> xform;
			xform.resize(4);
			xform.write[0] = 1;
			xform.write[1] = 0;
			xform.write[2] = 0;
			xform.write[3] = 1;
			return xform;
		}
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_MAT3: {
			return Basis();
		}
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_TRANSFORM_2D: {
			return Transform2D();
		}
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_TRANSFORM: {
			return Transform3D();
		}
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_MAT4: {
			return Projection();
		}
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_SAMPLER2D: {
			return "";
		}
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_SAMPLER2DARRAY: {
			return "";
		}
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_SAMPLER3D: {
			return "";
		}
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_SAMPLERCUBE: {
			return "";
		}
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_SAMPLEREXT: {
			return "";
		}
		default: {
			return Variant();
		}
	}
}

String ShaderGlobalsEditor::_check_new_variable_name(const String &in_variable_name) {
	if (in_variable_name.is_empty()) {
		return TTRC("Name cannot be empty.");
	}

	if (!in_variable_name.is_valid_ascii_identifier()) {
		return TTRC("Name must be a valid identifier.");
	}

	return "";
}

LineEdit *ShaderGlobalsEditor::get_name_box() const {
	return variable_name;
}

void ShaderGlobalsEditor::_variable_name_text_changed(const String &in_variable_name) {
	const String &warning = _check_new_variable_name(in_variable_name.strip_edges());
	variable_add->set_tooltip_text(warning);
	variable_add->set_disabled(!warning.is_empty());
}

void ShaderGlobalsEditor::_variable_added() {
	String var = variable_name->get_text().strip_edges();

	if (RenderingSystem::get_singleton()->global_shader_parameter_get(var).get_type() != Variant::NIL) {
		EditorNode::get_singleton()->show_warning(vformat(TTR("Global shader parameter '%s' already exists."), var));
		return;
	}

	List<String> keywords;
	ShaderLanguage::get_keyword_list(&keywords);

	if (keywords.find(var) != nullptr || var == "script") {
		EditorNode::get_singleton()->show_warning(vformat(TTR("Name '%s' is a reserved shader language keyword."), var));
		return;
	}

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();

	Variant value = create_var(RenderingSystemEnums::GlobalShaderParameterType(variable_type->get_selected()));

	undo_redo->create_action(TTR("Add Shader Global Parameter"));
	undo_redo->add_do_method(RS::get_singleton(), "global_shader_parameter_add", var, RenderingSystemEnums::GlobalShaderParameterType(variable_type->get_selected()), value);
	undo_redo->add_undo_method(RS::get_singleton(), "global_shader_parameter_remove", var);
	Dictionary gv;
	gv["type"] = global_var_type_names[variable_type->get_selected()];
	gv["value"] = value;

	undo_redo->add_do_property(ProjectSettings::get_singleton(), "shader_globals/" + var, gv);
	undo_redo->add_undo_property(ProjectSettings::get_singleton(), "shader_globals/" + var, Variant());
	undo_redo->add_do_method(this, "_changed");
	undo_redo->add_undo_method(this, "_changed");
	undo_redo->commit_action();

	variable_name->clear();
}

void ShaderGlobalsEditor::_variable_deleted(const String &in_variable) {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();

	undo_redo->create_action(TTR("Add Shader Global Parameter"));
	undo_redo->add_do_method(RS::get_singleton(), "global_shader_parameter_remove", in_variable);
	undo_redo->add_undo_method(RS::get_singleton(), "global_shader_parameter_add", in_variable, RS::get_singleton()->global_shader_parameter_get_type(in_variable), RS::get_singleton()->global_shader_parameter_get(in_variable));

	undo_redo->add_do_property(ProjectSettings::get_singleton(), "shader_globals/" + in_variable, Variant());
	undo_redo->add_undo_property(ProjectSettings::get_singleton(), "shader_globals/" + in_variable, GET_PROJECT_SETTING("shader_globals/" + in_variable));
	undo_redo->add_do_method(this, "_changed");
	undo_redo->add_undo_method(this, "_changed");
	undo_redo->commit_action();
}

void ShaderGlobalsEditor::_changed() {
	emit_signal(CACHED_NAME("globals_changed"));
	if (!interface->block_update) {
		interface->notify_property_list_changed();
	}
}

void ShaderGlobalsEditor::register_members() {
	ClassRegistry::bind_method("_changed", &ShaderGlobalsEditor::_changed);
	ADD_SIGNAL(MethodInfo("globals_changed"));
}

void ShaderGlobalsEditor::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_VISIBILITY_CHANGED: {
			if (is_visible_in_stage()) {
				inspector->edit(interface);
			}
		} break;

		case NOTIFICATION_THEME_CHANGED: {
			variable_add->set_button_icon(get_editor_theme_icon(CACHED_NAME("Add")));
		} break;

		case NOTIFICATION_PREDELETE: {
			inspector->edit(nullptr);
		} break;
	}
}

ShaderGlobalsEditor::ShaderGlobalsEditor() {
	ProjectSettings::get_singleton()->add_hidden_prefix("shader_globals/");

	HBoxContainer *add_menu_hb = heap_new(HBoxContainer);
	add_child(add_menu_hb);

	add_menu_hb->add_child(heap_new(Label(TTRC("Name:"))));
	variable_name = heap_new(LineEdit);
	variable_name->set_h_size_flags(SIZE_EXPAND_FILL);
	variable_name->set_clear_button_enabled(true);
	variable_name->connect(SCENE_NAME(text_changed), member_callable(this, &ShaderGlobalsEditor::_variable_name_text_changed));
	variable_name->connect(SCENE_NAME(text_submitted), member_callable(this, &ShaderGlobalsEditor::_variable_added).unbind(1));

	add_menu_hb->add_child(variable_name);

	add_menu_hb->add_child(heap_new(Label(TTRC("Type:"))));
	variable_type = heap_new(OptionButton);
	variable_type->set_h_size_flags(SIZE_EXPAND_FILL);
	add_menu_hb->add_child(variable_type);

	for (int i = 0; i < RenderingSystemEnums::GLOBAL_VAR_TYPE_MAX; i++) {
		variable_type->add_item(global_var_type_names[i]);
	}

	variable_add = heap_new(Button(TTRC("Add")));
	variable_add->set_disabled(true);
	add_menu_hb->add_child(variable_add);
	variable_add->connect(SCENE_NAME(pressed), member_callable(this, &ShaderGlobalsEditor::_variable_added));

	MarginContainer *mc = heap_new(MarginContainer);
	mc->set_theme_type_variation("NoBorderBottomWideWindow");
	mc->set_v_size_flags(SIZE_EXPAND_FILL);
	add_child(mc);

	inspector = heap_new(EditorInspector);
	inspector->set_use_wide_editors(true);
	inspector->set_property_name_style(EditorPropertyNameProcessor::STYLE_RAW);
	inspector->set_use_deletable_properties(true);
	inspector->set_scroll_hint_mode(ScrollContainer::SCROLL_HINT_MODE_TOP_AND_LEFT);
	mc->add_child(inspector);
	inspector->connect("property_deleted", member_callable(this, &ShaderGlobalsEditor::_variable_deleted), CONNECT_DEFERRED);

	interface = heap_new(ShaderGlobalsEditorInterface);
	interface->connect("var_changed", member_callable(this, &ShaderGlobalsEditor::_changed));
}

ShaderGlobalsEditor::~ShaderGlobalsEditor() {
	heap_delete(interface);
}
