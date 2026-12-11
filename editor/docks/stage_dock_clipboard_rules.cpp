/**************************************************************************/
/*  stage_dock_clipboard_rules.cpp                                        */

#include "stage_dock_clipboard_rules.h"

#include "scene/planar/entity_planar.h"
#include "scene/property_utils.h"
#include "scene/resources/prefab.h"
#include "scene/spatial/entity_spatial.h"
#include "scene/ui/control.h"

namespace {

Ref<Resource> clipboard_held_resource(const Variant &in_value) {
	Ref<Resource> held;
	if (in_value.is_ref_counted()) {
		held = in_value;
	}
	return held;
}

bool clipboard_needs_copy(const Ref<Resource> &in_resource, const StageClipboardRules::ResourceRemap &in_remap) {
	return in_resource->is_built_in() && !in_remap.has(in_resource);
}

} //namespace

void StageClipboardRules::remap_changed_resources(Entity *in_entity, ResourceRemap &io_remap) {
	List<PropertyInfo> props;
	in_entity->get_property_list(&props);

	// The default values only get looked up once an entity holds a resource at all.
	Vector<SceneState::PackState> states_stack;
	bool states_ready = false;

	for (const PropertyInfo &info : props) {
		if (!(info.usage & PROPERTY_USAGE_STORAGE)) {
			continue;
		}

		const Variant value = in_entity->get(info.name);
		const Ref<Resource> held = clipboard_held_resource(value);
		if (held.is_null()) {
			continue;
		}

		if (!states_ready) {
			states_stack = PropertyUtils::get_node_states_stack(in_entity);
			states_ready = true;
		}
		bool has_default = false;
		const Variant default_value = PropertyUtils::get_property_default_value(in_entity, info.name, &has_default, &states_stack);
		if (has_default && !PropertyUtils::is_property_value_different(in_entity, value, default_value)) {
			continue;
		}

		if (clipboard_needs_copy(held, io_remap)) {
			remap_resource_graph(held, io_remap);
		}
	}

	for (int i = 0; i < in_entity->get_child_count(); i++) {
		remap_changed_resources(in_entity->get_child(i), io_remap);
	}
}

void StageClipboardRules::remap_resource_graph(const Ref<Resource> &in_resource, ResourceRemap &io_remap) {
	io_remap[in_resource] = in_resource->duplicate();

	List<PropertyInfo> props;
	in_resource->get_property_list(&props);
	for (const PropertyInfo &info : props) {
		if (!(info.usage & PROPERTY_USAGE_STORAGE)) {
			continue;
		}

		const Ref<Resource> held = clipboard_held_resource(in_resource->get(info.name));
		if (held.is_valid() && clipboard_needs_copy(held, io_remap)) {
			remap_resource_graph(held, io_remap);
		}
	}
}

bool StageClipboardRules::would_nest_scene(const Entity *in_scene_root, const List<Entity *> &in_clipboard) {
	if (!in_scene_root || in_scene_root->get_scene_file_path().is_empty()) {
		return false;
	}

	const String path = in_scene_root->get_scene_file_path();
	for (const Entity *entry : in_clipboard) {
		if (entry->get_scene_file_path() == path) {
			return true;
		}
	}
	return false;
}

void StageClipboardRules::carry_transform(const Entity *in_from, Entity *in_to) {
	if (const CanvasItem *from_canvas = Object::cast_to<CanvasItem>(in_from)) {
		const Transform2D transform = from_canvas->get_transform();
		if (Entity2D *to_planar = Object::cast_to<Entity2D>(in_to)) {
			to_planar->set_transform(transform);
		} else if (Control *to_control = Object::cast_to<Control>(in_to)) {
			to_control->set_position(transform.get_origin());
			to_control->set_rotation(transform.get_rotation());
			to_control->set_scale(transform.get_scale());
		}
	} else if (const Entity3D *from_spatial = Object::cast_to<Entity3D>(in_from)) {
		if (Entity3D *to_spatial = Object::cast_to<Entity3D>(in_to)) {
			to_spatial->set_transform(from_spatial->get_transform());
		}
	}
}

void StageClipboardRules::carry_placement(const Entity *in_from, Entity *in_to) {
	const Entity2D *from_planar = Object::cast_to<Entity2D>(in_from);
	Entity2D *to_planar = Object::cast_to<Entity2D>(in_to);
	if (from_planar && to_planar) {
		to_planar->set_position(from_planar->get_position());
		to_planar->set_rotation(from_planar->get_rotation());
		to_planar->set_scale(from_planar->get_scale());
	}

	const Entity3D *from_spatial = Object::cast_to<Entity3D>(in_from);
	Entity3D *to_spatial = Object::cast_to<Entity3D>(in_to);
	if (from_spatial && to_spatial) {
		to_spatial->set_position(from_spatial->get_position());
		to_spatial->set_rotation(from_spatial->get_rotation());
		to_spatial->set_scale(from_spatial->get_scale());
	}
}
