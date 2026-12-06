/**************************************************************************/
/*  stage_kind_names.cpp                                                  */

#include "stage_kind_names.h"

#include "core/containers/hash_map.h"

namespace {

struct PlainName {
	const char *class_name;
	const char *name;
};

// A class with no row goes by its class name. The engine has no summary of a
// class that the editor can read, so the rows hold their own.
const PlainName PLAIN_NAMES[] = {
	{ "Entity", "Empty thing" },
	{ "Timer", "Timer" },
	{ "AnimationPlayer", "Animation player" },
	{ "AudioStreamPlayer", "Sound" },

	{ "Entity3D", "Empty 3D point" },
	{ "MeshInstance3D", "Shape you can see" },
	{ "Camera3D", "Camera" },
	{ "DirectionalLight3D", "Sun light" },
	{ "Marker3D", "Marker" },
	{ "OmniLight3D", "Lamp" },
	{ "SpotLight3D", "Spotlight" },
	{ "WorldEnvironment", "Sky and mood" },
	{ "StaticBody3D", "Solid that stays put" },
	{ "RigidBody3D", "Physics object" },
	{ "CharacterBody3D", "Character" },
	{ "Area3D", "Trigger zone" },
	{ "CollisionShape3D", "Collision shape" },
	{ "RayCast3D", "Ray" },
	{ "Path3D", "Path" },
	{ "PathFollow3D", "Path follower" },
	{ "GPUParticles3D", "Particles" },
	{ "AudioStreamPlayer3D", "Sound in the world" },
	{ "Label3D", "Text in the world" },
	{ "NavigationRegion3D", "Walkable area" },
	{ "CSGBox3D", "Block-out box" },

	{ "Entity2D", "Empty 2D point" },
	{ "Sprite2D", "Picture" },
	{ "AnimatedSprite2D", "Moving picture" },
	{ "Camera2D", "2D camera" },
	{ "StaticBody2D", "2D solid that stays put" },
	{ "RigidBody2D", "2D physics object" },
	{ "CharacterBody2D", "2D character" },
	{ "Area2D", "2D trigger zone" },
	{ "CollisionShape2D", "2D collision shape" },
	{ "TileMapLayer", "Tile grid" },

	{ "PointLight2D", "2D light" },
	{ "Control", "Empty UI box" },
	{ "ColorRect", "Filled box" },
	{ "Panel", "Panel" },
	{ "Label", "Text" },
	{ "Button", "Button" },
	{ "TextureRect", "Image in a menu" },
	{ "LineEdit", "Text field" },
	{ "ProgressBar", "Progress bar" },
	{ "VBoxContainer", "Column" },
	{ "HBoxContainer", "Row" },
	{ "MarginContainer", "Padded box" },
};

const HashMap<StringName, String> &_get_rows() {
	static const HashMap<StringName, String> rows = []() {
		HashMap<StringName, String> built;
		for (const PlainName &row : PLAIN_NAMES) {
			built.insert(StringName(row.class_name), String::utf8(row.name));
		}
		return built;
	}();
	return rows;
}

} // namespace

String StageKindNames::get_plain_name(const StringName &in_class) {
	const String *name = _get_rows().getptr(in_class);
	return name == nullptr ? String() : *name;
}

Vector<StringName> StageKindNames::get_classes() {
	Vector<StringName> classes;
	for (const PlainName &row : PLAIN_NAMES) {
		classes.push_back(StringName(row.class_name));
	}
	return classes;
}
