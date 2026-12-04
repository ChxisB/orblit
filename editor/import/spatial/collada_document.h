/**************************************************************************/
/*  collada_document.h                                                    */

#pragma once

#include "core/containers/hash_map.h"
#include "core/containers/vector.h"
#include "core/math/color.h"
#include "core/math/transform_spatial.h"
#include "core/string/ustring.h"
#include "core/variant/variant.h"

class Collada;

// What the libraries of a file describe. Ids are the keys they are stored under.

struct ColladaImage {
	String path;
};

struct ColladaMaterial {
	String name;
	String instance_effect;
};

struct ColladaEffect {
	struct Channel {
		String texture;
		Color color;
	};

	String name;
	HashMap<String, Variant> params;
	Channel diffuse, specular, emission, bump;
	float shininess = 40;
	bool double_sided = true;
	bool unshaded = false;

	// The path of an image id, or nothing when the file has no such image.
	[[nodiscard]] String get_texture_path(const String &image, Collada &in_state_arg) const;

	ColladaEffect() { diffuse.color = Color(1, 1, 1, 1); }
};

struct ColladaCameraData {
	enum Mode {
		MODE_PERSPECTIVE,
		MODE_ORTHOGONAL
	};

	Mode mode = MODE_PERSPECTIVE;

	// Both views are two floats, so zeroing one zeroes a file's missing values.
	union {
		struct {
			float x_fov;
			float y_fov;
		} perspective = { 0, 0 };
		struct {
			float x_mag;
			float y_mag;
		} orthogonal;
	};

	float aspect = 1;
	float z_near = 0.05;
	float z_far = 4000;
};

struct ColladaLightData {
	// Stored in the order of the element names the reader matches.
	enum Mode {
		MODE_AMBIENT,
		MODE_DIRECTIONAL,
		MODE_OMNI,
		MODE_SPOT
	};

	Mode mode = MODE_AMBIENT;
	Color color = Color(1, 1, 1, 1);
	float constant_att = 0;
	float linear_att = 0;
	float quad_att = 0;
	float spot_angle = 45;
	float spot_exp = 1;
};

// Where an indexed input reads from, and which slot of the index list it uses.
struct ColladaInput {
	String source;
	int offset = 0;
};

// A named array of a mesh, curve or controller. The tag of the array in the file
// decides whether it holds names or numbers.
struct ColladaSource {
	Vector<String> sarray;
	Vector<float> array;
	int stride = 0;
};

struct ColladaMeshData {
	using Source = ColladaSource;

	struct Vertices {
		HashMap<String, String> sources;
	};

	struct Primitives {
		using SourceRef = ColladaInput;

		String material;
		HashMap<String, SourceRef> sources;
		Vector<float> polygons;
		Vector<float> indices;
		int count = 0;
		int vertex_size = 0;
	};

	String name;
	HashMap<String, Source> sources;
	HashMap<String, Vertices> vertices;
	Vector<Primitives> primitives;
	bool double_sided = true;
};

struct ColladaCurveData {
	using Source = ColladaSource;

	String name;
	bool closed = false;
	HashMap<String, Source> sources;
	HashMap<String, String> control_vertices;
};

struct ColladaSkinData {
	using Source = ColladaSource;

	// Semantic to source id. The path to it shows in error messages.
	struct Joints {
		HashMap<String, String> sources;
	};

	struct Weights {
		HashMap<String, ColladaInput> sources;
		Vector<float> sets;
		Vector<float> indices;
		int count = 0;
	};

	String base;
	Transform3D bind_shape;
	HashMap<String, Source> sources;
	Joints joints;
	Weights weights;
	HashMap<String, Transform3D> bone_rest_map;
};

struct ColladaMorphData {
	using Source = ColladaSource;

	String mesh;
	String mode;
	HashMap<String, Source> sources;
	HashMap<String, String> targets;
};
