/**************************************************************************/
/*  material_storage.h                                                    */

#pragma once

#include "core/containers/rid_owner.h"
#include "core/containers/self_list.h"
#include "systems/rendering/renderer_rendering_device/pipeline_cache_rendering_device.h"
#include "systems/rendering/renderer_rendering_device/storage_rendering_device/texture_storage.h"
#include "systems/rendering/rendering_system_types.h"
#include "systems/rendering/shader_compiler.h"
#include "systems/rendering/shader_language.h"
#include "systems/rendering/storage/material_storage.h"
#include "systems/rendering/storage/utilities.h"

struct Projection;

namespace RendererRD {

class MaterialStorage : public RendererMaterialStorage {
public:
	enum ShaderType {
		SHADER_TYPE_2D,
		SHADER_TYPE_3D,
		SHADER_TYPE_PARTICLES,
		SHADER_TYPE_SKY,
		SHADER_TYPE_FOG,
		SHADER_TYPE_TEXTURE_BLIT,
		SHADER_TYPE_MAX
	};

	struct ShaderData {
		enum BlendMode {
			BLEND_MODE_MIX,
			BLEND_MODE_ADD,
			BLEND_MODE_SUB,
			BLEND_MODE_MUL,
			BLEND_MODE_ALPHA_TO_COVERAGE,
			BLEND_MODE_PREMULTIPLIED_ALPHA,
			BLEND_MODE_DISABLED
		};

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
		virtual RenderingSystemTypes::ShaderNativeSourceCode get_native_source_code() const = 0;
		virtual Pair<ShaderRD *, RID> get_native_shader_and_version() const = 0;

		virtual ~ShaderData() {}

		static RenderingDevice::PipelineColorBlendState::Attachment blend_mode_to_blend_attachment(BlendMode in_mode);
		static bool blend_mode_uses_blend_alpha(BlendMode in_mode);
	};

	struct MaterialData {
		Vector<RendererRD::TextureStorage::RenderTarget *> render_target_cache;
		void update_uniform_buffer(const HashMap<StringName, ShaderLanguage::ShaderNode::Uniform> &in_uniforms, const uint32_t *in_uniform_offsets, const HashMap<StringName, Variant> &in_parameters, uint8_t *in_buffer_arg, uint32_t in_buffer_size, bool in_use_linear_color);
		void update_textures(const HashMap<StringName, Variant> &in_parameters, const HashMap<StringName, HashMap<int, RID>> &in_default_textures, const Vector<ShaderCompiler::GeneratedCode::Texture> &in_texture_uniforms, RID *in_textures, bool in_use_linear_color, bool in_3d_material);
		void set_as_used();
		RID get_default_texture_id(ShaderLanguage::DataType in_type_arg, ShaderLanguage::ShaderNode::Uniform::Hint in_hint);

		virtual void set_render_priority(int in_priority) = 0;
		virtual void set_next_pass(RID in_pass) = 0;
		virtual bool update_parameters(const HashMap<StringName, Variant> &in_parameters, bool in_uniform_dirty, bool in_textures_dirty) = 0;
		virtual ~MaterialData();

		//to be used internally by update_parameters, in the most common configuration of material parameters
		bool update_parameters_uniform_set(const HashMap<StringName, Variant> &in_parameters, bool in_uniform_dirty, bool in_textures_dirty, const HashMap<StringName, ShaderLanguage::ShaderNode::Uniform> &in_uniforms, const uint32_t *in_uniform_offsets, const Vector<ShaderCompiler::GeneratedCode::Texture> &in_texture_uniforms, const HashMap<StringName, HashMap<int, RID>> &in_default_texture_params, uint32_t in_ubo_size, RID &out_uniform_set, RID in_shader, uint32_t in_shader_uniform_set, bool in_use_linear_color, bool in_3d_material);
		void free_parameters_uniform_set(RID in_uniform_set);
		RID material_feedback_rid;

	private:
		friend class MaterialStorage;

