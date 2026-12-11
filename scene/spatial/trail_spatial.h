/**************************************************************************/
/*  trail_spatial.h                                                            */

#pragma once

#include "scene/resources/curve.h"
#include "scene/resources/gradient.h"
#include "scene/resources/mesh.h"
#include "scene/spatial/line_base_spatial.h"

class Trail3D : public LineBase3D {
	ORBLIT_CLASS(Trail3D, LineBase3D);

	// Lots of code for this node is inspired/ported from
	// https://codeberg.org/MajorMcDoom/cozy-cube-orblit-addons/src/branch/main
	// thank you so much for putting it out there!

protected:
	void _notification(int in_what);
	void _validate_property(PropertyInfo &in_property) const;
	static void register_members();

public:
	static void init_shaders();
	static void finish_shaders();
	// Made at start up, before any scene loads, so the shader baker cannot find them through an exported resource.
	[[nodiscard]] static Vector<Ref<ShaderMaterial>> get_shared_materials();

	void set_width(float in_width_arg);
	float get_width() const;

	void set_emitting(bool in_emitting);
	bool is_emitting() const;

	void set_width_curve(Ref<Curve> in_curve);
	Ref<Curve> get_width_curve() const;

	void set_color(const Color &in_color);
	Color get_color() const;

	void set_color_gradient(Ref<Gradient> in_color_gradient);
	Ref<Gradient> get_color_gradient() const;

	void set_material_mode(MaterialMode in_material_mode);
	MaterialMode get_material_mode() const;

	void set_material(Ref<ShaderMaterial> in_material);
	Ref<ShaderMaterial> get_material() const;

	void set_mesh_alignment(MeshAlignment in_alignment);
	MeshAlignment get_mesh_alignment() const;

	void set_tiling_mode(TilingMode in_tiling_mode);
	TilingMode get_tiling_mode() const;

	void set_tiling_multiplier(float in_tiling_multiplier);
	float get_tiling_multiplier() const;

	void rebuild();
	void clear();

	// Trail3D

	enum LimitMode {
		LIMIT_MODE_LIFETIME,
		LIMIT_MODE_MAX_LENGTH,
		LIMIT_MODE_MAX,
	};

	void set_limit_mode(LimitMode in_limit_mode);
	LimitMode get_limit_mode() const;

	void set_min_section_length(real_t in_min_section_length);
	real_t get_min_section_length() const;

	void set_lifetime(real_t in_lifetime);
	real_t get_lifetime() const;

	void set_max_length(real_t in_max_length);
	real_t get_max_length() const;

	void set_pin_uv(bool in_pin_uv);
	bool get_pin_uv() const;

	real_t get_current_length() const;

	PackedStringArray get_configuration_warnings() const override;

private:
	// Ribbon
	bool emitting = true;
	float width = 0.3;
	Ref<Curve> width_curve;
	Color color = Color(1.0, 1.0, 1.0, 1.0);
	Ref<Gradient> color_gradient;
	MaterialMode material_mode = MATERIAL_MODE_MIX;
	MeshAlignment alignment = MESH_ALIGNMENT_BILLBOARD;
	TilingMode tiling_mode = TILING_MODE_TILE;
	float tiling_multiplier = 1.0;
	float tiling_offset = 0.0;
	PackedVector3Array points;
	PackedVector3Array normals;
	PackedRealArray _velocities;
	PackedVector3Array tangents;
	Ref<ShaderMaterial> material;

	// Mesh optimization code
	uint32_t mesh_surface_offsets[RenderingSystemEnums::ARRAY_MAX];
	PackedByteArray vertex_buffer;
	PackedByteArray attribute_buffer;
	Vector<uint8_t> index_buffer;

	uint32_t vertex_stride = 0;
	uint32_t normal_tangent_stride = 0;
	uint32_t attrib_stride = 0;
	uint32_t skin_stride = 0;
	uint32_t mesh_surface_format = 0;

	bool _needs_rebuilding = false;
	real_t _time = 0.0;
	PackedRealArray _times;
	// Reasonable number that's also a multiple of 3, otherwise the renderer screams at us
	int _last_vertex_count = 600;
	int _last_index_count = 0;
	Ref<ArrayMesh> _mesh;

	static inline Ref<Shader> billboard_additive_shader;
	static inline Ref<Shader> billboard_shader;
	static inline Ref<Shader> local_additive_shader;
	static inline Ref<Shader> local_shader;

	static inline Ref<ShaderMaterial> billboard_additive_material;
	static inline Ref<ShaderMaterial> billboard_material;
	static inline Ref<ShaderMaterial> local_additive_material;
	static inline Ref<ShaderMaterial> local_material;

	real_t min_section_length = 0.2;

	//Trail3D
	real_t lifetime = 0.2;
	real_t max_length = 5.0;
	LimitMode limit_mode = LIMIT_MODE_LIFETIME;
	bool pin_uv = false;
	real_t _last_pinned_u = 0.0;
	Vector3 _previous_position;
	bool _transform_changed = false;

	//Ribbon
	void _do_rebuild();
	real_t _calc_current_length() const;
	void _ensure_material();
	void _init_clear_mesh();
	void _process_trail();
	void _connect_frame_pre_draw(bool in_one_shot);
	void _encode_vertex(const Vector3 &in_vertex, int in_index, uint8_t *buffer);
	uint32_t _encode_normal(const Vector3 &in_normal);
	void _write_normal(const uint32_t in_normal, int in_index, uint8_t *buffer);
	void _write_custom(const Vector4 in_custom, int in_index, uint8_t *out_buffer_arg);
	void _encode_uv(const Vector2 &in_uv, int in_index, uint8_t *buffer);
	void _encode_color(const Color &in_color, uint8_t *out_color_arg);
	void _write_color(uint8_t *in_color, int in_index, uint8_t *out_buffer_arg);

	Trail3D();
};

DECLARE_VARIANT_ENUM(Trail3D::LimitMode)
