/**************************************************************************/
/*  material_storage.h                                                    */

#pragma once

#ifdef GLES3_ENABLED

#include "backends/opengl/shaders/canvas.glsl.gen.h"
#include "backends/opengl/shaders/particles.glsl.gen.h"
#include "backends/opengl/shaders/scene.glsl.gen.h"
#include "backends/opengl/shaders/sky.glsl.gen.h"
#include "backends/opengl/shaders/tex_blit.glsl.gen.h"
#include "core/containers/rid_owner.h"
#include "core/containers/self_list.h"
#include "systems/rendering/rendering_system_types.h"
#include "systems/rendering/shader_compiler.h"
#include "systems/rendering/shader_language.h"
#include "systems/rendering/storage/material_storage.h"
#include "systems/rendering/storage/utilities.h"

namespace GLES3 {

/* Shader Structs */

struct ShaderData {
	String path;
	HashMap<StringName, ShaderLanguage::ShaderNode::Uniform> uniforms;
	HashMap<StringName, HashMap<int, RID>> default_texture_params;

	virtual void set_path_hint(const String &in_hint);
	virtual void set_default_texture_parameter(const StringName &in_name_arg, RID in_texture, int in_index);
	virtual Variant get_default_parameter(const StringName &in_parameter) const;
	virtual void get_shader_uniform_list(List<PropertyInfo> *in_param_list) const;
	virtual void get_instance_param_list(List<RendererMaterialStorage::InstanceShaderParam> *in_param_list) const;
	virtual bool is_parameter_texture(const StringName &in_param) const;

	virtual void set_code(const String &in_Code) = 0;
	virtual bool is_animated() const = 0;
	virtual bool casts_shadows() const = 0;
	virtual RenderingSystemTypes::ShaderNativeSourceCode get_native_source_code() const { return RenderingSystemTypes::ShaderNativeSourceCode(); }

	virtual ~ShaderData() {}
};

typedef ShaderData *(*ShaderDataRequestFunction)();

struct Material;

struct Shader {
	ShaderData *data = nullptr;
	String code;
	String path_hint;
	RenderingSystemEnums::ShaderMode mode;
	HashMap<StringName, HashMap<int, RID>> default_texture_parameter;
	HashSet<Material *> owners;
};

/* Material structs */

struct MaterialData {
	void update_uniform_buffer(const HashMap<StringName, ShaderLanguage::ShaderNode::Uniform> &in_uniforms, const uint32_t *in_uniform_offsets, const HashMap<StringName, Variant> &in_parameters, uint8_t *in_buffer_arg, uint32_t in_buffer_size);
	void update_textures(const HashMap<StringName, Variant> &in_parameters, const HashMap<StringName, HashMap<int, RID>> &in_default_textures, const Vector<ShaderCompiler::GeneratedCode::Texture> &in_texture_uniforms, RID *in_textures, bool in_use_linear_color);
	RID get_default_texture_id(ShaderLanguage::DataType in_type_arg, ShaderLanguage::ShaderNode::Uniform::Hint in_hint);

	virtual void set_render_priority(int in_priority) = 0;
	virtual void set_next_pass(RID in_pass) = 0;
	virtual void update_parameters(const HashMap<StringName, Variant> &in_parameters, bool in_uniform_dirty, bool in_textures_dirty) = 0;
	virtual void bind_uniforms() = 0;
	virtual ~MaterialData();

	// Used internally by all Materials
	void update_parameters_internal(const HashMap<StringName, Variant> &in_parameters, bool in_uniform_dirty, bool in_textures_dirty, const HashMap<StringName, ShaderLanguage::ShaderNode::Uniform> &in_uniforms, const uint32_t *in_uniform_offsets, const Vector<ShaderCompiler::GeneratedCode::Texture> &in_texture_uniforms, const HashMap<StringName, HashMap<int, RID>> &in_default_texture_params, uint32_t in_ubo_size, bool in_is_3d_shader_type);

protected:
	Vector<uint8_t> ubo_data;
	GLuint uniform_buffer = GLuint(0);
	Vector<RID> texture_cache;

private:
	friend class MaterialStorage;
	RID self;
	List<RID>::Element *global_buffer_E = nullptr;
	List<RID>::Element *global_texture_E = nullptr;
	uint64_t global_textures_pass = 0;
	HashMap<StringName, uint64_t> used_global_textures;
};

typedef MaterialData *(*MaterialDataRequestFunction)(ShaderData *);

struct Material {
	RID self;
	MaterialData *data = nullptr;
	Shader *shader = nullptr;
	//shortcut to shader data and type
	RenderingSystemEnums::ShaderMode shader_mode = RenderingSystemEnums::SHADER_MAX;
	uint32_t shader_id = 0;
	bool uniform_dirty = false;
	bool texture_dirty = false;
	HashMap<StringName, Variant> params;
	int32_t priority = 0;
	RID next_pass;
	SelfList<Material> update_element;

