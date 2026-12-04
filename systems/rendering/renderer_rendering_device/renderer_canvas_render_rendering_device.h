/**************************************************************************/
/*  renderer_canvas_render_rendering_device.h                                           */

#pragma once

#include "core/containers/lru.h"
#include "systems/rendering/multi_uma_buffer.h"
#include "systems/rendering/renderer_canvas_render.h"
#include "systems/rendering/renderer_rendering_device/pipeline_hash_map_rendering_device.h"
#include "systems/rendering/renderer_rendering_device/shaders/canvas.glsl.gen.h"
#include "systems/rendering/renderer_rendering_device/shaders/canvas_occlusion.glsl.gen.h"
#include "systems/rendering/renderer_rendering_device/storage_rendering_device/material_storage.h"
#include "systems/rendering/rendering_device.h"
#include "systems/rendering/rendering_system_types.h"
#include "systems/rendering/shader_compiler.h"

class RendererCanvasRenderRD : public RendererCanvasRender {
	enum {
		BASE_UNIFORM_SET = 0,
		MATERIAL_UNIFORM_SET = 1,
		TRANSFORMS_UNIFORM_SET = 2,
		BATCH_UNIFORM_SET = 3,
	};

	const int SAMPLERS_BINDING_FIRST_INDEX = 10;
	// The size of the ring buffer to store GPU buffers. Triple-buffering the max expected frames in flight.
	static const uint32_t BATCH_DATA_BUFFER_COUNT = 3;

	enum ShaderVariant {
		SHADER_VARIANT_QUAD,
		SHADER_VARIANT_NINEPATCH,
		SHADER_VARIANT_PRIMITIVE,
		SHADER_VARIANT_PRIMITIVE_POINTS,
		SHADER_VARIANT_ATTRIBUTES,
		SHADER_VARIANT_ATTRIBUTES_POINTS,
		SHADER_VARIANT_MAX
	};

	enum {
		INSTANCE_FLAGS_LIGHT_COUNT_SHIFT = 0, // 4 bits for light count.

		INSTANCE_FLAGS_CLIP_RECT_UV = (1 << 4),
		INSTANCE_FLAGS_TRANSPOSE_RECT = (1 << 5),

		INSTANCE_FLAGS_NINEPACH_DRAW_CENTER = (1 << 8),
		INSTANCE_FLAGS_NINEPATCH_H_MODE_SHIFT = 9,
		INSTANCE_FLAGS_NINEPATCH_V_MODE_SHIFT = 11,

		INSTANCE_FLAGS_SHADOW_MASKED_SHIFT = 13, // 16 bits.
	};

	enum {
		BATCH_FLAGS_INSTANCING_MASK = 0x7F,
		BATCH_FLAGS_INSTANCING_HAS_COLORS = (1 << 7),
		BATCH_FLAGS_INSTANCING_HAS_CUSTOM_DATA = (1 << 8),

		BATCH_FLAGS_DEFAULT_NORMAL_MAP_USED = (1 << 9),
		BATCH_FLAGS_DEFAULT_SPECULAR_MAP_USED = (1 << 10),
	};

	enum {
		CANVAS_FLAGS_CONVERT_ATTRIBUTES_TO_LINEAR = (1 << 0),
	};

	enum {
		LIGHT_FLAGS_TEXTURE_MASK = 0xFFFF,
		LIGHT_FLAGS_BLEND_SHIFT = 16,
		LIGHT_FLAGS_BLEND_MASK = (3 << 16),
		LIGHT_FLAGS_BLEND_MODE_ADD = (0 << 16),
		LIGHT_FLAGS_BLEND_MODE_SUB = (1 << 16),
		LIGHT_FLAGS_BLEND_MODE_MIX = (2 << 16),
		LIGHT_FLAGS_BLEND_MODE_MASK = (3 << 16),
		LIGHT_FLAGS_HAS_SHADOW = (1 << 20),
		LIGHT_FLAGS_FILTER_SHIFT = 22

	};

	enum {
		MAX_RENDER_ITEMS = 256 * 1024,
		MAX_LIGHT_TEXTURES = 1024,
		MAX_LIGHTS_PER_ITEM = 16,
		MAX_LIGHTS_PER_RENDER = 256,
	};

