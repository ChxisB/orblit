/**************************************************************************/
/*  gltf_object_model.h                                                   */

#pragma once

#include "gltf_state.h"
#include "structures/gltf_object_model_property.h"

#include "core/string/entity_path.h"
#include "core/variant/typed_array.h"

class Entity;
class Material;

// Maps between glTF Object Model JSON pointers, such as `/nodes/0/scale`, and
// paths to engine properties. Both directions serve animation tracks.
class GLTFObjectModel final {
public:
	[[nodiscard]] static Ref<GLTFObjectModelProperty> import_property(const Ref<GLTFState> &in_state, const String &in_json_pointer);
	[[nodiscard]] static Ref<GLTFObjectModelProperty> export_property(const Ref<GLTFState> &in_state, const EntityPath &in_node_path, const Entity *in_node, GLTFNodeIndex in_node_index);

private:
	struct Import {
		Ref<GLTFState> state;
		String json_pointer;
		PackedStringArray split;
		// The path to the object a pointer names, for extensions to build on.
		TypedArray<EntityPath> partial_paths;
		Ref<GLTFObjectModelProperty> result;
	};

	struct Export {
		Ref<GLTFState> state;
		GLTFNodeIndex node_index = -1;
		const Object *target = nullptr;
		String property;
		Ref<GLTFObjectModelProperty> result;
		Vector<PackedStringArray> pointers;
	};

	// The `_try_` methods return false when the pointer names no usable value,
	// and then no extension is asked about it.
	static bool _try_map(Import &io_import);
	static bool _try_map_node(Import &io_import);
	static bool _try_map_camera(Import &io_import);
	static bool _try_map_material(Import &io_import);
	static bool _try_map_texture_transform(Import &io_import, const Ref<Material> &in_material, const EntityPath &in_material_path);
	static bool _try_map_light(Import &io_import);
	static void _map_mesh(Import &io_import);
	static void _map_through_extensions(Import &io_import);
	static EntityPath _find_material_path(const Ref<GLTFState> &in_state, const Ref<Material> &in_material);

	static bool _try_write_material(Export &io_export);
	static bool _try_write_texture_transform(Export &io_export, int in_material_index, const char *in_channel, bool in_uv2);
	static void _write_node(Export &io_export);
};