	Dependency dependency;

	Material() :
			update_element(this) {}
};

/* CanvasItem Materials */

struct CanvasShaderData : public ShaderData {
	enum BlendMode { // Used internally.
		BLEND_MODE_MIX,
		BLEND_MODE_ADD,
		BLEND_MODE_SUB,
		BLEND_MODE_MUL,
		BLEND_MODE_PMALPHA,
		BLEND_MODE_DISABLED,
		BLEND_MODE_LCD,
	};

	// All these members are (re)initialized in `set_code`.
	// Make sure to add the init to `set_code` whenever adding new members.

	bool valid;
	RID version;

	Vector<ShaderCompiler::GeneratedCode::Texture> texture_uniforms;

	Vector<uint32_t> ubo_offsets;
	uint32_t ubo_size;

	String code;

	BlendMode blend_mode;

	bool uses_screen_texture;
	bool uses_screen_texture_mipmaps;
	bool uses_sdf;
	bool uses_time;
	bool uses_custom0;
	bool uses_custom1;

	uint64_t vertex_input_mask;

	virtual void set_code(const String &in_Code);
	virtual bool is_animated() const;
	virtual bool casts_shadows() const;
	virtual RenderingSystemTypes::ShaderNativeSourceCode get_native_source_code() const;

	CanvasShaderData();
	virtual ~CanvasShaderData();
};

ShaderData *_create_canvas_shader_func();

struct CanvasMaterialData : public MaterialData {
	CanvasShaderData *shader_data = nullptr;

	virtual void set_render_priority(int in_priority) {}
	virtual void set_next_pass(RID in_pass) {}
	virtual void update_parameters(const HashMap<StringName, Variant> &in_parameters, bool in_uniform_dirty, bool in_textures_dirty);
	virtual void bind_uniforms();
	virtual ~CanvasMaterialData();
};

MaterialData *_create_canvas_material_func(ShaderData *in_shader);

/* Sky Materials */

struct SkyShaderData : public ShaderData {
	// All these members are (re)initialized in `set_code`.
	// Make sure to add the init to `set_code` whenever adding new members.

	bool valid;
	RID version;

	Vector<ShaderCompiler::GeneratedCode::Texture> texture_uniforms;

	Vector<uint32_t> ubo_offsets;
	uint32_t ubo_size;

	String code;

	bool uses_time;
	bool uses_position;
	bool uses_half_res;
	bool uses_quarter_res;
	bool uses_light;

	virtual void set_code(const String &in_Code);
	virtual bool is_animated() const;
	virtual bool casts_shadows() const;
	virtual RenderingSystemTypes::ShaderNativeSourceCode get_native_source_code() const;
	SkyShaderData();
	virtual ~SkyShaderData();
};

ShaderData *_create_sky_shader_func();

struct SkyMaterialData : public MaterialData {
	SkyShaderData *shader_data = nullptr;
	bool uniform_set_updated = false;

	virtual void set_render_priority(int in_priority) {}
	virtual void set_next_pass(RID in_pass) {}
	virtual void update_parameters(const HashMap<StringName, Variant> &in_parameters, bool in_uniform_dirty, bool in_textures_dirty);
	virtual void bind_uniforms();
	virtual ~SkyMaterialData();
};

MaterialData *_create_sky_material_func(ShaderData *in_shader);

/* Scene Materials */

struct SceneShaderData : public ShaderData {
	enum BlendMode { // Used internally.
		BLEND_MODE_MIX,
		BLEND_MODE_ADD,
		BLEND_MODE_SUB,
		BLEND_MODE_MUL,
		BLEND_MODE_PREMULT_ALPHA,
		BLEND_MODE_ALPHA_TO_COVERAGE
	};