	/****************/
	/**** SHADER ****/
	/****************/

	struct ShaderSpecialization {
		union {
			uint32_t packed_0;

			struct {
				uint32_t use_lighting : 1;
				uint32_t use_msdf : 1;
				uint32_t use_lcd : 1;
			};
		};
	};

	struct PipelineKey {
		ShaderVariant variant = SHADER_VARIANT_MAX;
		RenderingDevice::FramebufferFormatID framebuffer_format_id = RenderingDevice::INVALID_FORMAT_ID;
		RenderingDevice::VertexFormatID vertex_format_id = RenderingDevice::INVALID_ID;
		RenderingDevice::RenderPrimitive render_primitive = RenderingDevice::RENDER_PRIMITIVE_MAX;
		ShaderSpecialization shader_specialization = {};
		uint32_t lcd_blend = 0;
		uint32_t ubershader = 0;

		uint32_t hash() const {
			uint32_t h = hash_murmur3_one_32(variant);
			h = hash_murmur3_one_32(framebuffer_format_id, h);
			h = hash_murmur3_one_64((uint64_t)vertex_format_id, h);
			h = hash_murmur3_one_32(render_primitive, h);
			h = hash_murmur3_one_32(shader_specialization.packed_0, h);
			h = hash_murmur3_one_32(lcd_blend, h);
			h = hash_murmur3_one_32(ubershader, h);
			return hash_fmix32(h);
		}
	};

	struct CanvasShaderData : public RendererRD::MaterialStorage::ShaderData {
		Vector<ShaderCompiler::GeneratedCode::Texture> texture_uniforms;
		int blend_mode = 0;

		Vector<uint32_t> ubo_offsets;
		uint32_t ubo_size = 0;

		String code;
		RID version;
		PipelineHashMapRD<PipelineKey, CanvasShaderData, void (CanvasShaderData::*)(PipelineKey)> pipeline_hash_map;

		static const uint32_t VERTEX_INPUT_MASKS_SIZE = SHADER_VARIANT_MAX * 2;
		std::atomic<uint64_t> vertex_input_masks[VERTEX_INPUT_MASKS_SIZE] = {};

		bool uses_screen_texture = false;
		bool uses_screen_texture_mipmaps = false;
		bool uses_sdf = false;
		bool uses_time = false;

		void _clear_vertex_input_mask_cache();
		void _create_pipeline(PipelineKey in_pipeline_key);
		virtual void set_code(const String &in_Code);
		virtual bool is_animated() const;
		virtual bool casts_shadows() const;
		virtual RenderingSystemTypes::ShaderNativeSourceCode get_native_source_code() const;
		virtual Pair<ShaderRD *, RID> get_native_shader_and_version() const;
		RID get_shader(ShaderVariant in_shader_variant, bool in_ubershader) const;
		uint64_t get_vertex_input_mask(ShaderVariant in_shader_variant, bool in_ubershader);
		bool is_valid() const;

		CanvasShaderData();
		virtual ~CanvasShaderData();
	};

	struct {
		// Data must be guaranteed to be erased before the rest on the destructor.
		CanvasShaderData *default_version_data = nullptr;
		CanvasShaderRD canvas_shader;
		RID default_version_rd_shader;
		RID quad_index_buffer;
		RID quad_index_array;
		RenderingDevice::VertexFormatID quad_vertex_format_id;
		RenderingDevice::VertexFormatID primitive_vertex_format_id;
		ShaderCompiler compiler;
		uint32_t pipeline_compilations[RenderingSystemEnums::PIPELINE_SOURCE_MAX] = {};
		Mutex mutex;
	} shader;

	RendererRD::MaterialStorage::ShaderData *_create_shader_func();
	static RendererRD::MaterialStorage::ShaderData *_create_shader_funcs() {
		return static_cast<RendererCanvasRenderRD *>(singleton)->_create_shader_func();
	}

	struct CanvasMaterialData : public RendererRD::MaterialStorage::MaterialData {
		CanvasShaderData *shader_data = nullptr;
		RID uniform_set;
		RID uniform_set_srgb;

