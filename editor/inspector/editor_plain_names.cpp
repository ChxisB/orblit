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

	// When things run.
	{ "Entity", "run_mode", "When It Runs" },
	{ "Entity", "run_priority", "Run Order" },
	{ "Entity", "run_physics_priority", "Physics Run Order" },
	{ "Timer", "process_callback", "Updates During" },
	{ "Timer", "one_shot", "Runs Once" },
	{ "Timer", "ignore_time_scale", "Ignore Game Speed" },
	{ "AnimationMixer", "root_node", "Paths Start From" },
	{ "AnimationMixer", "audio_max_polyphony", "Sounds At Once" },
	{ "AnimationMixer", "callback_mode_process", "Updates During" },
	{ "AnimationMixer", "callback_mode_method", "Method Calls" },
	{ "AnimationMixer", "callback_mode_discrete", "Discrete Tracks" },
	{ "AnimationPlayer", "speed_scale", "Speed" },

	// Where 3D things are and how they draw.
	{ "Entity3D", "rotation_edit_mode", "Edit Rotation As" },
	{ "Entity3D", "top_level", "Ignore Parent Moves" },
	{ "GeometryInstance3D", "material_override", "Replace Materials" },
	{ "GeometryInstance3D", "material_overlay", "Material On Top" },
	{ "GeometryInstance3D", "extra_cull_margin", "Extra Bounds Margin" },
	{ "GeometryInstance3D", "custom_aabb", "Custom Bounds" },
	{ "GeometryInstance3D", "lod_bias", "Detail At Distance" },
	{ "GeometryInstance3D", "ignore_occlusion_culling", "Draw Even If Hidden" },
	{ "GeometryInstance3D", "gi_lightmap_texel_scale", "Lightmap Detail" },
	{ "GeometryInstance3D", "visibility_range_begin", "From" },
	{ "GeometryInstance3D", "visibility_range_begin_margin", "From Margin" },
	{ "GeometryInstance3D", "visibility_range_end", "To" },
	{ "GeometryInstance3D", "visibility_range_end_margin", "To Margin" },

	// Cameras and lights.
	{ "Camera3D", "attributes", "Exposure And Blur" },
	{ "Camera3D", "h_offset", "Sideways Offset" },
	{ "Camera3D", "v_offset", "Vertical Offset" },
	{ "Camera3D", "doppler_tracking", "Doppler Effect" },
	{ "Camera3D", "projection", "View Type" },
	{ "Camera3D", "current", "In Use" },
	{ "Camera3D", "fov", "Field Of View" },
	{ "Camera3D", "size", "View Size" },
	{ "Camera3D", "near", "Nearest Seen" },
	{ "Camera3D", "far", "Farthest Seen" },
	{ "WorldEnvironment", "camera_attributes", "Exposure And Blur" },
	{ "Light3D", "light_temperature", "Color Temperature" },
	{ "Light3D", "light_energy", "Brightness" },
	{ "Light3D", "light_indirect_energy", "Bounce Brightness" },
	{ "Light3D", "light_volumetric_fog_energy", "Brightness In Fog" },
	{ "Light3D", "light_projector", "Projected Picture" },
	{ "Light3D", "light_size", "Source Size" },
	{ "Light3D", "light_angular_distance", "Apparent Size" },
	{ "Light3D", "light_negative", "Subtracts Light" },
	{ "Light3D", "light_specular", "Highlight Strength" },
	{ "Light3D", "light_bake_mode", "Lightmap Baking" },
	{ "DirectionalLight3D", "sky_mode", "Used For" },
	{ "OmniLight3D", "omni_attenuation", "Falloff" },
	{ "SpotLight3D", "spot_attenuation", "Falloff" },
	{ "SpotLight3D", "spot_angle", "Cone Angle" },
	{ "SpotLight3D", "spot_angle_attenuation", "Edge Falloff" },

	// Bodies and areas.
	{ "CollisionObject2D", "disable_mode", "When Disabled" },
	{ "CollisionObject2D", "collision_priority", "Push Priority" },
	{ "CollisionObject3D", "disable_mode", "When Disabled" },
	{ "CollisionObject3D", "collision_priority", "Push Priority" },
	{ "CollisionObject2D", "input_pickable", "Can Be Clicked" },
	{ "CollisionObject3D", "input_ray_pickable", "Can Be Clicked" },
	{ "CollisionObject3D", "input_capture_on_drag", "Keep Mouse On Drag" },
	{ "CSGShape3D", "collision_priority", "Push Priority" },
	{ "CSGShape3D", "operation", "Combine As" },
	{ "CSGShape3D", "use_collision", "Has Collision" },
	{ "PhysicsBody3D", "axis_lock_linear_x", "Lock Move X" },
	{ "PhysicsBody3D", "axis_lock_linear_y", "Lock Move Y" },
	{ "PhysicsBody3D", "axis_lock_linear_z", "Lock Move Z" },
	{ "PhysicsBody3D", "axis_lock_angular_x", "Lock Turn X" },
	{ "PhysicsBody3D", "axis_lock_angular_y", "Lock Turn Y" },
	{ "PhysicsBody3D", "axis_lock_angular_z", "Lock Turn Z" },
	{ "StaticBody2D", "physics_material_override", "Friction And Bounce" },
	{ "StaticBody2D", "constant_linear_velocity", "Surface Speed" },
	{ "StaticBody2D", "constant_angular_velocity", "Surface Spin" },
	{ "StaticBody3D", "physics_material_override", "Friction And Bounce" },
	{ "StaticBody3D", "constant_linear_velocity", "Surface Speed" },
	{ "StaticBody3D", "constant_angular_velocity", "Surface Spin" },
	{ "RigidBody2D", "physics_material_override", "Friction And Bounce" },
	{ "RigidBody2D", "gravity_scale", "Gravity Strength" },
	{ "RigidBody2D", "inertia", "Turn Resistance" },
	{ "RigidBody2D", "custom_integrator", "Own Physics Code" },
	{ "RigidBody2D", "continuous_cd", "Catch Fast Hits" },
	{ "RigidBody2D", "contact_monitor", "Report Contacts" },
	{ "RigidBody2D", "linear_damp", "Drag" },
	{ "RigidBody2D", "angular_damp", "Drag" },
	{ "RigidBody2D", "linear_damp_mode", "Drag Mode" },
	{ "RigidBody2D", "angular_damp_mode", "Drag Mode" },
	{ "RigidBody2D", "constant_torque", "Turning Force" },
	{ "RigidBody2D", "sleeping", "Asleep" },
	{ "RigidBody3D", "physics_material_override", "Friction And Bounce" },
	{ "RigidBody3D", "gravity_scale", "Gravity Strength" },
	{ "RigidBody3D", "inertia", "Turn Resistance" },
	{ "RigidBody3D", "custom_integrator", "Own Physics Code" },
	{ "RigidBody3D", "continuous_cd", "Catch Fast Hits" },
	{ "RigidBody3D", "contact_monitor", "Report Contacts" },
	{ "RigidBody3D", "linear_damp", "Drag" },
	{ "RigidBody3D", "angular_damp", "Drag" },
	{ "RigidBody3D", "linear_damp_mode", "Drag Mode" },
	{ "RigidBody3D", "angular_damp_mode", "Drag Mode" },
	{ "RigidBody3D", "constant_torque", "Turning Force" },
	{ "RigidBody3D", "sleeping", "Asleep" },
	{ "CharacterBody2D", "motion_mode", "Movement Type" },
	{ "CharacterBody2D", "floor_max_angle", "Steepest Floor" },
	{ "CharacterBody2D", "floor_snap_length", "Snap Distance" },
	{ "CharacterBody3D", "motion_mode", "Movement Type" },
	{ "CharacterBody3D", "floor_max_angle", "Steepest Floor" },
	{ "CharacterBody3D", "floor_snap_length", "Snap Distance" },
	{ "Area2D", "monitoring", "Notices Others" },
	{ "Area2D", "monitorable", "Can Be Noticed" },
	{ "Area2D", "gravity_space_override", "How It Mixes" },
	{ "Area2D", "linear_damp_space_override", "How It Mixes" },
	{ "Area2D", "angular_damp_space_override", "How It Mixes" },
	{ "Area2D", "gravity_point", "Pulls To A Point" },
	{ "Area2D", "linear_damp", "Drag" },
	{ "Area2D", "angular_damp", "Drag" },
	{ "Area3D", "monitoring", "Notices Others" },
	{ "Area3D", "monitorable", "Can Be Noticed" },
	{ "Area3D", "gravity_space_override", "How It Mixes" },
	{ "Area3D", "linear_damp_space_override", "How It Mixes" },
	{ "Area3D", "angular_damp_space_override", "How It Mixes" },
	{ "Area3D", "gravity_point", "Pulls To A Point" },
	{ "Area3D", "linear_damp", "Drag" },
	{ "Area3D", "angular_damp", "Drag" },

	// Rays, sweeps and paths.
	{ "RayCast2D", "exclude_parent", "Ignore Parent" },
	{ "RayCast2D", "target_position", "Points To" },
	{ "RayCast3D", "exclude_parent", "Ignore Parent" },
	{ "RayCast3D", "target_position", "Points To" },
	{ "ShapeCast2D", "exclude_parent", "Ignore Parent" },
	{ "ShapeCast2D", "target_position", "Sweeps To" },
	{ "ShapeCast3D", "exclude_parent", "Ignore Parent" },
	{ "ShapeCast3D", "target_position", "Sweeps To" },
	{ "PathFollow2D", "progress", "Distance Along Path" },
	{ "PathFollow2D", "progress_ratio", "Fraction Of Path" },
	{ "PathFollow2D", "h_offset", "Sideways Offset" },
	{ "PathFollow2D", "v_offset", "Vertical Offset" },
	{ "PathFollow2D", "cubic_interp", "Smooth Between Points" },
	{ "PathFollow3D", "progress", "Distance Along Path" },
	{ "PathFollow3D", "progress_ratio", "Fraction Of Path" },
	{ "PathFollow3D", "h_offset", "Sideways Offset" },
	{ "PathFollow3D", "v_offset", "Vertical Offset" },
	{ "PathFollow3D", "cubic_interp", "Smooth Between Points" },

	// Particles.
	{ "GPUParticles2D", "amount", "Particle Count" },
	{ "GPUParticles2D", "one_shot", "Emits Once" },
	{ "GPUParticles2D", "preprocess", "Head Start" },
	{ "GPUParticles2D", "speed_scale", "Speed" },
	{ "GPUParticles2D", "explosiveness", "Burstiness" },
	{ "GPUParticles2D", "randomness", "Timing Randomness" },
	{ "GPUParticles2D", "local_coords", "Move With Emitter" },
	{ "GPUParticles3D", "amount", "Particle Count" },
	{ "GPUParticles3D", "one_shot", "Emits Once" },
	{ "GPUParticles3D", "preprocess", "Head Start" },
	{ "GPUParticles3D", "speed_scale", "Speed" },
	{ "GPUParticles3D", "explosiveness", "Burstiness" },
	{ "GPUParticles3D", "randomness", "Timing Randomness" },
	{ "GPUParticles3D", "local_coords", "Move With Emitter" },
	{ "CPUParticles2D", "amount", "Particle Count" },
	{ "CPUParticles2D", "one_shot", "Emits Once" },
	{ "CPUParticles2D", "preprocess", "Head Start" },
	{ "CPUParticles2D", "speed_scale", "Speed" },
	{ "CPUParticles2D", "explosiveness", "Burstiness" },
	{ "CPUParticles2D", "randomness", "Timing Randomness" },
	{ "CPUParticles2D", "local_coords", "Move With Emitter" },
	{ "CPUParticles3D", "amount", "Particle Count" },
	{ "CPUParticles3D", "one_shot", "Emits Once" },
	{ "CPUParticles3D", "preprocess", "Head Start" },
	{ "CPUParticles3D", "speed_scale", "Speed" },
	{ "CPUParticles3D", "explosiveness", "Burstiness" },
	{ "CPUParticles3D", "randomness", "Timing Randomness" },
	{ "CPUParticles3D", "local_coords", "Move With Emitter" },
	{ "GPUParticles2D", "amount_ratio", "Fraction Emitted" },
	{ "GPUParticles2D", "interpolate", "Smooth Between Frames" },
	{ "GPUParticles2D", "collision_base_size", "Collision Size" },
	{ "GPUParticles2D", "process_material", "Particle Behavior" },
	{ "GPUParticles3D", "amount_ratio", "Fraction Emitted" },
	{ "GPUParticles3D", "interpolate", "Smooth Between Frames" },
	{ "GPUParticles3D", "collision_base_size", "Collision Size" },
	{ "GPUParticles3D", "process_material", "Particle Behavior" },
	{ "GPUParticles3D", "visibility_aabb", "Visible Bounds" },
	{ "CPUParticles3D", "visibility_aabb", "Visible Bounds" },
	{ "GPUParticles2D", "visibility_rect", "Visible Bounds" },

	// Sound.
	{ "AudioStreamPlayer", "stream", "Sound" },
	{ "AudioStreamPlayer", "volume_db", "Volume" },
	{ "AudioStreamPlayer", "pitch_scale", "Pitch And Speed" },
	{ "AudioStreamPlayer", "stream_paused", "Paused" },
	{ "AudioStreamPlayer", "max_polyphony", "Sounds At Once" },
	{ "AudioStreamPlayer", "bus", "Audio Bus" },
	{ "AudioStreamPlayer2D", "stream", "Sound" },
	{ "AudioStreamPlayer2D", "volume_db", "Volume" },
	{ "AudioStreamPlayer2D", "pitch_scale", "Pitch And Speed" },
	{ "AudioStreamPlayer2D", "stream_paused", "Paused" },
	{ "AudioStreamPlayer2D", "max_polyphony", "Sounds At Once" },
	{ "AudioStreamPlayer2D", "bus", "Audio Bus" },
	{ "AudioStreamPlayer3D", "stream", "Sound" },
	{ "AudioStreamPlayer3D", "volume_db", "Volume" },
	{ "AudioStreamPlayer3D", "pitch_scale", "Pitch And Speed" },
	{ "AudioStreamPlayer3D", "stream_paused", "Paused" },
	{ "AudioStreamPlayer3D", "max_polyphony", "Sounds At Once" },
	{ "AudioStreamPlayer3D", "bus", "Audio Bus" },
	{ "AudioStreamPlayer", "mix_target", "Speakers" },
	{ "AudioStreamPlayer2D", "attenuation", "Falloff" },
	{ "AudioStreamPlayer2D", "panning_strength", "Left-Right Strength" },
	{ "AudioStreamPlayer3D", "attenuation_model", "Falloff Model" },
	{ "AudioStreamPlayer3D", "unit_size", "Reach" },
	{ "AudioStreamPlayer3D", "max_db", "Loudest Volume" },
	{ "AudioStreamPlayer3D", "panning_strength", "Left-Right Strength" },
	{ "AudioStreamPlayer3D", "emission_angle_filter_attenuation_db", "Volume Outside" },
	{ "AudioStreamPlayer3D", "attenuation_filter_db", "Amount" },

	// Words and pictures standing in 3D.
	{ "Label3D", "billboard", "Face The Camera" },
	{ "Label3D", "shaded", "Affected By Light" },
	{ "Label3D", "no_depth_test", "Draw On Top" },
	{ "Label3D", "fixed_size", "Same Size On Screen" },
	{ "Label3D", "alpha_cut", "Transparency Mode" },
	{ "Label3D", "render_priority", "Draw Order" },
	{ "SpriteBase3D", "billboard", "Face The Camera" },
	{ "SpriteBase3D", "shaded", "Affected By Light" },
	{ "SpriteBase3D", "no_depth_test", "Draw On Top" },
	{ "SpriteBase3D", "fixed_size", "Same Size On Screen" },
	{ "SpriteBase3D", "alpha_cut", "Transparency Mode" },
	{ "SpriteBase3D", "render_priority", "Draw Order" },
	{ "Label3D", "modulate", "Color" },
	{ "Label3D", "outline_modulate", "Outline Color" },
	{ "Label3D", "outline_render_priority", "Outline Draw Order" },
	{ "Label3D", "autowrap_mode", "Wrap Lines" },
	{ "SpriteBase3D", "modulate", "Tint" },

	// Path costs.
	{ "NavigationRegion2D", "enter_cost", "Cost To Enter" },
	{ "NavigationRegion2D", "travel_cost", "Cost To Cross" },
	{ "NavigationRegion3D", "enter_cost", "Cost To Enter" },
	{ "NavigationRegion3D", "travel_cost", "Cost To Cross" },
	{ "NavigationLink2D", "enter_cost", "Cost To Enter" },
	{ "NavigationLink2D", "travel_cost", "Cost To Cross" },
	{ "NavigationLink3D", "enter_cost", "Cost To Enter" },
	{ "NavigationLink3D", "travel_cost", "Cost To Cross" },
	{ "NavigationRegion2D", "use_edge_connections", "Join Nearby Edges" },
	{ "NavigationRegion3D", "use_edge_connections", "Join Nearby Edges" },

	// 2D things.
	{ "CanvasItem", "modulate", "Tint" },
	{ "CanvasItem", "self_modulate", "Tint Only This" },
	{ "CanvasItem", "top_level", "Ignore Parent Moves" },
	{ "CanvasItem", "z_index", "Draw Order" },
	{ "CanvasItem", "z_as_relative", "Relative To Parent" },
	{ "CanvasItem", "y_sort_enabled", "Sort By Y" },
	{ "Sprite2D", "hframes", "Columns" },
	{ "Sprite2D", "vframes", "Rows" },
	{ "Sprite2D", "frame_coords", "Frame Cell" },
	{ "Sprite2D", "region_rect", "Area" },
	{ "AnimatedSprite2D", "sprite_frames", "Animations" },
	{ "AnimatedSprite2D", "speed_scale", "Speed" },
	{ "Camera2D", "process_callback", "Updates During" },
	{ "Camera2D", "limit_smoothed", "Ease Into Limits" },
	{ "Camera2D", "editor_draw_screen", "Show Screen" },
	{ "Camera2D", "editor_draw_limits", "Show Limits" },
	{ "Camera2D", "editor_draw_drag_margin", "Show Dead Zone" },
	{ "TileMapLayer", "rendering_quadrant_size", "Draw Chunk Size" },
	{ "TileMapLayer", "physics_quadrant_size", "Physics Chunk Size" },
	{ "Light2D", "energy", "Brightness" },
	{ "Light2D", "range_z_min", "Lowest Draw Order" },
	{ "Light2D", "range_z_max", "Highest Draw Order" },

	// Interface.
	{ "Control", "custom_minimum_size", "Minimum Size" },
	{ "Control", "custom_maximum_size", "Maximum Size" },
	{ "Control", "propagate_maximum_size", "Pass Max Size Down" },
	{ "Control", "clip_contents", "Cut Off Overflow" },
	{ "Control", "size_flags_stretch_ratio", "Stretch Share" },
	{ "Control", "mouse_filter", "Clicks" },
	{ "Control", "mouse_force_pass_scroll_events", "Pass On Scrolling" },
	{ "Control", "accessibility_live", "Live Updates" },
	{ "Control", "theme_type_variation", "Style Variant" },
	{ "Label", "autowrap_mode", "Wrap Lines" },
	{ "Label", "clip_text", "Cut Off Text" },
	{ "Label", "text_overrun_behavior", "When Too Long" },
	{ "Label", "visible_ratio", "Fraction Shown" },
	{ "Button", "autowrap_mode", "Wrap Lines" },
	{ "Button", "clip_text", "Cut Off Text" },
	{ "Button", "text_overrun_behavior", "When Too Long" },
	{ "BaseButton", "toggle_mode", "Toggles" },
	{ "BaseButton", "action_mode", "Fires On" },
	{ "BaseButton", "button_mask", "Mouse Buttons" },
	{ "BaseButton", "shortcut_feedback", "Flash On Shortcut" },
	{ "LineEdit", "draw_control_chars", "Show Hidden Chars" },
	{ "Range", "exp_edit", "Exponential Steps" },
	{ "Range", "page", "Page Size" },
	{ "Range", "allow_greater", "Allow Above Max" },
	{ "Range", "allow_lesser", "Allow Below Min" },
	{ "Range", "rounded", "Whole Numbers" },
	{ "ProgressBar", "indeterminate", "Unknown Progress" },
	{ "ProgressBar", "editor_preview_indeterminate", "Preview Busy" },
	{ "BoxContainer", "reverse_sort", "Reverse Order" },
};