	enum DepthDraw {
		DEPTH_DRAW_DISABLED,
		DEPTH_DRAW_OPAQUE,
		DEPTH_DRAW_ALWAYS
	};

	enum DepthTest {
		DEPTH_TEST_DISABLED,
		DEPTH_TEST_ENABLED,
		DEPTH_TEST_ENABLED_INVERTED,
	};

	enum StencilCompare {
		STENCIL_COMPARE_LESS,
		STENCIL_COMPARE_EQUAL,
		STENCIL_COMPARE_LESS_OR_EQUAL,
		STENCIL_COMPARE_GREATER,
		STENCIL_COMPARE_NOT_EQUAL,
		STENCIL_COMPARE_GREATER_OR_EQUAL,
		STENCIL_COMPARE_ALWAYS,
		STENCIL_COMPARE_MAX // not an actual operator, just the amount of operators
	};

	enum StencilFlags {
		STENCIL_FLAG_READ = 1,
		STENCIL_FLAG_WRITE = 2,
		STENCIL_FLAG_WRITE_DEPTH_FAIL = 4,
	};

	enum AlphaAntiAliasing {
		ALPHA_ANTIALIASING_OFF,
		ALPHA_ANTIALIASING_ALPHA_TO_COVERAGE,
		ALPHA_ANTIALIASING_ALPHA_TO_COVERAGE_AND_TO_ONE
	};

	// All these members are (re)initialized in `set_code`.
	// Make sure to add the init to `set_code` whenever adding new members.

	bool valid;
	RID version;

	Vector<ShaderCompiler::GeneratedCode::Texture> texture_uniforms;

	Vector<uint32_t> ubo_offsets;
	uint32_t ubo_size;

	String code;

	BlendMode blend_mode;
	AlphaAntiAliasing alpha_antialiasing_mode;
	DepthDraw depth_draw;
	DepthTest depth_test;
	RenderingSystemEnums::CullMode cull_mode;

	StencilCompare stencil_compare;
	uint32_t stencil_flags;
	int32_t stencil_reference;
	bool stencil_enabled;

	bool uses_point_size;
	bool uses_alpha;
	bool uses_alpha_clip;
	bool uses_blend_alpha;
	bool uses_depth_prepass_alpha;
	bool uses_discard;
	bool uses_roughness;
	bool uses_normal;
	bool uses_particle_trails;
	bool wireframe;

	bool unshaded;
	bool uses_vertex;
	bool uses_position;
	bool uses_sss;
	bool uses_transmittance;
	bool uses_screen_texture;
	bool uses_screen_texture_mipmaps;
	bool uses_depth_texture;
	bool uses_normal_texture;
	bool uses_bent_normal_texture;
	bool uses_time;
	bool uses_vertex_time;
	bool uses_fragment_time;
	bool writes_modelview_or_projection;
	bool uses_world_coordinates;
	bool uses_tangent;
	bool writes_tangent;
	bool uses_color;
	bool uses_uv;
	bool uses_uv2;
	bool uses_custom0;
	bool uses_custom1;
	bool uses_custom2;
	bool uses_custom3;
	bool uses_bones;
	bool uses_weights;

	uint64_t vertex_input_mask;

	virtual void set_code(const String &in_Code);
	virtual bool is_animated() const;
	virtual bool casts_shadows() const;
	virtual RenderingSystemTypes::ShaderNativeSourceCode get_native_source_code() const;

	SceneShaderData();
	virtual ~SceneShaderData();
};

ShaderData *_create_scene_shader_func();

struct SceneMaterialData : public MaterialData {
	SceneShaderData *shader_data = nullptr;
	uint64_t last_pass = 0;
	uint32_t index = 0;
	RID next_pass;
	uint8_t priority = 0;
	virtual void set_render_priority(int in_priority);
	virtual void set_next_pass(RID in_pass);
	virtual void update_parameters(const HashMap<StringName, Variant> &in_parameters, bool in_uniform_dirty, bool in_textures_dirty);
	virtual void bind_uniforms();
	virtual ~SceneMaterialData();
};

MaterialData *_create_scene_material_func(ShaderData *in_shader);

/* Particle Shader */

enum {
	PARTICLES_MAX_USERDATAS = 6
};

struct ParticlesShaderData : public ShaderData {
	// All these members are (re)initialized in `set_code`.
	// Make sure to add the init to `set_code` whenever adding new members.