		virtual void set_render_priority(int in_priority) {}
		virtual void set_next_pass(RID in_pass) {}
		virtual bool update_parameters(const HashMap<StringName, Variant> &in_parameters, bool in_uniform_dirty, bool in_textures_dirty);
		virtual ~CanvasMaterialData();
	};

	RendererRD::MaterialStorage::MaterialData *_create_material_func(CanvasShaderData *in_shader);
	static RendererRD::MaterialStorage::MaterialData *_create_material_funcs(RendererRD::MaterialStorage::ShaderData *in_shader) {
		return static_cast<RendererCanvasRenderRD *>(singleton)->_create_material_func(static_cast<CanvasShaderData *>(in_shader));
	}

	/**************************/
	/**** CANVAS TEXTURES *****/
	/**************************/

	struct {
		RenderingSystemEnums::CanvasItemTextureFilter default_filter;
		RenderingSystemEnums::CanvasItemTextureRepeat default_repeat;
	} default_samplers;

	/******************/
	/**** POLYGONS ****/
	/******************/

	struct PolygonBuffers {
		RenderingDevice::VertexFormatID vertex_format_id;
		RID vertex_buffer;
		RID vertex_array;
		RID index_buffer;
		RID indices;
		uint32_t primitive_count = 0;
	};

	struct {
		HashMap<PolygonID, PolygonBuffers> polygons;
		PolygonID last_id;
	} polygon_buffers;

	/********************/
	/**** PRIMITIVES ****/
	/********************/

	struct {
		RID index_array[4];
	} primitive_arrays;

	/*******************/
	/**** MATERIALS ****/
	/*******************/

	/******************/
	/**** LIGHTING ****/
	/******************/

	struct CanvasLight {
		RID texture;
		struct {
			bool enabled = false;
			float z_far;
			float y_offset;
			Transform2D directional_xform;
		} shadow;
	};

	RID_Owner<CanvasLight> canvas_light_owner;

	struct PositionalShadowRenderPushConstant {
		float modelview[8];
		float rotation[4];
		float direction[2];
		float z_far;
		uint32_t pad;
		float z_near;
		uint32_t cull_mode;
		float pad2[2];
	};

	struct ShadowRenderPushConstant {
		float projection[16];
		float modelview[8];
		float direction[2];
		float z_far;
		uint32_t cull_mode;
	};

	struct OccluderPolygon {
		RenderingSystemEnums::CanvasOccluderPolygonCullMode cull_mode;
		int line_point_count;
		RID vertex_buffer;
		RID vertex_array;
		RID index_buffer;
		RID index_array;

		int sdf_point_count;
		int sdf_index_count;
		RID sdf_vertex_buffer;
		RID sdf_vertex_array;
		RID sdf_index_buffer;
		RID sdf_index_array;
		bool sdf_is_lines;
	};

	struct LightUniform {
		float matrix[8]; //light to texture coordinate matrix
		float shadow_matrix[8]; //light to shadow coordinate matrix
		float color[4];

		uint8_t shadow_color[4];
		uint32_t flags; //index to light texture
		float shadow_pixel_size;
		float height;

		float position[2];
		float shadow_z_far_inv;
		float shadow_y_ofs;

		float atlas_rect[4];
	};

	RID_Owner<OccluderPolygon> occluder_polygon_owner;

	enum ShadowRenderMode {
		SHADOW_RENDER_MODE_DIRECTIONAL_SHADOW,
		SHADOW_RENDER_MODE_POSITIONAL_SHADOW,
		SHADOW_RENDER_MODE_SDF,
	};

	enum {
		SHADOW_RENDER_SDF_TRIANGLES,
		SHADOW_RENDER_SDF_LINES,
	};

	struct {
		CanvasOcclusionShaderRD shader;
		RID shader_version;
		RID render_pipelines[2];
		RID sdf_render_pipelines[2];
		RenderingDevice::VertexFormatID vertex_format;
		RenderingDevice::VertexFormatID sdf_vertex_format;
		RenderingDevice::FramebufferFormatID framebuffer_format;
		RenderingDevice::FramebufferFormatID sdf_framebuffer_format;
	} shadow_render;

	/***************/
	/**** STATE ****/
	/***************/

	//state that does not vary across rendering all items