		RID self;
		List<RID>::Element *global_buffer_E = nullptr;
		List<RID>::Element *global_texture_E = nullptr;
		uint64_t global_textures_pass = 0;
		HashMap<StringName, uint64_t> used_global_textures;

		//internally by update_parameters_uniform_set
		Vector<uint8_t> ubo_data[2]; // 0: linear buffer; 1: sRGB buffer.
		RID uniform_buffer[2]; // 0: linear buffer; 1: sRGB buffer.
		Vector<RID> texture_cache;
	};

	struct Samplers {
		RID rids[RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_MAX][RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_MAX];
		float mipmap_bias = 0.0f;
		bool use_nearest_mipmap_filter = false;
		int anisotropic_filtering_level = 2;

		_FORCE_INLINE_ RID get_sampler(RenderingSystemEnums::CanvasItemTextureFilter in_filter, RenderingSystemEnums::CanvasItemTextureRepeat in_repeat) const {
			return rids[in_filter][in_repeat];
		}

		template <typename Collection>
		void append_uniforms(Collection &in_uniforms, int in_first_index) const;
		bool is_valid() const;
		bool is_null() const;
	};

	/* Texture Blit Shader */

	struct TexBlitShaderData : public ShaderData {
		bool valid;
		RID version;

		PipelineCacheRD pipelines[4];
		Vector<ShaderCompiler::GeneratedCode::Texture> texture_uniforms;

		Vector<uint32_t> ubo_offsets;
		uint32_t ubo_size;

		String code;

		BlendMode blend_mode;

		virtual void set_code(const String &in_Code);
		virtual bool is_animated() const;
		virtual bool casts_shadows() const;
		virtual RenderingSystemTypes::ShaderNativeSourceCode get_native_source_code() const;
		virtual Pair<ShaderRD *, RID> get_native_shader_and_version() const;

		TexBlitShaderData();
		virtual ~TexBlitShaderData();
	};

	ShaderData *_create_tex_blit_shader_func();
	static MaterialStorage::ShaderData *_create_tex_blit_shader_funcs() {
		return get_singleton()->_create_tex_blit_shader_func();
	}

	struct TexBlitMaterialData : public MaterialData {
		TexBlitShaderData *shader_data = nullptr;
		RID uniform_set;
		bool uniform_set_updated;

		virtual void set_render_priority(int in_priority) {}
		virtual void set_next_pass(RID in_pass) {}
		virtual bool update_parameters(const HashMap<StringName, Variant> &in_parameters, bool in_uniform_dirty, bool in_textures_dirty);
		virtual ~TexBlitMaterialData();
	};

	MaterialData *_create_tex_blit_material_func(ShaderData *in_shader);
	static MaterialStorage::MaterialData *_create_tex_blit_material_funcs(MaterialStorage::ShaderData *in_shader) {
		return get_singleton()->_create_tex_blit_material_func(static_cast<TexBlitShaderData *>(in_shader));
	}

private:
	static MaterialStorage *singleton;

	/* Samplers */

	Samplers default_samplers;

	/* Buffers */

	RID quad_index_buffer;
	RID quad_index_array;

	/* GLOBAL SHADER UNIFORM API */

	struct GlobalShaderUniforms {
		enum {
			BUFFER_DIRTY_REGION_SIZE = 1024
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

		RID buffer;
		Value *buffer_values = nullptr;
		ValueUsage *buffer_usage = nullptr;
		bool *buffer_dirty_regions = nullptr;
		uint32_t buffer_dirty_region_count = 0;

		uint32_t buffer_size;

		bool must_update_texture_materials = false;
		bool must_update_buffer_materials = false;

		HashMap<RID, int32_t> instance_buffer_pos;
	} global_shader_uniforms;

	int32_t _global_shader_uniform_allocate(uint32_t in_elements);
	void _global_shader_uniform_store_in_buffer(int32_t in_index, RenderingSystemEnums::GlobalShaderParameterType in_type_arg, const Variant &in_value);
	void _global_shader_uniform_mark_buffer_dirty(int32_t in_index, int32_t in_elements);