	bool valid;
	RID version;

	Vector<ShaderCompiler::GeneratedCode::Texture> texture_uniforms;

	Vector<uint32_t> ubo_offsets;
	uint32_t ubo_size;

	String code;

	bool uses_collision;
	bool uses_time;

	bool userdatas_used[PARTICLES_MAX_USERDATAS] = {};
	uint32_t userdata_count;

	virtual void set_code(const String &in_Code);
	virtual bool is_animated() const;
	virtual bool casts_shadows() const;
	virtual RenderingSystemTypes::ShaderNativeSourceCode get_native_source_code() const;

	ParticlesShaderData() {}
	virtual ~ParticlesShaderData();
};

ShaderData *_create_particles_shader_func();

struct ParticleProcessMaterialData : public MaterialData {
	ParticlesShaderData *shader_data = nullptr;
	RID uniform_set;

	virtual void set_render_priority(int in_priority) {}
	virtual void set_next_pass(RID in_pass) {}
	virtual void update_parameters(const HashMap<StringName, Variant> &in_parameters, bool in_uniform_dirty, bool in_textures_dirty);
	virtual void bind_uniforms();
	virtual ~ParticleProcessMaterialData();
};

MaterialData *_create_particles_material_func(ShaderData *in_shader);

/* Texture Blit Shader */

struct TexBlitShaderData : public ShaderData {
	enum BlendMode { // Used internally.
		BLEND_MODE_MIX,
		BLEND_MODE_ADD,
		BLEND_MODE_SUB,
		BLEND_MODE_MUL,
		BLEND_MODE_DISABLED,
		BLEND_MODE_PREMULTIPLIED_ALPHA,
	};

	bool valid;
	RID version;

	Vector<ShaderCompiler::GeneratedCode::Texture> texture_uniforms;

	Vector<uint32_t> ubo_offsets;
	uint32_t ubo_size;

	String code;

	BlendMode blend_mode;

	virtual void set_code(const String &in_code_arg);
	virtual bool is_animated() const;
	virtual bool casts_shadows() const;
	virtual RenderingSystemTypes::ShaderNativeSourceCode get_native_source_code() const;

	TexBlitShaderData();
	virtual ~TexBlitShaderData();
};

ShaderData *_create_tex_blit_shader_func();

struct TexBlitMaterialData : public MaterialData {
	TexBlitShaderData *shader_data = nullptr;

	virtual void set_render_priority(int in_priority) {}
	virtual void set_next_pass(RID in_pass) {}
	virtual void update_parameters(const HashMap<StringName, Variant> &in_parameters, bool in_uniform_dirty, bool in_textures_dirty);
	virtual void bind_uniforms();
	virtual ~TexBlitMaterialData();
};

MaterialData *_create_tex_blit_material_func(ShaderData *in_shader);

/* Global shader uniform structs */
struct GlobalShaderUniforms {
	enum {
		BUFFER_DIRTY_REGION_SIZE = 1024, // Minimum supported width by OpenGL 3.3. Do not change.
		TEXTURE_WIDTH = BUFFER_DIRTY_REGION_SIZE,
		TEXTURE_WIDTH_SHIFT = 10,
	};
	struct Variable {
		HashSet<RID> texture_materials; // materials using this

		RenderingSystemEnums::GlobalShaderParameterType type;
		Variant value;
		Variant override;
		int32_t buffer_index; //for vectors
		int32_t buffer_elements; //for vectors
	};

	HashMap<StringName, Variable> variables;

	struct Value {
		float x;
		float y;
		float z;
		float w;
	};

	struct ValueInt {
		int32_t x;
		int32_t y;
		int32_t z;
		int32_t w;
	};

	struct ValueUInt {
		uint32_t x;
		uint32_t y;
		uint32_t z;
		uint32_t w;
	};

	struct ValueUsage {
		uint32_t elements = 0;
	};

	List<RID> materials_using_buffer;
	List<RID> materials_using_texture;

	GLuint texture = GLuint(0);
	Value *buffer_values = nullptr;
	ValueUsage *buffer_usage = nullptr;
	bool *buffer_dirty_regions = nullptr;
	uint32_t buffer_dirty_region_count = 0;

	uint32_t buffer_size;

