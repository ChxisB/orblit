/**************************************************************************/
/*  trail_spatial.h                                                            */

#pragma once

#include "core/containers/local_vector.h"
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

private:
	// One cross section of the trail. The newest is first and the oldest is last.
	struct Section {
		Vector3 position;
		Vector3 up;
		Vector3 tangent;
		// Only a lifetime trail reads these two.
		real_t time = 0.0;
		real_t speed = 0.0;
	};

	// Where the node is in this frame.
	struct Head {
		Vector3 position;
		Vector3 up;
		Vector3 forward;
		real_t speed = 0.0;
	};

	// One section placed in local space and ready to write.
	struct CrossSection {
		Vector3 middle;
		Vector3 up;
		Vector3 tangent;
		real_t half_width = 0.0;
		real_t uv = 0.0;
		Color color;
	};

	// Each section takes three vertices.
	static constexpr int INITIAL_VERTEX_CAPACITY = 600;

	bool emitting = true;
	float width = 0.3;
	Ref<Curve> width_curve;
	Color color = Color(1, 1, 1, 1);
	Ref<Gradient> color_gradient;
	MaterialMode material_mode = MATERIAL_MODE_MIX;
	MeshAlignment alignment = MESH_ALIGNMENT_BILLBOARD;
	TilingMode tiling_mode = TILING_MODE_TILE;
	float tiling_multiplier = 1.0;
	float tiling_offset = 0.0;
	Ref<ShaderMaterial> material;

	real_t min_section_length = 0.2;
	real_t lifetime = 0.2;
	real_t max_length = 5.0;
	LimitMode limit_mode = LIMIT_MODE_LIFETIME;
	bool pin_uv = false;

	LocalVector<Section> sections;
	real_t _time = 0.0;
	real_t _last_pinned_u = 0.0;
	Vector3 _previous_position;
	bool _transform_changed = false;
	bool _needs_rebuilding = false;

	Ref<ArrayMesh> _mesh;
	int _vertex_capacity = INITIAL_VERTEX_CAPACITY;
	int _last_index_count = 0;
	PackedByteArray vertex_buffer;
	PackedByteArray attribute_buffer;
	Vector<uint8_t> index_buffer;
	uint32_t mesh_surface_offsets[RenderingSystemEnums::ARRAY_MAX];
	uint32_t vertex_stride = 0;
	uint32_t normal_tangent_stride = 0;
	uint32_t attrib_stride = 0;

	static inline Ref<ShaderMaterial> billboard_additive_material;
	static inline Ref<ShaderMaterial> billboard_material;
	static inline Ref<ShaderMaterial> local_additive_material;
	static inline Ref<ShaderMaterial> local_material;

	void _connect_frame_pre_draw(bool in_one_shot);
	void _disconnect_frame_pre_draw();
	void _request_redraw();

	void _process_trail();
	void _update_head(const Head &in_head, real_t in_delta);
	void _extend(const Head &in_head);
	void _cut_to_max_length();
	void _expire_sections(real_t in_delta);
	static void _move_towards(Section &r_section, const Section &in_target, real_t in_step);

	void _init_clear_mesh();
	void _grow_mesh(int in_section_count);
	void _do_rebuild();
	void _write_indices(int in_section_count);
	AABB _write_vertices(int in_section_count, const Transform3D &in_to_local);
	void _write_cross_section(int in_section, const CrossSection &in_cross);
	[[nodiscard]] real_t _get_texture_u(real_t in_distance, real_t in_ratio) const;

	[[nodiscard]] Ref<ShaderMaterial> _get_mode_material(MaterialMode in_mode) const;
	void _ensure_material();

	Trail3D();
};

DECLARE_VARIANT_ENUM(Trail3D::LimitMode)
