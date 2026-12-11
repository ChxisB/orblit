/**************************************************************************/
/*  collada.h                                                             */

#pragma once

#include "core/containers/hash_set.h"
#include "core/io/xml_parser.h"
#include "editor/import/spatial/collada_document.h"
#include "editor/import/spatial/collada_scene.h"

// Loads a .dae file into plain data that the scene importer walks.
class Collada {
public:
	enum ImportFlags {
		IMPORT_FLAG_SCENE = 1,
		IMPORT_FLAG_ANIMATION = 2
	};

	using Image = ColladaImage;
	using Material = ColladaMaterial;
	using Effect = ColladaEffect;
	using CameraData = ColladaCameraData;
	using LightData = ColladaLightData;
	using MeshData = ColladaMeshData;
	using CurveData = ColladaCurveData;
	using SkinControllerData = ColladaSkinData;
	using MorphControllerData = ColladaMorphData;
	using Vertex = ColladaVertex;
	using Node = ColladaNode;
	using NodeSkeleton = ColladaSkeletonNode;
	using NodeJoint = ColladaJointNode;
	using NodeGeometry = ColladaGeometryNode;
	using NodeCamera = ColladaCameraNode;
	using NodeLight = ColladaLightNode;
	using VisualScene = ColladaVisualScene;
	using AnimationClip = ColladaAnimationClip;
	using AnimationTrack = ColladaAnimationTrack;

	struct State {
		struct Version {
			int major = 0, minor = 0, rev = 0;

			bool operator<(const Version &in_other) const {
				if (major != in_other.major) {
					return major < in_other.major;
				}
				if (minor != in_other.minor) {
					return minor < in_other.minor;
				}
				return rev < in_other.rev;
			}

			// glibc defines major() and minor() macros, so these are assigned
			// rather than initialized.
			Version(int in_major = 0, int in_minor = 0, int in_rev = 0) {
				major = in_major;
				minor = in_minor;
				rev = in_rev;
			}
		};

		int import_flags = 0;
		float unit_scale = 1.0;
		Vector3::Axis up_axis = Vector3::AXIS_Y;
		Version version;

		HashMap<String, CameraData> camera_data_map;
		HashMap<String, MeshData> mesh_data_map;
		HashMap<String, LightData> light_data_map;
		HashMap<String, CurveData> curve_data_map;

		HashMap<String, String> mesh_name_map;
		HashMap<String, SkinControllerData> skin_controller_data_map;
		HashMap<String, MorphControllerData> morph_controller_data_map;

		HashMap<String, Image> image_map;
		HashMap<String, Material> material_map;
		HashMap<String, Effect> effect_map;

		HashMap<String, VisualScene> visual_scene_map;
		HashMap<String, Node *> scene_map;
		HashSet<String> idref_joints;
		HashMap<String, String> sid_to_node_map;
		HashMap<String, Transform3D> bone_rest_map;

		String local_path;
		String root_visual_scene;
		String root_physics_scene;

		Vector<AnimationClip> animation_clips;
		Vector<AnimationTrack> animation_tracks;
		// Track indices by the node path they drive, and by their animation id.
		HashMap<String, Vector<int>> referenced_tracks;
		HashMap<String, Vector<int>> by_id_tracks;
		float animation_length = 0;
	} state;

	[[nodiscard]] Error load(const String &in_path, int in_flags_arg = 0);

	// Turns a transform from the file's up axis to Y up.
	Transform3D fix_transform(const Transform3D &in_transform);
	Transform3D get_root_transform() const;
};