	bool must_update_texture_materials = false;
	bool must_update_buffer_materials = false;

	HashMap<RID, int32_t> instance_buffer_pos;
};

class MaterialStorage : public RendererMaterialStorage {
private:
	friend struct MaterialData;
	static MaterialStorage *singleton;

	/* GLOBAL SHADER UNIFORM API */

	GlobalShaderUniforms global_shader_uniforms;

	int32_t _global_shader_uniform_allocate(uint32_t in_elements);
	void _global_shader_uniform_store_in_buffer(int32_t in_index, RenderingSystemEnums::GlobalShaderParameterType in_type_arg, const Variant &in_value);
	void _global_shader_uniform_mark_buffer_dirty(int32_t in_index, int32_t in_elements);

	/* SHADER API */

	ShaderDataRequestFunction shader_data_request_func[RenderingSystemEnums::SHADER_MAX];
	mutable RID_Owner<Shader, true> shader_owner;

	/* MATERIAL API */
	MaterialDataRequestFunction material_data_request_func[RenderingSystemEnums::SHADER_MAX];
	mutable RID_Owner<Material, true> material_owner;

	SelfList<Material>::List material_update_list;
	HashSet<RID> dummy_embedded_set;

public:
	static MaterialStorage *get_singleton();

	MaterialStorage();
	virtual ~MaterialStorage();

	// Lets each shader send one waiting version to the compiler without blocking a frame.
	void warm_shaders();

	static _FORCE_INLINE_ void store_transform(const Transform3D &in_mtx, float *in_array) {
		in_array[0] = in_mtx.basis.rows[0][0];
		in_array[1] = in_mtx.basis.rows[1][0];
		in_array[2] = in_mtx.basis.rows[2][0];
		in_array[3] = 0;
		in_array[4] = in_mtx.basis.rows[0][1];
		in_array[5] = in_mtx.basis.rows[1][1];
		in_array[6] = in_mtx.basis.rows[2][1];
		in_array[7] = 0;
		in_array[8] = in_mtx.basis.rows[0][2];
		in_array[9] = in_mtx.basis.rows[1][2];
		in_array[10] = in_mtx.basis.rows[2][2];
		in_array[11] = 0;
		in_array[12] = in_mtx.origin.x;
		in_array[13] = in_mtx.origin.y;
		in_array[14] = in_mtx.origin.z;
		in_array[15] = 1;
	}

	static _FORCE_INLINE_ void store_transform_3x3(const Basis &in_mtx, float *in_array) {
		in_array[0] = in_mtx.rows[0][0];
		in_array[1] = in_mtx.rows[1][0];
		in_array[2] = in_mtx.rows[2][0];
		in_array[3] = 0;
		in_array[4] = in_mtx.rows[0][1];
		in_array[5] = in_mtx.rows[1][1];
		in_array[6] = in_mtx.rows[2][1];
		in_array[7] = 0;
		in_array[8] = in_mtx.rows[0][2];
		in_array[9] = in_mtx.rows[1][2];
		in_array[10] = in_mtx.rows[2][2];
		in_array[11] = 0;
	}

	static _FORCE_INLINE_ void store_camera(const Projection &in_mtx, float *in_array) {
		for (int i = 0; i < 4; i++) {
			for (int j = 0; j < 4; j++) {
				in_array[i * 4 + j] = in_mtx.columns[i][j];
			}
		}
	}

	struct Shaders {
		CanvasShaderGLES3 canvas_shader;
		SkyShaderGLES3 sky_shader;
		SceneShaderGLES3 scene_shader;
		ParticlesShaderGLES3 particles_process_shader;
		TexBlitShaderGLES3 tex_blit_shader;

		ShaderCompiler compiler_canvas;
		ShaderCompiler compiler_scene;
		ShaderCompiler compiler_particles;
		ShaderCompiler compiler_sky;
		ShaderCompiler compiler_tex_blit;
	} shaders;

	/* GLOBAL SHADER UNIFORM API */

	void _update_global_shader_uniforms();

	virtual void global_shader_parameter_add(const StringName &in_name_arg, RenderingSystemEnums::GlobalShaderParameterType in_type_arg, const Variant &in_value) override;
	virtual void global_shader_parameter_remove(const StringName &in_name_arg) override;
	virtual Vector<StringName> global_shader_parameter_get_list() const override;