	struct InstanceData {
		float world[6];
		float ninepatch_pixel_size[2];
		union {
			//rect
			struct {
				float modulation[4];
				float ninepatch_margins[4];
				float dst_rect[4];
				float src_rect[4];
				float pad[2];
			};
			//primitive
			struct {
				float points[6]; // vec2 points[3]
				float uvs[6]; // vec2 points[3]
				uint32_t colors[6]; // colors encoded as half
			};
		};
		uint32_t flags;
		uint32_t instance_uniforms_ofs;
		uint32_t lights[4];
	};

	static_assert(sizeof(InstanceData) == 128, "2D instance data struct size must be 128 bytes");

	struct PushConstant {
		ShaderSpecialization shader_specialization;
		uint32_t specular_shininess;
		uint32_t batch_flags;
		uint32_t pad0;

		float msdf[2];
		float color_texture_pixel_size[2];
	};

	struct PushConstantAttributes {
		PushConstant base;

		float world[6];
		uint32_t flags;
		uint32_t instance_uniforms_ofs;
		float modulation[4];
		uint32_t lights[4];

		operator PushConstant &() {
			return base;
		}
	};

	// TextureState is used to determine when a new batch is required due to a change of texture state.
	struct TextureState {
		static const uint32_t FILTER_SHIFT = 0;
		static const uint32_t FILTER_BITS = 3;
		static const uint32_t FILTER_MASK = (1 << FILTER_BITS) - 1;
		static const uint32_t REPEAT_SHIFT = FILTER_BITS;
		static const uint32_t REPEAT_BITS = 2;
		static const uint32_t REPEAT_MASK = (1 << REPEAT_BITS) - 1;
		static const uint32_t TEXTURE_IS_DATA_SHIFT = REPEAT_SHIFT + REPEAT_BITS;
		static const uint32_t TEXTURE_IS_DATA_BITS = 1;
		static const uint32_t TEXTURE_IS_DATA_MASK = (1 << TEXTURE_IS_DATA_BITS) - 1;
		static const uint32_t LINEAR_COLORS_SHIFT = TEXTURE_IS_DATA_SHIFT + TEXTURE_IS_DATA_BITS;
		static const uint32_t LINEAR_COLORS_BITS = 1;
		static const uint32_t LINEAR_COLORS_MASK = (1 << LINEAR_COLORS_BITS) - 1;

		RID texture;
		uint32_t other = 0;

		TextureState() {}

		TextureState(RID in_texture, RenderingSystemEnums::CanvasItemTextureFilter in_base_filter, RenderingSystemEnums::CanvasItemTextureRepeat in_base_repeat, bool in_texture_is_data, bool in_use_linear_colors) {
			texture = in_texture;
			other = (((uint32_t)in_base_filter & FILTER_MASK) << FILTER_SHIFT) |
					(((uint32_t)in_base_repeat & REPEAT_MASK) << REPEAT_SHIFT) |
					(((uint32_t)in_texture_is_data & TEXTURE_IS_DATA_MASK) << TEXTURE_IS_DATA_SHIFT) |
					(((uint32_t)in_use_linear_colors & LINEAR_COLORS_MASK) << LINEAR_COLORS_SHIFT);
		}

		_ALWAYS_INLINE_ RenderingSystemEnums::CanvasItemTextureFilter texture_filter() const {
			return (RenderingSystemEnums::CanvasItemTextureFilter)((other >> FILTER_SHIFT) & FILTER_MASK);
		}

		_ALWAYS_INLINE_ RenderingSystemEnums::CanvasItemTextureRepeat texture_repeat() const {
			return (RenderingSystemEnums::CanvasItemTextureRepeat)((other >> REPEAT_SHIFT) & REPEAT_MASK);
		}

		_ALWAYS_INLINE_ bool linear_colors() const {
			return (other >> LINEAR_COLORS_SHIFT) & LINEAR_COLORS_MASK;
		}

		_ALWAYS_INLINE_ bool texture_is_data() const {
			return (other >> TEXTURE_IS_DATA_SHIFT) & TEXTURE_IS_DATA_MASK;
		}

		_ALWAYS_INLINE_ bool operator==(const TextureState &in_val) const {
			return (texture == in_val.texture) && (other == in_val.other);
		}

