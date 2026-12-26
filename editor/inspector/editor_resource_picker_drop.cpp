/**************************************************************************/
/*  editor_resource_picker_drop.cpp                                       */

#include "core/input/input.h"
#include "core/io/resource_loader.h"
#include "editor/editor_node.h"
#include "editor/inspector/editor_resource_picker.h"
#include "editor/script/script_editor_plugin.h"
#include "scene/resources/image_texture.h"
#include "scene/resources/spatial/sky_material.h"

template <typename T>
static Ref<T> _picker_reuse_or_make(const Ref<Resource> &p_current) {
	Ref<T> wrapper = p_current;
	if (wrapper.is_null()) {
		wrapper.instantiate();
	}
	return wrapper;
}

// A dropped texture, shader or image goes inside the kind of resource the property holds.
// An existing wrapper is kept and only its content replaced. Returns null if nothing wraps it.
static Ref<Resource> _picker_wrap_resource(const StringName &p_type, const Ref<Resource> &p_dropped, const Ref<Resource> &p_current) {
	const Ref<Texture2D> texture = p_dropped;
	if (texture.is_valid() && p_type == CACHED_NAME("BaseMaterial3D")) {
		Ref<StandardMaterial3D> material = _picker_reuse_or_make<StandardMaterial3D>(p_current);
		material->set_texture(StandardMaterial3D::TextureParam::TEXTURE_ALBEDO, texture);
		return material;
	}
	if (texture.is_valid() && p_type == CACHED_NAME("PanoramaSkyMaterial")) {
		Ref<PanoramaSkyMaterial> sky = _picker_reuse_or_make<PanoramaSkyMaterial>(p_current);
		sky->set_panorama(texture);
		return sky;
	}
	const Ref<Shader> shader = p_dropped;
	if (shader.is_valid() && p_type == CACHED_NAME("ShaderMaterial")) {
		Ref<ShaderMaterial> material = _picker_reuse_or_make<ShaderMaterial>(p_current);
		material->set_shader(shader);
		return material;
	}
	const Ref<Image> image = p_dropped;
	if (image.is_valid() && p_type == CACHED_NAME("ImageTexture")) {
		Ref<ImageTexture> wrapped = _picker_reuse_or_make<ImageTexture>(p_current);
		wrapped->set_image(image);
		return wrapped;
	}
	return Ref<Resource>();
}

// What a drag from the script list, the shader list, an inspector or the file system carries.
Ref<Resource> EditorResourcePicker::_get_dropped_resource(const Variant &p_data) const {
	const Dictionary drag_data = p_data;
	const String kind = drag_data.get("type", "");

	if (kind == "resource") {
		return drag_data["resource"];
	}
	if (kind == "script_list_element") {
		ScriptEditorBase *editor = Object::cast_to<ScriptEditorBase>(drag_data["script_list_element"]);
		return editor ? editor->get_edited_resource() : Ref<Resource>();
	}
	if (kind == "shader_list_element") {
		return ResourceCache::get_ref(drag_data["file_path"]);
	}
	if (kind == "files") {
		const Vector<String> files = drag_data["files"];
		if (files.size() == 1 && ResourceLoader::exists(files[0])) {
			// The type of a file is only certain once it is loaded.
			return ResourceLoader::load(files[0]);
		}
	}
	return Ref<Resource>();
}

bool EditorResourcePicker::_is_drop_valid(const Dictionary &p_data) const {
	// A picker never accepts its own value back.
	const ObjectID source_picker = p_data.get("source_picker", ObjectID());
	if (source_picker == get_instance_id()) {
		return false;
	}
	if (base_type.is_empty()) {
		return true;
	}
	const Ref<Resource> dropped = _get_dropped_resource(p_data);
	if (dropped.is_null()) {
		return false;
	}

	_ensure_allowed_types();
	if (_is_type_valid(_get_resource_type(dropped), allowed_types_with_convert)) {
		return true;
	}
	return dropped->get_script() && _is_type_valid(_get_custom_type_name(dropped), allowed_types_with_convert);
}

Variant EditorResourcePicker::get_drag_data_fw(const Point2 &p_point, Control *p_from) {
	if (edited_resource.is_null()) {
		return Variant();
	}
	Dictionary drag_data = EditorNode::get_singleton()->drag_resource(edited_resource, p_from);
	drag_data["source_picker"] = get_instance_id();
	return drag_data;
}

bool EditorResourcePicker::can_drop_data_fw(const Point2 &p_point, const Variant &p_data, Control *p_from) const {
	return editable && _is_drop_valid(p_data);
}

void EditorResourcePicker::drop_data_fw(const Point2 &p_point, const Variant &p_data, Control *p_from) {
	Ref<Resource> dropped = _get_dropped_resource(p_data);
	if (dropped.is_null()) {
		return;
	}

	_ensure_allowed_types();
	// Only types from the extended list need wrapping.
	if (!_is_type_valid(_get_resource_type(dropped), allowed_types_without_convert)) {
		for (const StringName &type : allowed_types_without_convert) {
			const Ref<Resource> wrapped = _picker_wrap_resource(type, dropped, edited_resource);
			if (wrapped.is_valid()) {
				dropped = wrapped;
				break;
			}
		}
	}
	edited_resource = dropped;

	// Holding the command key drops a private copy. Making one reports the change itself.
	if (Input::get_singleton()->is_key_pressed(Key::CMD_OR_CTRL)) {
		_edit_menu_cbk(OBJ_MENU_MAKE_UNIQUE);
	} else {
		_resource_changed();
	}
}
