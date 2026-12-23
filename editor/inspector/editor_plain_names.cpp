/**************************************************************************/
/*  editor_plain_names.cpp                                                */

#include "editor_plain_names.h"

#include "core/containers/hash_map.h"

namespace {

// A setting with no row goes by its engine name. A row is only for a name that
// does not say what the setting does.
const EditorPlainNames::PropertyRow PROPERTY_ROWS[] = {
	// What shows.
	{ "VisualInstance3D", "layers", "Visibility Layers", "Cameras and lights choose which layers they use." },
	{ "ImporterMeshInstance3D", "layer_mask", "Visibility Layers", "Cameras and lights choose which layers they use." },
	{ "CanvasItem", "visibility_layer", "Visibility Layers", "Viewports choose which layers they draw." },
	{ "Camera3D", "cull_mask", "Sees", "The camera only shows things on these layers." },
	{ "Viewport", "canvas_cull_mask", "Draws", "The viewport only draws 2D things on these layers." },

	// What light and effects reach.
	{ "CanvasItem", "light_mask", "Lit By", "2D lights choose which of these they light." },
	{ "Light3D", "light_cull_mask", "Lights Up", "Only things on these layers get lit." },
	{ "Light3D", "shadow_caster_mask", "Shadows From", "Only things on these layers cast its shadows." },
	{ "Light2D", "range_item_cull_mask", "Lights Up", "Only things on these layers get lit." },
	{ "Light2D", "shadow_item_cull_mask", "Shadows From", "Only things on these layers cast its shadows." },
	{ "LightOccluder2D", "occluder_light_mask", "Is On", "Lights that take shadows from these layers use it." },
	{ "Decal", "cull_mask", "Projects Onto", "It only shows on things on these layers." },
	{ "ReflectionProbe", "cull_mask", "Captures", "Only things on these layers appear in reflections." },
	{ "ReflectionProbe", "reflection_mask", "Reflects On", "Only things on these layers get its reflections." },
	{ "GPUParticlesAttractor3D", "cull_mask", "Pulls", "It only pulls particles on these layers." },
	{ "GPUParticlesCollision3D", "cull_mask", "Stops", "It only stops particles on these layers." },
	{ "GPUParticlesCollisionHeightField3D", "heightfield_mask", "Built From", "Only meshes on these layers shape it." },
	{ "GPUParticlesCollisionSDF3D", "bake_mask", "Built From", "Only meshes on these layers shape it." },
	{ "OccluderInstance3D", "bake_mask", "Built From", "Only meshes on these layers shape it." },

	// What touches what.
	{ "CollisionObject2D", "collision_layer", "Is On", "Other things look for it on these layers." },
	{ "CollisionObject2D", "collision_mask", "Collides With", "It looks for things on these layers." },
	{ "CollisionObject3D", "collision_layer", "Is On", "Other things look for it on these layers." },
	{ "CollisionObject3D", "collision_mask", "Collides With", "It looks for things on these layers." },
	{ "CSGShape3D", "collision_layer", "Is On", "Other things look for it on these layers." },
	{ "CSGShape3D", "collision_mask", "Collides With", "It looks for things on these layers." },
	{ "GridMap", "collision_layer", "Is On", "Other things look for it on these layers." },
	{ "GridMap", "collision_mask", "Collides With", "It looks for things on these layers." },
	{ "Ground3D", "collision_layer", "Is On", "Other things look for it on these layers." },
	{ "Ground3D", "collision_mask", "Collides With", "It looks for things on these layers." },
	{ "SoftBody3D", "collision_layer", "Is On", "Other things look for it on these layers." },
	{ "SoftBody3D", "collision_mask", "Collides With", "It looks for things on these layers." },
	{ "CharacterBody2D", "platform_floor_layers", "Rides Floors On", "A moving floor on these layers carries it along." },
	{ "CharacterBody2D", "platform_wall_layers", "Rides Walls On", "A moving wall on these layers carries it along." },
	{ "CharacterBody3D", "platform_floor_layers", "Rides Floors On", "A moving floor on these layers carries it along." },
	{ "CharacterBody3D", "platform_wall_layers", "Rides Walls On", "A moving wall on these layers carries it along." },

	// What looks for what.
	{ "RayCast2D", "collision_mask", "Hits", "The ray only hits things on these layers." },
	{ "RayCast3D", "collision_mask", "Hits", "The ray only hits things on these layers." },
	{ "ShapeCast2D", "collision_mask", "Hits", "The sweep only hits things on these layers." },
	{ "ShapeCast3D", "collision_mask", "Hits", "The sweep only hits things on these layers." },
	{ "PhysicsPointQueryParameters2D", "collision_mask", "Looks For", "It only finds things on these layers." },
	{ "PhysicsPointQueryParameters3D", "collision_mask", "Looks For", "It only finds things on these layers." },
	{ "PhysicsRayQueryParameters2D", "collision_mask", "Looks For", "It only finds things on these layers." },
	{ "PhysicsRayQueryParameters3D", "collision_mask", "Looks For", "It only finds things on these layers." },
	{ "PhysicsShapeQueryParameters2D", "collision_mask", "Looks For", "It only finds things on these layers." },
	{ "PhysicsShapeQueryParameters3D", "collision_mask", "Looks For", "It only finds things on these layers." },
	{ "Interactor3D", "collision_mask", "Looks For", "It only finds things on these layers." },
	{ "SpringArm3D", "collision_mask", "Stops At", "The arm shortens to stay in front of these layers." },
	{ "CameraBoom3D", "collision_mask", "Stops At", "The boom shortens to stay in front of these layers." },
	{ "NavigationMesh", "geometry_collision_mask", "Built From", "Only solid bodies on these layers shape it." },
	{ "NavigationPolygon", "parsed_collision_mask", "Built From", "Only solid bodies on these layers shape it." },
	{ "AudioStreamPlayer2D", "area_mask", "Sound Zones", "Areas on these layers can change how it sounds." },
	{ "AudioStreamPlayer3D", "area_mask", "Sound Zones", "Areas on these layers can change how it sounds." },

	// Where things walk.
	{ "NavigationRegion2D", "navigation_layers", "Is On", "Agents that walk on these layers can use it." },
	{ "NavigationRegion3D", "navigation_layers", "Is On", "Agents that walk on these layers can use it." },
	{ "NavigationLink2D", "navigation_layers", "Is On", "Agents that walk on these layers can use it." },
	{ "NavigationLink3D", "navigation_layers", "Is On", "Agents that walk on these layers can use it." },
	{ "NavigationAgent2D", "navigation_layers", "Walks On", "Paths only use areas on these layers." },
	{ "NavigationAgent3D", "navigation_layers", "Walks On", "Paths only use areas on these layers." },
	{ "NavigationPathQueryParameters2D", "navigation_layers", "Walks On", "Paths only use areas on these layers." },
	{ "NavigationPathQueryParameters3D", "navigation_layers", "Walks On", "Paths only use areas on these layers." },
	{ "NavigationAgent2D", "avoidance_layers", "Is On", "Agents that avoid these layers steer round it." },
	{ "NavigationAgent3D", "avoidance_layers", "Is On", "Agents that avoid these layers steer round it." },
	{ "NavigationObstacle2D", "avoidance_layers", "Is On", "Agents that avoid these layers steer round it." },
	{ "NavigationObstacle3D", "avoidance_layers", "Is On", "Agents that avoid these layers steer round it." },
	{ "NavigationAgent2D", "avoidance_mask", "Avoids", "It steers round things on these layers." },
	{ "NavigationAgent3D", "avoidance_mask", "Avoids", "It steers round things on these layers." },
};

const HashMap<String, const EditorPlainNames::PropertyRow *> &_get_properties() {
	static const HashMap<String, const EditorPlainNames::PropertyRow *> properties = []() {
		HashMap<String, const EditorPlainNames::PropertyRow *> built;
		for (const EditorPlainNames::PropertyRow &row : PROPERTY_ROWS) {
			built.insert(String(row.class_name) + "." + row.property, &row);
		}
		return built;
	}();
	return properties;
}

const EditorPlainNames::PropertyRow *_find_property(const StringName &in_class, const String &in_property) {
	const EditorPlainNames::PropertyRow *const *row = _get_properties().getptr(String(in_class) + "." + in_property);
	return row == nullptr ? nullptr : *row;
}

} // namespace

String EditorPlainNames::get_property_name(const StringName &in_class, const String &in_property) {
	const PropertyRow *row = _find_property(in_class, in_property);
	return row == nullptr ? String() : String::utf8(row->name);
}

String EditorPlainNames::get_property_note(const StringName &in_class, const String &in_property) {
	const PropertyRow *row = _find_property(in_class, in_property);
	return row == nullptr ? String() : String::utf8(row->note);
}

Span<EditorPlainNames::PropertyRow> EditorPlainNames::get_property_rows() {
	return PROPERTY_ROWS;
}