	virtual void global_shader_parameter_set(const StringName &in_name_arg, const Variant &in_value) override;
	virtual void global_shader_parameter_set_override(const StringName &in_name_arg, const Variant &in_value) override;
	virtual Variant global_shader_parameter_get(const StringName &in_name_arg) const override;
	virtual RenderingSystemEnums::GlobalShaderParameterType global_shader_parameter_get_type(const StringName &in_name_arg) const override;
	RenderingSystemEnums::GlobalShaderParameterType global_shader_parameter_get_type_internal(const StringName &in_name_arg) const;

	virtual void global_shader_parameters_load_settings(bool in_load_textures = true) override;
	virtual void global_shader_parameters_clear() override;

	virtual int32_t global_shader_parameters_instance_allocate(RID in_instance) override;
	virtual void global_shader_parameters_instance_free(RID in_instance) override;
	virtual void global_shader_parameters_instance_update(RID in_instance, int in_index, const Variant &in_value, int in_flags_count = 0) override;

	GLuint global_shader_parameters_get_texture() const;

	/* SHADER API */

	Shader *get_shader(RID in_rid) { return shader_owner.get_or_null(in_rid); }
	bool owns_shader(RID in_rid) { return shader_owner.owns(in_rid); }

	void _shader_make_dirty(Shader *in_shader);

	virtual RID shader_allocate() override;
	virtual void shader_initialize(RID in_rid, bool in_embedded = true) override;
	virtual void shader_free(RID in_rid) override;

	virtual void shader_set_code(RID in_shader, const String &in_code_arg) override;
	virtual void shader_set_path_hint(RID in_shader, const String &in_path) override;
	virtual String shader_get_code(RID in_shader) const override;
	virtual void get_shader_parameter_list(RID in_shader, List<PropertyInfo> *in_param_list) const override;

	virtual void shader_set_default_texture_parameter(RID in_shader, const StringName &in_name_arg, RID in_texture, int in_index) override;
	virtual RID shader_get_default_texture_parameter(RID in_shader, const StringName &in_name_arg, int in_index) const override;
	virtual Variant shader_get_parameter_default(RID in_shader, const StringName &in_name_arg) const override;

	virtual RenderingSystemTypes::ShaderNativeSourceCode shader_get_native_source_code(RID in_shader) const override;
	virtual void shader_embedded_set_lock() override {}
	virtual const HashSet<RID> &shader_embedded_set_get() const override { return dummy_embedded_set; }
	virtual void shader_embedded_set_unlock() override {}

	/* MATERIAL API */

	Material *get_material(RID in_rid) { return material_owner.get_or_null(in_rid); }
	bool owns_material(RID in_rid) { return material_owner.owns(in_rid); }

	void _material_queue_update(Material *material, bool in_uniform, bool in_texture);
	void _update_queued_materials();

	virtual RID material_allocate() override;
	virtual void material_initialize(RID in_rid) override;
	virtual void material_free(RID in_rid) override;

	virtual void material_set_shader(RID in_material, RID in_shader) override;

	virtual void material_set_param(RID in_material, const StringName &in_param, const Variant &in_value) override;
	virtual Variant material_get_param(RID in_material, const StringName &in_param) const override;

	virtual void material_set_next_pass(RID in_material, RID in_next_material) override;
	virtual void material_set_render_priority(RID in_material, int priority) override;

	virtual bool material_is_animated(RID in_material) override;
	virtual bool material_casts_shadows(RID in_material) override;
	virtual RenderingSystemEnums::CullMode material_get_cull_mode(RID in_material) const override;

	virtual void material_get_instance_shader_parameters(RID in_material, List<InstanceShaderParam> *out_parameters) override;

	virtual void material_update_dependency(RID in_material, DependencyTracker *in_instance) override;

	_FORCE_INLINE_ uint32_t material_get_shader_id(RID in_material) {
		Material *material = material_owner.get_or_null(in_material);
		return material->shader_id;
	}

	_FORCE_INLINE_ MaterialData *material_get_data(RID in_material, RenderingSystemEnums::ShaderMode in_shader_mode) {
		Material *material = material_owner.get_or_null(in_material);
		if (!material || material->shader_mode != in_shader_mode) {
			return nullptr;
		} else {
			return material->data;
		}
	}
};

} // namespace GLES3

#endif // GLES3_ENABLED