	/* SHADER API */

	struct Material;

	struct Shader {
		Mutex *mutex = nullptr;
		ShaderData *data = nullptr;
		String code;
		String path_hint;
		ShaderType type;
		HashMap<StringName, HashMap<int, RID>> default_texture_parameter;
		HashSet<Material *> owners;
		bool embedded = false;
	};

	typedef ShaderData *(*ShaderDataRequestFunction)();
	ShaderDataRequestFunction shader_data_request_func[SHADER_TYPE_MAX];

	mutable RID_Owner<Shader, true> shader_owner;
	HashSet<RID> embedded_set;
	Mutex embedded_set_mutex;
	Shader *get_shader(RID in_rid) { return shader_owner.get_or_null(in_rid); }

	/* MATERIAL API */

	typedef MaterialData *(*MaterialDataRequestFunction)(ShaderData *);

	struct Material {
		RID self;
		MaterialData *data = nullptr;
		Shader *shader = nullptr;
		//shortcut to shader data and type
		ShaderType shader_type = SHADER_TYPE_MAX;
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

	MaterialDataRequestFunction material_data_request_func[SHADER_TYPE_MAX];
	mutable RID_Owner<Material, true> material_owner;
	Material *get_material(RID in_rid) { return material_owner.get_or_null(in_rid); }

	SelfList<Material>::List material_update_list;
	Mutex material_update_list_mutex;

	static void _material_uniform_set_erased(void *in_material);

public:
	static MaterialStorage *get_singleton();

	MaterialStorage();
	virtual ~MaterialStorage();

	bool free(RID in_rid);

	/* Helpers */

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