		_ALWAYS_INLINE_ bool operator!=(const TextureState &in_val) const {
			return (texture != in_val.texture) || (other != in_val.other);
		}

		_ALWAYS_INLINE_ bool is_valid() const { return texture.is_valid(); }
		_ALWAYS_INLINE_ bool is_null() const { return texture.is_null(); }

		uint32_t hash() const {
			uint32_t hash = hash_murmur3_one_64(texture.get_id());
			return hash_murmur3_one_32(other, hash);
		}
	};

	struct TextureInfo {
		TextureState state;
		RID diffuse;
		RID normal;
		RID specular;
		RID sampler;
		Vector2 texpixel_size;
		uint32_t specular_shininess = 0;
		uint32_t flags = 0;
	};

	/// A key used to uniquely identify a distinct BATCH_UNIFORM_SET
	struct RIDSetKey {
		TextureState state;

		RIDSetKey() {
		}

		RIDSetKey(TextureState in_state_arg) :
				state(in_state_arg) {
		}

		_ALWAYS_INLINE_ bool operator==(const RIDSetKey &in_val) const {
			return state == in_val.state;
		}

		_ALWAYS_INLINE_ bool operator!=(const RIDSetKey &in_val) const {
			return !(*this == in_val);
		}

		_ALWAYS_INLINE_ uint32_t hash() const {
			return state.hash();
		}
	};

	static void _before_evict(RendererCanvasRenderRD::RIDSetKey &in_key, RID &in_rid);
	static void _uniform_set_invalidation_callback(void *in_userdata);
	static void _canvas_texture_invalidation_callback(bool in_deleted, void *in_userdata);

	typedef LRUCache<RIDSetKey, RID, HashMapHasherDefault, HashMapComparatorDefault<RIDSetKey>, _before_evict> RIDCache;
	RIDCache rid_set_to_uniform_set;
	/// Maps a CanvasTexture to its associated uniform sets, which must
	/// be invalidated when the CanvasTexture is updated, such as changing the
	/// diffuse texture.
	HashMap<RID, TightLocalVector<RID>> canvas_texture_to_uniform_set;

	static constexpr uint32_t PUSH_DATA_INSTANCE_COUNT = 0x8000'0000; // Use high bit to indicate instance data comes from push_data.
	static constexpr uint32_t INSTANCE_COUNT_MASK = 0x7fff'ffff;

	struct Batch {
		/// First instance index into the instance buffer for this batch.
		uint32_t start = 0;
		/// Number of instances in this batch.
		uint32_t instance_count = 0;
		/// Resource ID of the instance buffer for this batch.
		RID instance_buffer; // UMA
		/// Push-constant payload for non-VAO draws.
		InstanceData push_data = {};

		TextureInfo *tex_info;

		Color modulate = Color(1.0, 1.0, 1.0, 1.0);
		float msdf_pix_range = 0.0;
		float msdf_outline = 0.0;

		Item *clip = nullptr;

		RID material;
		CanvasMaterialData *material_data = nullptr;

		const Item::Command *command = nullptr;
		Item::Command::Type command_type = Item::Command::TYPE_ANIMATION_SLICE; // Can default to any type that doesn't form a batch.
		ShaderVariant shader_variant = SHADER_VARIANT_QUAD;
		RenderingDevice::RenderPrimitive render_primitive = RenderingDevice::RENDER_PRIMITIVE_TRIANGLES;
		bool use_lighting = false;
		bool use_msdf = false;
		bool use_lcd = false;
		bool has_blend = false;

		// batch-specific data
		union {
			// TYPE_PRIMITIVE
			uint32_t primitive_points = 0;
			// TYPE_PARTICLES
			uint32_t mesh_instance_count;
		};
		uint32_t flags = 0;

		_FORCE_INLINE_ PushConstant push_constant() const {
			PushConstant pc;
			pc.specular_shininess = tex_info->specular_shininess;
			pc.batch_flags = tex_info->flags | flags;
			pc.pad0 = 0;

			pc.msdf[0] = msdf_pix_range;
			pc.msdf[1] = msdf_outline;
			pc.color_texture_pixel_size[0] = tex_info->texpixel_size.x;
			pc.color_texture_pixel_size[1] = tex_info->texpixel_size.y;
			return pc;
		}