// The same rule for the headings settings sit under.
const EditorPlainNames::GroupRow GROUP_ROWS[] = {
	{ "Entity", "Physics Interpolation", "Movement Smoothing" },
	{ "GeometryInstance3D", "Global Illumination", "Bounced Light" },
	{ "GeometryInstance3D", "Visibility Range", "Visible Distance" },
	{ "AnimationMixer", "Callback Mode", "Timing" },
	{ "RigidBody2D", "Linear", "Moving" },
	{ "RigidBody3D", "Linear", "Moving" },
	{ "RigidBody2D", "Angular", "Turning" },
	{ "RigidBody3D", "Angular", "Turning" },
	{ "RigidBody2D", "Deactivation", "Sleeping" },
	{ "RigidBody3D", "Deactivation", "Sleeping" },
	{ "Area2D", "Linear Damp", "Moving Drag" },
	{ "Area3D", "Linear Damp", "Moving Drag" },
	{ "Area2D", "Angular Damp", "Turning Drag" },
	{ "Area3D", "Angular Damp", "Turning Drag" },
	{ "AudioStreamPlayer3D", "Attenuation Filter", "Distance Muffling" },
	{ "Camera2D", "Drag", "Dead Zone" },
	{ "LineEdit", "Caret", "Text Cursor" },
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

const HashMap<String, const EditorPlainNames::GroupRow *> &_get_groups() {
	static const HashMap<String, const EditorPlainNames::GroupRow *> groups = []() {
		HashMap<String, const EditorPlainNames::GroupRow *> built;
		for (const EditorPlainNames::GroupRow &row : GROUP_ROWS) {
			built.insert(String(row.class_name) + "." + row.group, &row);
		}
		return built;
	}();
	return groups;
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

String EditorPlainNames::get_group_name(const StringName &in_class, const String &in_group) {
	const GroupRow *const *row = _get_groups().getptr(String(in_class) + "." + in_group);
	return row == nullptr ? String() : String::utf8((*row)->name);
}

Span<EditorPlainNames::GroupRow> EditorPlainNames::get_group_rows() {
	return GROUP_ROWS;
}