	static _FORCE_INLINE_ void store_basis_3x4(const Basis &in_mtx, float *in_array) {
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

	static _FORCE_INLINE_ void store_transform_transposed_3x4(const Transform3D &in_mtx, float *in_array) {
		in_array[0] = in_mtx.basis.rows[0][0];
		in_array[1] = in_mtx.basis.rows[0][1];
		in_array[2] = in_mtx.basis.rows[0][2];
		in_array[3] = in_mtx.origin.x;
		in_array[4] = in_mtx.basis.rows[1][0];
		in_array[5] = in_mtx.basis.rows[1][1];
		in_array[6] = in_mtx.basis.rows[1][2];
		in_array[7] = in_mtx.origin.y;
		in_array[8] = in_mtx.basis.rows[2][0];
		in_array[9] = in_mtx.basis.rows[2][1];
		in_array[10] = in_mtx.basis.rows[2][2];
		in_array[11] = in_mtx.origin.z;
	}

	static _FORCE_INLINE_ void store_camera(const Projection &in_mtx, float *in_array) {
		for (int i = 0; i < 4; i++) {
			for (int j = 0; j < 4; j++) {
				in_array[i * 4 + j] = in_mtx.columns[i][j];
			}
		}
	}

	static _FORCE_INLINE_ void store_soft_shadow_kernel(const float *in_kernel, float *in_array) {
		for (int i = 0; i < 128; i++) {
			in_array[i] = in_kernel[i];
		}
	}

	// http://andrewthall.org/papers/df64_qf128.pdf
#ifdef REAL_T_IS_DOUBLE
	static _FORCE_INLINE_ void split_double(double a, float *a_hi, float *a_lo) {
		const double SPLITTER = (1 << 29) + 1;
		double t = a * SPLITTER;
		double t_hi = t - (t - a);
		double t_lo = a - t_hi;
		*a_hi = (float)t_hi;
		*a_lo = (float)t_lo;
	}
#endif

	/* Samplers */

	Samplers samplers_rd_allocate(float in_mipmap_bias = 0.0f, RenderingSystemEnums::ViewportAnisotropicFiltering anisotropic_filtering_level = RenderingSystemEnums::ViewportAnisotropicFiltering::VIEWPORT_ANISOTROPY_4X) const;
	void samplers_rd_free(Samplers &in_samplers) const;

	_FORCE_INLINE_ RID sampler_rd_get_default(RenderingSystemEnums::CanvasItemTextureFilter in_filter, RenderingSystemEnums::CanvasItemTextureRepeat in_repeat) {
		return default_samplers.get_sampler(in_filter, in_repeat);
	}

	_FORCE_INLINE_ const Samplers &samplers_rd_get_default() const {
		return default_samplers;
	}

	/* Buffers */

	RID get_quad_index_array() { return quad_index_array; }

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

	RID global_shader_uniforms_get_storage_buffer() const;

	/* SHADER API */

	bool owns_shader(RID in_rid) { return shader_owner.owns(in_rid); }

	virtual RID shader_allocate() override;
	virtual void shader_initialize(RID in_shader, bool in_embedded = true) override;
	virtual void shader_free(RID in_rid) override;

	virtual void shader_set_code(RID in_shader, const String &in_code_arg) override;
	virtual void shader_set_path_hint(RID in_shader, const String &in_path) override;
	virtual String shader_get_code(RID in_shader) const override;
	virtual void get_shader_parameter_list(RID in_shader, List<PropertyInfo> *in_param_list) const override;

	virtual void shader_set_default_texture_parameter(RID in_shader, const StringName &in_name_arg, RID in_texture, int in_index) override;
	virtual RID shader_get_default_texture_parameter(RID in_shader, const StringName &in_name_arg, int in_index) const override;
	virtual Variant shader_get_parameter_default(RID in_shader, const StringName &in_param) const override;
	void shader_set_data_request_function(ShaderType in_shader_type, ShaderDataRequestFunction in_function);
	ShaderData *shader_get_data(RID in_shader) const;

	virtual RenderingSystemTypes::ShaderNativeSourceCode shader_get_native_source_code(RID in_shader) const override;
	virtual void shader_embedded_set_lock() override;
	virtual const HashSet<RID> &shader_embedded_set_get() const override;
	virtual void shader_embedded_set_unlock() override;

	/* MATERIAL API */

	bool owns_material(RID in_rid) { return material_owner.owns(in_rid); }

	void _material_queue_update(Material *material, bool in_uniform, bool in_texture);
	void _update_queued_materials();

	virtual RID material_allocate() override;
	virtual void material_initialize(RID in_material) override;
	virtual void material_free(RID in_rid) override;

	virtual void material_set_shader(RID in_material, RID in_shader) override;
	ShaderData *material_get_shader_data(RID in_material);

	virtual void material_set_param(RID in_material, const StringName &in_param, const Variant &in_value) override;
	virtual Variant material_get_param(RID in_material, const StringName &in_param) const override;

	virtual void material_set_next_pass(RID in_material, RID in_next_material) override;
	virtual void material_set_render_priority(RID in_material, int priority) override;

	virtual bool material_is_animated(RID in_material) override;
	virtual bool material_casts_shadows(RID in_material) override;
	virtual RenderingSystemEnums::CullMode material_get_cull_mode(RID in_material) const override;

	virtual void material_get_instance_shader_parameters(RID in_material, List<InstanceShaderParam> *out_parameters) override;

	virtual void material_update_dependency(RID in_material, DependencyTracker *in_instance) override;

	void material_set_data_request_function(ShaderType in_shader_type, MaterialDataRequestFunction in_function);
	MaterialDataRequestFunction material_get_data_request_function(ShaderType in_shader_type);

	_FORCE_INLINE_ uint32_t material_get_shader_id(RID in_material) {
		Material *material = material_owner.get_or_null(in_material);
		return material->shader_id;
	}

	_FORCE_INLINE_ MaterialData *material_get_data(RID in_material, ShaderType in_shader_type) {
		Material *material = material_owner.get_or_null(in_material);
		if (!material || material->shader_type != in_shader_type) {
			return nullptr;
		} else {
			return material->data;
		}
	}

	_FORCE_INLINE_ uint32_t num_materials() const {
		return material_owner.get_rid_count();
	}
};

} // namespace RendererRD