		_FORCE_INLINE_ PushConstantAttributes push_constant_attributes() const {
			PushConstantAttributes pc;
			pc.base = push_constant();
			memcpy(pc.world, push_data.world, sizeof(pc.world));
			memcpy(pc.modulation, push_data.modulation, sizeof(pc.modulation));
			memcpy(pc.lights, push_data.lights, sizeof(pc.lights));
			pc.flags = push_data.flags;
			pc.instance_uniforms_ofs = push_data.instance_uniforms_ofs;
			return pc;
		}
	};

	HashMap<TextureState, TextureInfo, HashMapHasherDefault, HashMapComparatorDefault<TextureState>, PagedAllocator<HashMapElement<TextureState, TextureInfo>>> texture_info_map;

	struct State {
		//state buffer
		struct Buffer {
			float canvas_transform[16];
			float screen_transform[16];
			float canvas_normal_transform[16];
			float canvas_modulate[4];

			float screen_pixel_size[2];
			float time;
			uint32_t use_pixel_snap;

			float sdf_to_tex[4];
			float sdf_to_screen[2];
			float screen_to_sdf[2];

			uint32_t directional_light_count;
			float tex_to_sdf;
			float shadow_pixel_size;
			uint32_t flags;
		};

		LocalVector<Batch> canvas_instance_batches;
		uint32_t current_batch_index = 0;

		static_assert(std::is_trivially_destructible_v<InstanceData>);
		static_assert(std::is_trivially_constructible_v<InstanceData>);

		MultiUmaBuffer<1u> instance_buffers = MultiUmaBuffer<1u>("CANVAS_INSTANCE_DATA");
		/// A pointer to the current instance buffer retrieved from <c>instance_buffers</c>.
		InstanceData *instance_data = nullptr;
		/// The index of the next instance to be added to <c>instance_data</c>.
		uint32_t instance_data_index = 0;
		/// Save the previous instance data to allow us to append .
		InstanceData *prev_instance_data = nullptr;
		uint32_t prev_instance_data_index = 0;

		InstanceData intermediary_instance_data;

		uint32_t max_instances_per_buffer = 16384;
		uint32_t max_instance_buffer_size = 16384 * sizeof(InstanceData);

		Vector<RenderingDevice::Uniform> batch_texture_uniforms;
		RID current_batch_uniform_set;

		LightUniform *light_uniforms = nullptr;

		RID lights_storage_buffer;
		RID canvas_state_buffer;
		RID shadow_sampler;
		RID shadow_texture;
		RID shadow_depth_texture;
		RID shadow_fb;
		int shadow_texture_size = 2048;

		RID shadow_occluder_buffer;
		uint32_t shadow_occluder_buffer_size;
		RID shadow_ocluder_uniform_set;

		RID default_transforms_uniform_set;

		double time;

	} state;

	Item *items[MAX_RENDER_ITEMS];

	TextureInfo default_texture_info;

	bool using_directional_lights = false;
	RID default_canvas_texture;

	RID default_canvas_group_shader;
	RID default_canvas_group_material;
	RID default_clip_children_material;
	RID default_clip_children_shader;

	RenderingSystemEnums::CanvasItemTextureFilter default_filter = RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_LINEAR;
	RenderingSystemEnums::CanvasItemTextureRepeat default_repeat = RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED;

	RID _create_base_uniform_set(RID in_to_render_target, bool in_backbuffer);

	bool debug_redraw = false;
	Color debug_redraw_color;
	double debug_redraw_time = 1.0;

	// A structure to store cached render target information
	struct RenderTarget {
		// Current render target for the canvas.
		RID render_target;
		bool use_linear_colors = false;
	};

	inline RID _get_pipeline_specialization_or_ubershader(CanvasShaderData *in_shader_data, PipelineKey &out_pipeline_key, PushConstant &out_push_constant, RID in_mesh_instance = RID(), void *in_surface = nullptr, uint32_t in_surface_index = 0, RID *out_vertex_array = nullptr);
	void _render_batch_items(RenderTarget in_to_render_target, int in_item_count, const Transform2D &in_canvas_transform_inverse, Light *in_lights, bool &out_sdf_used, bool in_to_backbuffer = false, RenderingSystemTypes::RenderInfo *out_render_info = nullptr);
	void _record_item_commands(const Item *in_item, RenderTarget in_render_target, const Transform2D &in_base_transform, Item *&out_current_clip, Light *in_lights, bool &out_batch_broken, bool &out_sdf_used, Batch *&out_current_batch);
	void _render_batch(RenderingDevice::DrawListID in_draw_list, CanvasShaderData *in_shader_data, RenderingDevice::FramebufferFormatID in_framebuffer_format, Light *in_lights, const Batch *in_batch, RenderingSystemTypes::RenderInfo *out_render_info = nullptr);
	void _prepare_batch_texture_info(RID in_texture, TextureState &in_state_arg, TextureInfo *in_info);

	// non-UMA
	InstanceData *new_instance_data(Batch &in_current_batch, const InstanceData &template_instance, bool in_use_push_data = false);
	[[nodiscard]] Batch *_new_batch(bool &out_batch_broken);
	void _add_to_batch(bool &out_batch_broken, Batch *&out_current_batch);
	void _allocate_instance_buffer();

	_FORCE_INLINE_ void _update_transform_2d_to_mat2x4(const Transform2D &in_transform, float *in_mat2x4);
	_FORCE_INLINE_ void _update_transform_2d_to_mat2x3(const Transform2D &in_transform, float *in_mat2x3);

	_FORCE_INLINE_ void _update_transform_2d_to_mat4(const Transform2D &in_transform, float *in_mat4);
	_FORCE_INLINE_ void _update_transform_to_mat4(const Transform3D &in_transform, float *in_mat4);

	void _update_shadow_atlas();
	void _update_occluder_buffer(uint32_t in_size_arg);

public:
	PolygonID request_polygon(const Vector<int> &in_indices_arg, const Vector<Point2> &in_points_arg, const Vector<Color> &in_colors, const Vector<Point2> &in_uvs = Vector<Point2>(), const Vector<int> &in_bones = Vector<int>(), const Vector<float> &in_weights = Vector<float>(), int in_count = -1) override;
	void free_polygon(PolygonID in_polygon) override;

	RID light_create() override;
	void light_set_texture(RID in_rid, RID in_texture) override;
	void light_set_use_shadow(RID in_rid, bool in_enable) override;
	void light_update_shadow(RID in_rid, int in_shadow_index, const Transform2D &in_light_xform, int in_light_mask, float in_near, float in_far, LightOccluderInstance *in_occluders, const Rect2 &in_light_rect) override;
	void light_update_directional_shadow(RID in_rid, int in_shadow_index, const Transform2D &in_light_xform, int in_light_mask, float in_cull_distance, const Rect2 &in_clip_rect, LightOccluderInstance *in_occluders) override;

	virtual void render_sdf(RID in_render_target, LightOccluderInstance *in_occluders) override;

	RID occluder_polygon_create() override;
	void occluder_polygon_set_shape(RID in_occluder, const Vector<Vector2> &in_points_arg, bool in_closed) override;
	void occluder_polygon_set_cull_mode(RID in_occluder, RenderingSystemEnums::CanvasOccluderPolygonCullMode in_mode) override;

	void canvas_render_items(RID in_to_render_target, Item *in_item_list, const Color &in_modulate, Light *in_light_list, Light *in_directional_light_list, const Transform2D &in_canvas_transform, RenderingSystemEnums::CanvasItemTextureFilter in_default_filter, RenderingSystemEnums::CanvasItemTextureRepeat in_default_repeat, bool in_snap_2d_vertices_to_pixel, bool &out_sdf_used, RenderingSystemTypes::RenderInfo *out_render_info = nullptr) override;

	virtual void set_shadow_texture_size(int in_size_arg) override;

	void set_debug_redraw(bool in_enabled, double in_time, const Color &in_color) override;
	uint32_t get_pipeline_compilations(RenderingSystemEnums::PipelineSource in_source) override;

	void set_time(double in_time);
	void update() override;
	bool free(RID in_rid) override;
	RendererCanvasRenderRD();
	~RendererCanvasRenderRD();
};
