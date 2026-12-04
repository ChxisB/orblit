/**************************************************************************/
/*  rendering_device.h                                                    */

#pragma once

#include "core/containers/local_vector.h"
#include "core/containers/rb_map.h"
#include "core/containers/rb_set.h"
#include "core/containers/rid_owner.h"
#include "core/object/worker_thread_pool.h"
#include "core/os/condition_variable.h"
#include "core/os/thread_safe.h"
#include "core/variant/type_info.h"
#include "core/variant/typed_array.h"
#include "systems/display/display_system_enums.h"
#include "systems/rendering/rendering_device_commons.h"
#include "systems/rendering/rendering_device_driver.h"
#include "systems/rendering/rendering_device_enums.h"
#include "systems/rendering/rendering_device_graph.h"

class RDTextureFormat;
class RDTextureView;
class RDAttachmentFormat;
class RDSamplerState;
class RDVertexAttribute;
class RDShaderSource;
class RDShaderSPIRV;
class RDUniform;
class RDPipelineRasterizationState;
class RDPipelineMultisampleState;
class RDPipelineDepthStencilState;
class RDPipelineColorBlendState;
class RDFramebufferPass;
class RDPipelineSpecializationConstant;
class RDAccelerationStructureGeometry;
class RDAccelerationStructureInstance;
class RDPipelineShader;
class RDHitGroup;

class RenderingDevice : public RenderingDeviceCommons {
	ORBLIT_CLASS(RenderingDevice, Object)

	_THREAD_SAFE_CLASS_

private:
	Thread::ID render_thread_id;

public:
	typedef int64_t DrawListID;
	typedef int64_t ComputeListID;
	typedef int64_t RaytracingListID;

	typedef void (*InvalidationCallback)(void *);

private:
	static RenderingDevice *singleton;

	RenderingContextDriver *context = nullptr;
	RenderingDeviceDriver *driver = nullptr;
	RenderingContextDriver::Device device;

	bool local_device_processing = false;
	bool is_main_instance = false;

protected:
	static void register_members();

	/***************************/
	/**** ID INFRASTRUCTURE ****/
	/***************************/
public:
	//base numeric ID for all types
	enum {
		INVALID_FORMAT_ID = -1
	};

	enum IDType {
		ID_TYPE_FRAMEBUFFER_FORMAT,
		ID_TYPE_VERTEX_FORMAT,
		ID_TYPE_DRAW_LIST,
		ID_TYPE_COMPUTE_LIST = 4,
		ID_TYPE_RAYTRACING_LIST = 5,
		ID_TYPE_MAX,
		ID_BASE_SHIFT = 58, // 5 bits for ID types.
		ID_MASK = (ID_BASE_SHIFT - 1),
	};

private:
	HashMap<RID, HashSet<RID>> dependency_map; // IDs to IDs that depend on it.
	HashMap<RID, HashSet<RID>> reverse_dependency_map; // Same as above, but in reverse.

	void _add_dependency(RID in_id_arg, RID in_depends_on);
	void _remove_dependency(RID in_id_arg, RID in_depends_on);
	void _free_dependencies(RID in_id_arg);
	void _replace_dependency(RID in_dependent, RID in_old_dependency, RID in_new_dependency);

private:
	/***************************/
	/**** BUFFER MANAGEMENT ****/
	/***************************/

	// These are temporary buffers on CPU memory that hold
	// the information until the CPU fetches it and places it
	// either on GPU buffers, or images (textures). It ensures
	// updates are properly synchronized with whatever the
	// GPU is doing.
	//
	// The logic here is as follows, only 3 of these
	// blocks are created at the beginning (one per frame)
	// they can each belong to a frame (assigned to current when
	// used) and they can only be reused after the same frame is
	// recycled.
	//
	// When CPU requires to allocate more than what is available,
	// more of these buffers are created. If a limit is reached,
	// then a fence will ensure will wait for blocks allocated
	// in previous frames are processed. If that fails, then
	// another fence will ensure everything pending for the current
	// frame is processed (effectively stalling).
	//
	// See the comments in the code to understand better how it works.

	enum StagingRequiredAction {
		STAGING_REQUIRED_ACTION_NONE,
		STAGING_REQUIRED_ACTION_FLUSH_AND_STALL_ALL,
		STAGING_REQUIRED_ACTION_STALL_PREVIOUS,
	};

	struct StagingBufferBlock {
		RenderingDeviceDriver::BufferID driver_id;
		uint64_t frame_used = 0;
		uint32_t fill_amount = 0;
		uint8_t *data_ptr = nullptr;
	};

	struct StagingBuffers {
		Vector<StagingBufferBlock> blocks;
		int current = 0;
		uint32_t block_size = 0;
		uint64_t max_size = 0;
		BitField<RenderingDeviceDriver::BufferUsageBits> usage_bits = {};
		bool used = false;
	};

	Error _staging_buffer_allocate(StagingBuffers &in_staging_buffers, uint32_t in_amount, uint32_t in_required_align, uint32_t &out_alloc_offset, uint32_t &out_alloc_size, StagingRequiredAction &out_required_action, bool in_can_segment = true);
	void _staging_buffer_execute_required_action(StagingBuffers &in_staging_buffers, StagingRequiredAction in_required_action);
	Error _insert_staging_block(StagingBuffers &in_staging_buffers);

	StagingBuffers upload_staging_buffers;
	StagingBuffers download_staging_buffers;

	struct Buffer {
		RenderingDeviceDriver::BufferID driver_id;
		uint32_t size = 0;
		BitField<RenderingDeviceDriver::BufferUsageBits> usage = {};
		RenderingDeviceDriver::MemoryAllocationType alloc_type = {};
		RDG::ResourceTracker *draw_tracker = nullptr;
		int32_t transfer_worker_index = -1;
		uint64_t transfer_worker_operation = 0;
	};

	RenderingDeviceDriver::MemoryAllocationType _get_buffer_alloc_type(bool in_has_initial_data, Thread::ID in_thread_id) const;

	Buffer *_get_buffer_from_owner(RID in_buffer_arg);
	Error _buffer_initialize(Buffer *in_buffer_arg, Span<uint8_t> in_data_arg, uint32_t in_required_align = 32);

	void update_perf_report();
	// Flag for batching descriptor sets.
	bool descriptor_set_batching = true;
	// When true, the final draw call that copies our offscreen result into the Swapchain is put into its
	// own cmd buffer, so that the whole rendering can start early instead of having to wait for the
	// swapchain semaphore to be signaled (which causes bubbles).
	bool split_swapchain_into_its_own_cmd_buffer = true;
	uint32_t gpu_copy_count = 0;
	uint32_t direct_copy_count = 0;
	uint32_t copy_bytes_count = 0;
	uint32_t prev_gpu_copy_count = 0;
	uint32_t prev_copy_bytes_count = 0;

	RID_Owner<Buffer, true> uniform_buffer_owner;
	RID_Owner<Buffer, true> storage_buffer_owner;
	RID_Owner<Buffer, true> texture_buffer_owner;

	struct BufferGetDataRequest {
		uint32_t frame_local_index = 0;
		uint32_t frame_local_count = 0;
		Callable callback;
		uint32_t size = 0;
	};

	Error _buffer_update(Buffer *in_buffer_arg, RID in_buffer_id, uint32_t in_offset_arg, uint32_t in_size_arg, const void *in_data_arg);

public:
	Error buffer_copy(RID in_src_buffer, RID in_dst_buffer, uint32_t in_src_offset, uint32_t in_dst_offset, uint32_t in_size_arg);
	/**
	 * @brief Updates the given GPU buffer at offset and size with the given CPU data.
	 * @remarks
	 *	Buffer update is queued into the render graph. The render graph will reorder this operation so
	 *	that it happens together with other buffer_update() in bulk and before rendering operations
	 *	(or compute dispatches) that need it.
	 *
	 *	This means that the following will not work as intended:
	 *	@code
	 *		buffer_update(buffer_a, ..., data_source_x, ...);
	 *		draw_list_draw(buffer_a);							// render data_render_x.
	 *		buffer_update(buffer_a, ..., data_source_y, ...);
	 *		draw_list_draw(buffer_a);							// render data_source_y.
	 *	@endcode
	 *
	 *	Because it will be *reordered* to become the following:
	 *	@code
	 *		buffer_update(buffer_a, ..., data_source_x, ...);
	 *		buffer_update(buffer_a, ..., data_source_y, ...);
	 *		draw_list_draw(buffer_a); // render data_source_y. <-- Oops! should be data_source_x
	 *		draw_list_draw(buffer_a); // render data_source_y.
	 *	@endcode
	 *
	 *	When in_skip_check = true, we will perform checks to prevent this situation from happening
	 *	(buffer_update must not be called while creating a draw or compute list).
	 *	Do NOT set it to false for user-facing public API because users had trouble understanding
	 *  this problem when manually creating draw lists.
	 *
	 *  Orblit internally can set in_skip_check = true when it believes it will only update
	 *  the buffer once and it needs to be done while a draw/compute list is being created.
	 *
	 *  Important: The Vulkan & Metal APIs do not allow issuing copies while inside a RenderPass.
	 *  We can do it because Orblit's render graph will reorder them.
	 *
	 * @param in_buffer_arg		GPU buffer to update.
	 * @param in_offset_arg		Offset in bytes (relative to in_buffer_arg).
	 * @param in_size_arg		Size in bytes of the data.
	 * @param in_data_arg		CPU data to transfer to GPU.
	 *						Pointer can be deleted after buffer_update returns.
	 * @param in_skip_check	Must always be false for user-facing public API. See remarks.
	 * @return				Status result of the operation.
	 */
	Error buffer_update(RID in_buffer_arg, uint32_t in_offset_arg, uint32_t in_size_arg, const void *in_data_arg, bool in_skip_check = false);
	Error buffer_clear(RID in_buffer_arg, uint32_t in_offset_arg, uint32_t in_size_arg);
	Vector<uint8_t> buffer_get_data(RID in_buffer_arg, uint32_t in_offset_arg = 0, uint32_t in_size_arg = 0); // This causes stall, only use to retrieve large buffers for saving.
	Error buffer_get_data_async(RID in_buffer_arg, const Callable &in_callback, uint32_t in_offset_arg = 0, uint32_t in_size_arg = 0);
	uint64_t buffer_get_device_address(RID in_buffer_arg);
	uint8_t *buffer_persistent_map_advance(RID in_buffer_arg);
	void buffer_flush(RID in_buffer_arg);

private:
	/******************/
	/**** CALLBACK ****/
	/******************/

public:
	enum CallbackResourceType {
		CALLBACK_RESOURCE_TYPE_TEXTURE,
		CALLBACK_RESOURCE_TYPE_BUFFER,
	};

	enum CallbackResourceUsage {
		CALLBACK_RESOURCE_USAGE_NONE,
		CALLBACK_RESOURCE_USAGE_COPY_FROM,
		CALLBACK_RESOURCE_USAGE_COPY_TO,
		CALLBACK_RESOURCE_USAGE_RESOLVE_FROM,
		CALLBACK_RESOURCE_USAGE_RESOLVE_TO,
		CALLBACK_RESOURCE_USAGE_UNIFORM_BUFFER_READ,
		CALLBACK_RESOURCE_USAGE_INDIRECT_BUFFER_READ,
		CALLBACK_RESOURCE_USAGE_TEXTURE_BUFFER_READ,
		CALLBACK_RESOURCE_USAGE_TEXTURE_BUFFER_READ_WRITE,
		CALLBACK_RESOURCE_USAGE_STORAGE_BUFFER_READ,
		CALLBACK_RESOURCE_USAGE_STORAGE_BUFFER_READ_WRITE,
		CALLBACK_RESOURCE_USAGE_VERTEX_BUFFER_READ,
		CALLBACK_RESOURCE_USAGE_INDEX_BUFFER_READ,
		CALLBACK_RESOURCE_USAGE_TEXTURE_SAMPLE,
		CALLBACK_RESOURCE_USAGE_STORAGE_IMAGE_READ,
		CALLBACK_RESOURCE_USAGE_STORAGE_IMAGE_READ_WRITE,
		CALLBACK_RESOURCE_USAGE_ATTACHMENT_COLOR_READ_WRITE,
		CALLBACK_RESOURCE_USAGE_ATTACHMENT_DEPTH_STENCIL_READ_WRITE,
		CALLBACK_RESOURCE_USAGE_ATTACHMENT_FRAGMENT_SHADING_RATE_READ,
		CALLBACK_RESOURCE_USAGE_ATTACHMENT_FRAGMENT_DENSITY_MAP_READ,
		CALLBACK_RESOURCE_USAGE_ATTACHMENT_RASTERIZATION_RATE_MAP_READ,
		CALLBACK_RESOURCE_USAGE_GENERAL,
		CALLBACK_RESOURCE_USAGE_ACCELERATION_STRUCTURE_READ,
		CALLBACK_RESOURCE_USAGE_ACCELERATION_STRUCTURE_READ_WRITE,
		CALLBACK_RESOURCE_USAGE_MAX
	};

	struct CallbackResource {
		RID rid;
		CallbackResourceType type = CALLBACK_RESOURCE_TYPE_TEXTURE;
		CallbackResourceUsage usage = CALLBACK_RESOURCE_USAGE_NONE;
	};

	Error driver_callback_add(RenderingDeviceDriver::DriverCallback in_callback, void *in_userdata, VectorView<CallbackResource> in_resources);

	/*****************/
	/**** TEXTURE ****/
	/*****************/

	// In modern APIs, the concept of textures may not exist;
	// instead there is the image (the memory pretty much,
	// the view (how the memory is interpreted) and the
	// sampler (how it's sampled from the shader).
	//
	// Texture here includes the first two stages, but
	// It's possible to create textures sharing the image
	// but with different views. The main use case for this
	// is textures that can be read as both SRGB/Linear,
	// or slices of a texture (a mipmap, a layer, a 3D slice)
	// for a framebuffer to render into it.

	struct Texture {
		struct SharedFallback {
			uint32_t revision = 1;
			RenderingDeviceDriver::TextureID texture;
			RDG::ResourceTracker *texture_tracker = nullptr;
			RenderingDeviceDriver::BufferID buffer;
			RDG::ResourceTracker *buffer_tracker = nullptr;
			bool raw_reinterpretation = false;
		};

		RenderingDeviceDriver::TextureID driver_id;

		TextureType type = TEXTURE_TYPE_MAX;
		DataFormat format = DATA_FORMAT_MAX;
		TextureSamples samples = TEXTURE_SAMPLES_MAX;
		TextureSliceType slice_type = TEXTURE_SLICE_MAX;
		Rect2i slice_rect;
		uint32_t width = 0;
		uint32_t height = 0;
		uint32_t depth = 0;
		uint32_t layers = 0;
		uint32_t mipmaps = 0;
		uint32_t usage_flags = 0;
		uint32_t base_mipmap = 0;
		uint32_t base_layer = 0;

		Vector<DataFormat> allowed_shared_formats;

		bool is_resolve_buffer = false;
		bool is_discardable = false;
		bool is_subsampled = false;
		bool has_initial_data = false;
		bool pending_clear = false;

		BitField<RenderingDeviceDriver::TextureAspectBits> read_aspect_flags = {};
		BitField<RenderingDeviceDriver::TextureAspectBits> barrier_aspect_flags = {};
		bool bound = false; // Bound to framebuffer.
		RID owner;

		RDG::ResourceTracker *draw_tracker = nullptr;
		HashMap<Rect2i, RDG::ResourceTracker *> *slice_trackers = nullptr;
		SharedFallback *shared_fallback = nullptr;
		int32_t transfer_worker_index = -1;
		uint64_t transfer_worker_operation = 0;

		RenderingDeviceDriver::TextureSubresourceRange barrier_range() const {
			RenderingDeviceDriver::TextureSubresourceRange r;
			r.aspect = barrier_aspect_flags;
			r.base_mipmap = base_mipmap;
			r.mipmap_count = mipmaps;
			r.base_layer = base_layer;
			r.layer_count = layers;
			return r;
		}

		TextureFormat texture_format() const {
			TextureFormat tf;
			tf.format = format;
			tf.width = width;
			tf.height = height;
			tf.depth = depth;
			tf.array_layers = layers;
			tf.mipmaps = mipmaps;
			tf.texture_type = type;
			tf.samples = samples;
			tf.usage_bits = usage_flags;
			tf.shareable_formats = allowed_shared_formats;
			tf.is_resolve_buffer = is_resolve_buffer;
			tf.is_discardable = is_discardable;
			return tf;
		}
	};

	RID_Owner<Texture, true> texture_owner;
	uint32_t texture_upload_region_size_px = 0;
	uint32_t texture_download_region_size_px = 0;

	uint32_t _texture_layer_count(Texture *in_texture) const;
	uint32_t _texture_alignment(Texture *in_texture) const;
	Error _texture_initialize(RID in_texture, uint32_t in_layer, const Vector<uint8_t> &in_data_arg, RenderingDeviceDriver::TextureLayout in_dst_layout, bool in_immediate_flush);
	void _texture_check_shared_fallback(Texture *in_texture);
	void _texture_update_shared_fallback(RID in_texture_rid, Texture *in_texture, bool in_for_writing);
	void _texture_free_shared_fallback(Texture *in_texture);
	void _texture_copy_shared(RID in_src_texture_rid, Texture *in_src_texture, RID in_dst_texture_rid, Texture *in_dst_texture);
	void _texture_create_reinterpret_buffer(Texture *in_texture);
	void _texture_check_pending_clear(RID in_texture_rid, Texture *in_texture);
	void _texture_clear_color(RID in_texture_rid, Texture *in_texture, const Color &in_color, uint32_t in_base_mipmap, uint32_t in_mipmaps, uint32_t in_base_layer, uint32_t in_layers);
	void _texture_clear_depth_stencil(RID in_texture_rid, Texture *in_texture, float in_depth, uint8_t in_stencil, uint32_t in_base_mipmap, uint32_t in_mipmaps, uint32_t in_base_layer, uint32_t in_layers);
	uint32_t _texture_vrs_method_to_usage_bits() const;
	void _texture_ensure_shareable_format(RID in_texture, const DataFormat &in_shareable_format);

	struct TextureGetDataRequest {
		uint32_t frame_local_index = 0;
		uint32_t frame_local_count = 0;
		Callable callback;
		uint32_t width = 0;
		uint32_t height = 0;
		uint32_t depth = 0;
		uint32_t mipmaps = 0;
		RenderingDeviceDriver::DataFormat format = RenderingDeviceDriver::DATA_FORMAT_MAX;
	};

public:
	struct TextureView {
		DataFormat format_override = DATA_FORMAT_MAX; // // Means, use same as format.
		TextureSwizzle swizzle_r = TEXTURE_SWIZZLE_R;
		TextureSwizzle swizzle_g = TEXTURE_SWIZZLE_G;
		TextureSwizzle swizzle_b = TEXTURE_SWIZZLE_B;
		TextureSwizzle swizzle_a = TEXTURE_SWIZZLE_A;

		bool operator==(const TextureView &in_other) const {
			if (format_override != in_other.format_override) {
				return false;
			} else if (swizzle_r != in_other.swizzle_r) {
				return false;
			} else if (swizzle_g != in_other.swizzle_g) {
				return false;
			} else if (swizzle_b != in_other.swizzle_b) {
				return false;
			} else if (swizzle_a != in_other.swizzle_a) {
				return false;
			} else {
				return true;
			}
		}
	};

	RID texture_create(const TextureFormat &in_format_arg, const TextureView &in_view, const Vector<Vector<uint8_t>> &in_data_arg = Vector<Vector<uint8_t>>());
	RID texture_create_shared(const TextureView &in_view, RID in_with_texture);
	RID texture_create_from_extension(TextureType in_type_arg, DataFormat in_format_arg, TextureSamples in_samples_arg, BitField<RenderingDevice::TextureUsageBits> in_usage, uint64_t in_image_arg, uint64_t in_width_arg, uint64_t in_height_arg, uint64_t in_depth, uint64_t in_layers, uint64_t in_mipmaps = 1);
	RID texture_create_shared_from_slice(const TextureView &in_view, RID in_with_texture, uint32_t in_layer, uint32_t in_mipmap, uint32_t in_mipmaps = 1, TextureSliceType in_slice_type = TEXTURE_SLICE_2D, uint32_t in_layers = 0);
	Error texture_update(RID in_texture, uint32_t in_layer, const Vector<uint8_t> &in_data_arg);
	Vector<uint8_t> texture_get_data(RID in_texture, uint32_t in_layer); // CPU textures will return immediately, while GPU textures will most likely force a flush
	Error texture_get_data_async(RID in_texture, uint32_t in_layer, const Callable &in_callback);

	bool texture_is_format_supported_for_usage(DataFormat in_format_arg, BitField<TextureUsageBits> in_usage) const;
	bool texture_is_shared(RID in_texture);
	bool texture_is_valid(RID in_texture);
	TextureFormat texture_get_format(RID in_texture);
	Size2i texture_size(RID in_texture);

	Error texture_copy(RID in_from_texture, RID in_to_texture, const Vector3 &in_from, const Vector3 &in_to, const Vector3 &in_size_arg, uint32_t in_src_mipmap, uint32_t in_dst_mipmap, uint32_t in_src_layer, uint32_t in_dst_layer);
	Error texture_clear(RID in_texture, const Color &in_color, uint32_t in_base_mipmap, uint32_t in_mipmaps, uint32_t in_base_layer, uint32_t in_layers);
	Error texture_resolve_multisample(RID in_from_texture, RID in_to_texture);

	void texture_set_discardable(RID in_texture, bool in_discardable);
	bool texture_is_discardable(RID in_texture);

public:
	/*************/
	/**** VRS ****/
	/*************/

	enum VRSMethod {
		VRS_METHOD_NONE,
		VRS_METHOD_FRAGMENT_SHADING_RATE,
		VRS_METHOD_FRAGMENT_DENSITY_MAP,
		VRS_METHOD_RASTERIZATION_RATE_MAP,
	};

private:
	VRSMethod vrs_method = VRS_METHOD_NONE;
	DataFormat vrs_format = DATA_FORMAT_MAX;
	Size2i vrs_texel_size;

	static RDG::ResourceUsage _vrs_usage_from_method(VRSMethod in_method);
	static RenderingDeviceDriver::PipelineStageBits _vrs_stages_from_method(VRSMethod in_method);
	static RenderingDeviceDriver::TextureLayout _vrs_layout_from_method(VRSMethod in_method);
	void _vrs_detect_method();

public:
	VRSMethod vrs_get_method() const;
	DataFormat vrs_get_format() const;
	Size2i vrs_get_texel_size() const;

	/*********************/
	/**** FRAMEBUFFER ****/
	/*********************/

	// In modern APIs, generally, framebuffers work similar to how they
	// do in OpenGL, with the exception that
	// the "format" (RenderingDeviceDriver::RenderPassID) is not dynamic
	// and must be more or less the same as the one
	// used for the render pipelines.

	struct AttachmentFormat {
		enum : uint32_t {
			UNUSED_ATTACHMENT = 0xFFFFFFFF
		};
		DataFormat format;
		TextureSamples samples;
		uint32_t usage_flags;
		AttachmentFormat() {
			format = DATA_FORMAT_R8G8B8A8_UNORM;
			samples = TEXTURE_SAMPLES_1;
			usage_flags = 0;
		}
	};

	struct FramebufferPass {
		Vector<int32_t> color_attachments;
		Vector<int32_t> input_attachments;
		Vector<int32_t> resolve_attachments;
		Vector<int32_t> preserve_attachments;
		int32_t depth_attachment = ATTACHMENT_UNUSED;
		int32_t depth_resolve_attachment = ATTACHMENT_UNUSED;
	};

	typedef int64_t FramebufferFormatID;

private:
	struct FramebufferFormatKey {
		Vector<AttachmentFormat> attachments;
		Vector<FramebufferPass> passes;
		uint32_t view_count = 1;
		VRSMethod vrs_method = VRS_METHOD_NONE;
		int32_t vrs_attachment = ATTACHMENT_UNUSED;
		Size2i vrs_texel_size;

		bool operator<(const FramebufferFormatKey &in_key) const {
			if (vrs_texel_size != in_key.vrs_texel_size) {
				return vrs_texel_size < in_key.vrs_texel_size;
			}

			if (vrs_attachment != in_key.vrs_attachment) {
				return vrs_attachment < in_key.vrs_attachment;
			}

			if (vrs_method != in_key.vrs_method) {
				return vrs_method < in_key.vrs_method;
			}

			if (view_count != in_key.view_count) {
				return view_count < in_key.view_count;
			}

			uint32_t pass_size = passes.size();
			uint32_t key_pass_size = in_key.passes.size();
			if (pass_size != key_pass_size) {
				return pass_size < key_pass_size;
			}
			const FramebufferPass *pass_ptr = passes.ptr();
			const FramebufferPass *key_pass_ptr = in_key.passes.ptr();

			for (uint32_t i = 0; i < pass_size; i++) {
				{ // Compare color attachments.
					uint32_t attachment_size = pass_ptr[i].color_attachments.size();
					uint32_t key_attachment_size = key_pass_ptr[i].color_attachments.size();
					if (attachment_size != key_attachment_size) {
						return attachment_size < key_attachment_size;
					}
					const int32_t *pass_attachment_ptr = pass_ptr[i].color_attachments.ptr();
					const int32_t *key_pass_attachment_ptr = key_pass_ptr[i].color_attachments.ptr();

					for (uint32_t j = 0; j < attachment_size; j++) {
						if (pass_attachment_ptr[j] != key_pass_attachment_ptr[j]) {
							return pass_attachment_ptr[j] < key_pass_attachment_ptr[j];
						}
					}
				}
				{ // Compare input attachments.
					uint32_t attachment_size = pass_ptr[i].input_attachments.size();
					uint32_t key_attachment_size = key_pass_ptr[i].input_attachments.size();
					if (attachment_size != key_attachment_size) {
						return attachment_size < key_attachment_size;
					}
					const int32_t *pass_attachment_ptr = pass_ptr[i].input_attachments.ptr();
					const int32_t *key_pass_attachment_ptr = key_pass_ptr[i].input_attachments.ptr();

					for (uint32_t j = 0; j < attachment_size; j++) {
						if (pass_attachment_ptr[j] != key_pass_attachment_ptr[j]) {
							return pass_attachment_ptr[j] < key_pass_attachment_ptr[j];
						}
					}
				}
				{ // Compare resolve attachments.
					uint32_t attachment_size = pass_ptr[i].resolve_attachments.size();
					uint32_t key_attachment_size = key_pass_ptr[i].resolve_attachments.size();
					if (attachment_size != key_attachment_size) {
						return attachment_size < key_attachment_size;
					}
					const int32_t *pass_attachment_ptr = pass_ptr[i].resolve_attachments.ptr();
					const int32_t *key_pass_attachment_ptr = key_pass_ptr[i].resolve_attachments.ptr();

					for (uint32_t j = 0; j < attachment_size; j++) {
						if (pass_attachment_ptr[j] != key_pass_attachment_ptr[j]) {
							return pass_attachment_ptr[j] < key_pass_attachment_ptr[j];
						}
					}
				}
				{ // Compare preserve attachments.
					uint32_t attachment_size = pass_ptr[i].preserve_attachments.size();
					uint32_t key_attachment_size = key_pass_ptr[i].preserve_attachments.size();
					if (attachment_size != key_attachment_size) {
						return attachment_size < key_attachment_size;
					}
					const int32_t *pass_attachment_ptr = pass_ptr[i].preserve_attachments.ptr();
					const int32_t *key_pass_attachment_ptr = key_pass_ptr[i].preserve_attachments.ptr();

					for (uint32_t j = 0; j < attachment_size; j++) {
						if (pass_attachment_ptr[j] != key_pass_attachment_ptr[j]) {
							return pass_attachment_ptr[j] < key_pass_attachment_ptr[j];
						}
					}
				}
				if (pass_ptr[i].depth_attachment != key_pass_ptr[i].depth_attachment) {
					return pass_ptr[i].depth_attachment < key_pass_ptr[i].depth_attachment;
				}
			}

			int as = attachments.size();
			int bs = in_key.attachments.size();
			if (as != bs) {
				return as < bs;
			}

			const AttachmentFormat *af_a = attachments.ptr();
			const AttachmentFormat *af_b = in_key.attachments.ptr();
			for (int i = 0; i < as; i++) {
				const AttachmentFormat &a = af_a[i];
				const AttachmentFormat &b = af_b[i];
				if (a.format != b.format) {
					return a.format < b.format;
				}
				if (a.samples != b.samples) {
					return a.samples < b.samples;
				}
				if (a.usage_flags != b.usage_flags) {
					return a.usage_flags < b.usage_flags;
				}
			}

			return false; // Equal.
		}
	};

	static RenderingDeviceDriver::RenderPassID _render_pass_create(RenderingDeviceDriver *in_driver, const Vector<AttachmentFormat> &in_attachments, const Vector<FramebufferPass> &in_passes, VectorView<RenderingDeviceDriver::AttachmentLoadOp> in_load_ops, VectorView<RenderingDeviceDriver::AttachmentStoreOp> in_store_ops, uint32_t in_view_count = 1, VRSMethod in_vrs_method = VRS_METHOD_NONE, int32_t in_vrs_attachment = -1, Size2i in_vrs_texel_size = Size2i(), Vector<TextureSamples> *out_samples_arg = nullptr);
	static RenderingDeviceDriver::RenderPassID _render_pass_create_from_graph(RenderingDeviceDriver *in_driver, VectorView<RenderingDeviceDriver::AttachmentLoadOp> in_load_ops, VectorView<RenderingDeviceDriver::AttachmentStoreOp> in_store_ops, void *in_user_data);

	// This is a cache and it's never freed, it ensures
	// IDs for a given format are always unique.
	RBMap<FramebufferFormatKey, FramebufferFormatID> framebuffer_format_cache;
	struct FramebufferFormat {
		const RBMap<FramebufferFormatKey, FramebufferFormatID>::Element *E;
		RenderingDeviceDriver::RenderPassID render_pass; // Here for constructing shaders, never used, see section (7.2. Render Pass Compatibility from Vulkan spec).
		Vector<TextureSamples> pass_samples;
		uint32_t view_count = 1; // Number of views.
	};

	HashMap<FramebufferFormatID, FramebufferFormat> framebuffer_formats;

	struct Framebuffer {
		FramebufferFormatID format_id;
		uint32_t storage_mask = 0;
		Vector<RID> texture_ids;
		InvalidationCallback invalidated_callback = nullptr;
		void *invalidated_callback_userdata = nullptr;
		RDG::FramebufferCache *framebuffer_cache = nullptr;
		Size2 size;
		uint32_t view_count;
	};

	RID_Owner<Framebuffer, true> framebuffer_owner;

public:
	// This ID is warranted to be unique for the same formats, does not need to be freed
	FramebufferFormatID framebuffer_format_create(const Vector<AttachmentFormat> &in_format_arg, uint32_t in_view_count = 1, int32_t in_vrs_attachment = -1);
	FramebufferFormatID framebuffer_format_create_multipass(const Vector<AttachmentFormat> &in_attachments, const Vector<FramebufferPass> &in_passes, uint32_t in_view_count = 1, int32_t in_vrs_attachment = -1);
	FramebufferFormatID framebuffer_format_create_empty(TextureSamples in_samples_arg = TEXTURE_SAMPLES_1);
	TextureSamples framebuffer_format_get_texture_samples(FramebufferFormatID in_format_arg, uint32_t in_pass = 0);

	RID framebuffer_create(const Vector<RID> &in_texture_attachments, FramebufferFormatID in_format_check = INVALID_ID, uint32_t in_view_count = 1);
	RID framebuffer_create_multipass(const Vector<RID> &in_texture_attachments, const Vector<FramebufferPass> &in_passes, FramebufferFormatID in_format_check = INVALID_ID, uint32_t in_view_count = 1);
	RID framebuffer_create_empty(const Size2i &in_size_arg, TextureSamples in_samples_arg = TEXTURE_SAMPLES_1, FramebufferFormatID in_format_check = INVALID_ID);
	bool framebuffer_is_valid(RID in_framebuffer) const;
	void framebuffer_set_invalidation_callback(RID in_framebuffer, InvalidationCallback in_callback, void *in_userdata);

	FramebufferFormatID framebuffer_get_format(RID in_framebuffer);
	Size2 framebuffer_get_size(RID in_framebuffer);

	/*****************/
	/**** SAMPLER ****/
	/*****************/
private:
	RID_Owner<RenderingDeviceDriver::SamplerID, true> sampler_owner;

public:
	RID sampler_create(const SamplerState &in_state_arg);
	bool sampler_is_format_supported_for_filter(DataFormat in_format_arg, SamplerFilter in_sampler_filter) const;

	/**********************/
	/**** VERTEX ARRAY ****/
	/**********************/

	typedef int64_t VertexFormatID;

private:
	// Vertex buffers in Vulkan are similar to how
	// they work in OpenGL, except that instead of
	// an attribute index, there is a buffer binding
	// index (for binding the buffers in real-time)
	// and a location index (what is used in the shader).
	//
	// This mapping is done here internally, and it's not
	// exposed.

	RID_Owner<Buffer, true> vertex_buffer_owner;

	struct VertexDescriptionKey {
		Vector<VertexAttribute> vertex_formats;

		bool operator==(const VertexDescriptionKey &in_key) const {
			int vdc = vertex_formats.size();
			int vdck = in_key.vertex_formats.size();

			if (vdc != vdck) {
				return false;
			} else {
				const VertexAttribute *a_ptr = vertex_formats.ptr();
				const VertexAttribute *b_ptr = in_key.vertex_formats.ptr();
				for (int i = 0; i < vdc; i++) {
					const VertexAttribute &a = a_ptr[i];
					const VertexAttribute &b = b_ptr[i];

					if (a.location != b.location) {
						return false;
					}
					if (a.offset != b.offset) {
						return false;
					}
					if (a.format != b.format) {
						return false;
					}
					if (a.stride != b.stride) {
						return false;
					}
					if (a.frequency != b.frequency) {
						return false;
					}
				}
				return true; // They are equal.
			}
		}

		uint32_t hash() const {
			int vdc = vertex_formats.size();
			uint32_t h = hash_murmur3_one_32(vdc);
			const VertexAttribute *ptr = vertex_formats.ptr();
			for (int i = 0; i < vdc; i++) {
				const VertexAttribute &vd = ptr[i];
				h = hash_murmur3_one_32(vd.location, h);
				h = hash_murmur3_one_32(vd.offset, h);
				h = hash_murmur3_one_32(vd.format, h);
				h = hash_murmur3_one_32(vd.stride, h);
				h = hash_murmur3_one_32(vd.frequency, h);
			}
			return hash_fmix32(h);
		}
	};

	struct VertexDescriptionHash {
		static _FORCE_INLINE_ uint32_t hash(const VertexDescriptionKey &in_key) {
			return in_key.hash();
		}
	};

	// This is a cache and it's never freed, it ensures that
	// ID used for a specific format always remain the same.
	HashMap<VertexDescriptionKey, VertexFormatID, VertexDescriptionHash> vertex_format_cache;

	struct VertexDescriptionCache {
		Vector<VertexAttribute> vertex_formats;
		VertexAttributeBindingsMap bindings;
		RenderingDeviceDriver::VertexFormatID driver_id;
	};

	HashMap<VertexFormatID, VertexDescriptionCache> vertex_formats;

	struct VertexArray {
		RID buffer;
		VertexFormatID description;
		int vertex_count = 0;
		uint32_t max_instances_allowed = 0;

		Vector<RenderingDeviceDriver::BufferID> buffers; // Not owned, just referenced.
		Vector<RDG::ResourceTracker *> draw_trackers; // Not owned, just referenced.
		Vector<uint64_t> offsets;
		Vector<int32_t> transfer_worker_indices;
		Vector<uint64_t> transfer_worker_operations;
		HashSet<RID> untracked_buffers;
	};

	RID_Owner<VertexArray, true> vertex_array_owner;

	struct IndexBuffer : public Buffer {
		uint32_t max_index = 0; // Used for validation.
		uint32_t index_count = 0;
		IndexBufferFormat format = INDEX_BUFFER_FORMAT_UINT16;
		bool supports_restart_indices = false;
	};

	RID_Owner<IndexBuffer, true> index_buffer_owner;

	struct IndexArray {
		uint32_t max_index = 0; // Remember the maximum index here too, for validation.
		RenderingDeviceDriver::BufferID driver_id; // Not owned, inherited from index buffer.
		RDG::ResourceTracker *draw_tracker = nullptr; // Not owned, inherited from index buffer.
		uint32_t offset = 0;
		uint32_t indices = 0;
		IndexBufferFormat format = INDEX_BUFFER_FORMAT_UINT16;
		bool supports_restart_indices = false;
		int32_t transfer_worker_index = -1;
		uint64_t transfer_worker_operation = 0;
	};

	RID_Owner<IndexArray, true> index_array_owner;

public:
	enum BufferCreationBits {
		BUFFER_CREATION_DEVICE_ADDRESS_BIT = (1 << 0),
		BUFFER_CREATION_AS_STORAGE_BIT = (1 << 1),
		BUFFER_CREATION_DYNAMIC_PERSISTENT_BIT = (1 << 2),
		BUFFER_CREATION_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT = (1 << 3),
	};

	enum StorageBufferUsage {
		STORAGE_BUFFER_USAGE_DISPATCH_INDIRECT = (1 << 0),
	};

	RID vertex_buffer_create(uint32_t in_size_bytes, Span<uint8_t> in_data_arg = {}, BitField<BufferCreationBits> in_creation_bits = 0);
	RID _vertex_buffer_create(uint32_t in_size_bytes, const Vector<uint8_t> &in_data_arg, BitField<BufferCreationBits> in_creation_bits = 0) {
		return vertex_buffer_create(in_size_bytes, in_data_arg, in_creation_bits);
	}

	// This ID is warranted to be unique for the same formats, does not need to be freed
	VertexFormatID vertex_format_create(const Vector<VertexAttribute> &in_vertex_descriptions);
	RID vertex_array_create(uint32_t in_vertex_count, VertexFormatID in_vertex_format, const Vector<RID> &in_src_buffers, const Vector<uint64_t> &in_offsets = Vector<uint64_t>());

	RID index_buffer_create(uint32_t in_index_count, IndexBufferFormat in_format_arg, Span<uint8_t> in_data_arg = {}, bool in_use_restart_indices = false, BitField<BufferCreationBits> in_creation_bits = 0);
	RID _index_buffer_create(uint32_t in_index_count, IndexBufferFormat in_format_arg, const Vector<uint8_t> &in_data_arg, bool in_use_restart_indices = false, BitField<BufferCreationBits> in_creation_bits = 0) {
		return index_buffer_create(in_index_count, in_format_arg, in_data_arg, in_use_restart_indices, in_creation_bits);
	}

	RID index_array_create(RID in_index_buffer, uint32_t in_index_offset, uint32_t in_index_count);

private:
	BitField<RenderingDeviceDriver::BufferUsageBits> _creation_to_usage_bits(BitField<BufferCreationBits> in_creation_bits);

	/****************/
	/**** SHADER ****/
	/****************/

	// Some APIs (e.g., Vulkan) specifies a really complex behavior for the application
	// in order to tell when descriptor sets need to be re-bound (or not).
	// "When binding a descriptor set (see Descriptor Set Binding) to set
	//  number N, if the previously bound descriptor sets for sets zero
	//  through N-1 were all bound using compatible pipeline layouts,
	//  then performing this binding does not disturb any of the lower numbered sets.
	//  If, additionally, the previous bound descriptor set for set N was
	//  bound using a pipeline layout compatible for set N, then the bindings
	//  in sets numbered greater than N are also not disturbed."
	// As a result, we need to figure out quickly when something is no longer "compatible".
	// in order to avoid costly rebinds.

private:
	struct UniformSetFormat {
		Vector<ShaderUniform> uniforms;

		_FORCE_INLINE_ bool operator<(const UniformSetFormat &in_other) const {
			if (uniforms.size() != in_other.uniforms.size()) {
				return uniforms.size() < in_other.uniforms.size();
			}
			for (int i = 0; i < uniforms.size(); i++) {
				if (uniforms[i] < in_other.uniforms[i]) {
					return true;
				} else if (in_other.uniforms[i] < uniforms[i]) {
					return false;
				}
			}
			return false;
		}
	};

	// Always grows, never shrinks, ensuring unique IDs, but we assume
	// the amount of formats will never be a problem, as the amount of shaders
	// in a game is limited.
	RBMap<UniformSetFormat, uint32_t> uniform_set_format_cache;

	// Shaders in Vulkan are just pretty much
	// precompiled blocks of SPIR-V bytecode. They
	// are most likely not really compiled to host
	// assembly until a pipeline is created.
	//
	// When supplying the shaders, this implementation
	// will use the reflection abilities of glslang to
	// understand and cache everything required to
	// create and use the descriptor sets (Vulkan's
	// biggest pain).
	//
	// Additionally, hashes are created for every set
	// to do quick validation and ensuring the user
	// does not submit something invalid.

	struct Shader : public ShaderReflection {
		String name; // Used for debug.
		RenderingDeviceDriver::ShaderID driver_id;
		uint32_t layout_hash = 0;
		BitField<RenderingDeviceDriver::PipelineStageBits> stage_bits = {};
		Vector<uint32_t> set_formats;
	};

	String _shader_uniform_debug(RID in_shader, int in_set_arg = -1);

	RID_Owner<Shader, true> shader_owner;

public:
	RenderingDeviceDriver *get_device_driver() const { return driver; }
	RenderingContextDriver *get_context_driver() const { return context; }

	const RenderingDeviceDriver::Capabilities &get_device_capabilities() const { return driver->get_capabilities(); }

	bool has_feature(const Features in_feature) const;

	Vector<uint8_t> shader_compile_spirv_from_source(ShaderStage in_stage, const String &in_source_code, ShaderLanguage in_language = SHADER_LANGUAGE_GLSL, String *out_error_arg = nullptr, bool in_allow_cache = true);
	Vector<uint8_t> shader_compile_binary_from_spirv(const Vector<ShaderStageSPIRVData> &in_spirv, const String &in_shader_name = "");

	RID shader_create_from_spirv(const Vector<ShaderStageSPIRVData> &in_spirv, const String &in_shader_name = "");
	RID shader_create_from_bytecode(const Vector<uint8_t> &in_shader_binary, RID in_placeholder = RID());
	RID shader_create_placeholder();
	void shader_destroy_modules(RID in_shader);

	uint64_t shader_get_vertex_input_attribute_mask(RID in_shader);

	/******************/
	/**** UNIFORMS ****/
	/******************/
	String get_perf_report() const;

	/*****************/
	/**** BUFFERS ****/
	/*****************/

	RID uniform_buffer_create(uint32_t in_size_bytes, Span<uint8_t> in_data_arg = {}, BitField<BufferCreationBits> in_creation_bits = 0);
	RID _uniform_buffer_create(uint32_t in_size_bytes, const Vector<uint8_t> &in_data_arg, BitField<BufferCreationBits> in_creation_bits = 0) {
		return uniform_buffer_create(in_size_bytes, in_data_arg, in_creation_bits);
	}

	RID storage_buffer_create(uint32_t in_size_bytes, Span<uint8_t> in_data_arg = {}, BitField<StorageBufferUsage> in_usage = 0, BitField<BufferCreationBits> in_creation_bits = 0);
	RID _storage_buffer_create(uint32_t in_size_bytes, const Vector<uint8_t> &in_data_arg, BitField<StorageBufferUsage> in_usage = 0, BitField<BufferCreationBits> in_creation_bits = 0) {
		return storage_buffer_create(in_size_bytes, in_data_arg, in_usage, in_creation_bits);
	}

	RID texture_buffer_create(uint32_t in_size_elements, DataFormat in_format_arg, Span<uint8_t> in_data_arg = {});
	RID _texture_buffer_create(uint32_t in_size_elements, DataFormat in_format_arg, const Vector<uint8_t> &in_data_arg) {
		return texture_buffer_create(in_size_elements, in_format_arg, in_data_arg);
	}

	struct Uniform {
		UniformType uniform_type = UNIFORM_TYPE_IMAGE;
		uint32_t binding = 0; // Binding index as specified in shader.
		// This flag specifies that this is an immutable sampler to be set when creating pipeline layout.
		bool immutable_sampler = false;

	private:
		// In most cases only one ID is provided per binding, so avoid allocating memory unnecessarily for performance.
		RID id; // If only one is provided, this is used.
		Vector<RID> ids; // If multiple ones are provided, this is used instead.

	public:
		_FORCE_INLINE_ uint32_t get_id_count() const {
			return (id.is_valid() ? 1 : ids.size());
		}

		_FORCE_INLINE_ RID get_id(uint32_t in_idx_arg) const {
			if (id.is_valid()) {
				RETURN_VALUE_IF(in_idx_arg != 0, RID());
				return id;
			} else {
				return ids[in_idx_arg];
			}
		}
		_FORCE_INLINE_ void set_id(uint32_t in_idx_arg, RID in_id_arg) {
			if (id.is_valid()) {
				RETURN_IF(in_idx_arg != 0);
				id = in_id_arg;
			} else {
				ids.write[in_idx_arg] = in_id_arg;
			}
		}

		_FORCE_INLINE_ void append_id(RID in_id_arg) {
			if (ids.is_empty()) {
				if (id == RID()) {
					id = in_id_arg;
				} else {
					ids.push_back(id);
					ids.push_back(in_id_arg);
					id = RID();
				}
			} else {
				ids.push_back(in_id_arg);
			}
		}

		_FORCE_INLINE_ void clear_ids() {
			id = RID();
			ids.clear();
		}

		_FORCE_INLINE_ Uniform(UniformType in_type_arg, int in_binding, RID in_id_arg) {
			uniform_type = in_type_arg;
			binding = in_binding;
			id = in_id_arg;
		}
		_FORCE_INLINE_ Uniform(UniformType in_type_arg, int in_binding, const Vector<RID> &in_ids) {
			uniform_type = in_type_arg;
			binding = in_binding;
			ids = in_ids;
		}
		_FORCE_INLINE_ Uniform() = default;
	};

	typedef Uniform PipelineImmutableSampler;
	RID shader_create_from_bytecode_with_samplers(const Vector<uint8_t> &in_shader_binary, RID in_placeholder = RID(), const Vector<PipelineImmutableSampler> &in_immutable_samplers = Vector<PipelineImmutableSampler>());

private:
	static const uint32_t MAX_UNIFORM_SETS = 16;
	static const uint32_t MAX_PUSH_CONSTANT_SIZE = 128;

	// This structure contains the descriptor set. They _need_ to be allocated
	// for a shader (and will be erased when this shader is erased), but should
	// work for other shaders as long as the hash matches. This covers using
	// them in shader variants.
	//
	// Keep also in mind that you can share buffers between descriptor sets, so
	// the above restriction is not too serious.

	struct UniformSet {
		uint32_t format = 0;
		RID shader_id;
		uint32_t shader_set = 0;
		RenderingDeviceDriver::UniformSetID driver_id;
		struct AttachableTexture {
			uint32_t bind = 0;
			RID texture;
		};

		struct SharedTexture {
			uint32_t writing = 0;
			RID texture;
		};

		LocalVector<AttachableTexture> attachable_textures; // Used for validation.
		Vector<RDG::ResourceTracker *> draw_trackers;
		Vector<RDG::ResourceUsage> draw_trackers_usage;
		HashMap<RID, RDG::ResourceUsage> untracked_usage;
		LocalVector<SharedTexture> shared_textures_to_update;
		LocalVector<RID> pending_clear_textures;
		Vector<RID> acceleration_structures; // Used for validation.
		InvalidationCallback invalidated_callback = nullptr;
		void *invalidated_callback_userdata = nullptr;

		// Stored for uniform set re-creation during texture replacement.
		LocalVector<Uniform> bound_uniforms;
		bool is_linear_pool = false;
	};

	RID_Owner<UniformSet, true> uniform_set_owner;

	void _uniform_set_update_shared(UniformSet *in_uniform_set);
	void _uniform_set_update_clears(UniformSet *in_uniform_set);

public:
	/** Bake a set of uniforms that can be bound at runtime with the given shader.
	 * @remark				Setting in_linear_pool = true while keeping the RID around for longer than the current frame will result in undefined behavior.
	 * @param in_uniforms	The uniforms to bake into a set.
	 * @param in_shader		The shader you intend to bind these uniforms with.
	 * @param in_set_index	The set. Should be in range [0; 4)
	 *						The value 4 comes from physical_device_properties.limits.maxBoundDescriptorSets. Vulkan only guarantees maxBoundDescriptorSets >= 4 (== 4 is very common on Mobile).
	 * @param in_linear_pool	If you call this function every frame (and free the returned RID within the same frame!), set it to true for better performance.
	 *						If you plan on keeping the return value around for more than one frame (e.g. Sets that are created once and reused forever) you MUST set it to false.
	 * @return				Baked descriptor set.
	 */
	RID uniform_set_create(const VectorView<Uniform> &in_uniforms, RID in_shader, uint32_t in_shader_set, bool in_linear_pool = false);
	bool uniform_set_is_valid(RID in_uniform_set);
	void uniform_set_set_invalidation_callback(RID in_uniform_set, InvalidationCallback in_callback, void *in_userdata);

	bool uniform_sets_have_linear_pools() const;

	/*******************/
	/**** PIPELINES ****/
	/*******************/

	// Render pipeline contains ALL the
	// information required for drawing.
	// This includes all the rasterizer state
	// as well as shader used, framebuffer format,
	// etc.
	// While the pipeline is just a single object
	// (VkPipeline) a lot of values are also saved
	// here to do validation (vulkan does none by
	// default) and warn the user if something
	// was not supplied as intended.
private:
	struct RenderPipeline {
		// Cached values for validation.
#ifdef DEBUG_ENABLED
		struct Validation {
			FramebufferFormatID framebuffer_format;
			uint32_t render_pass = 0;
			uint32_t dynamic_state = 0;
			VertexFormatID vertex_format;
			bool uses_restart_indices = false;
			uint32_t primitive_minimum = 0;
			uint32_t primitive_divisor = 0;
		} validation;
#endif
		// Actual pipeline.
		RID shader;
		RenderingDeviceDriver::ShaderID shader_driver_id;
		uint32_t shader_layout_hash = 0;
		Vector<uint32_t> set_formats;
		RenderingDeviceDriver::PipelineID driver_id;
		BitField<RenderingDeviceDriver::PipelineStageBits> stage_bits = {};
		uint32_t push_constant_size = 0;
	};

	RID_Owner<RenderPipeline, true> render_pipeline_owner;

	bool pipeline_cache_enabled = false;
	size_t pipeline_cache_size = 0;
	String pipeline_cache_file_path;
	WorkerThreadPool::TaskID pipeline_cache_save_task = WorkerThreadPool::INVALID_TASK_ID;

	Vector<uint8_t> _load_pipeline_cache();
	static void _save_pipeline_cache(void *in_data_arg);

	struct ComputePipeline {
		RID shader;
		RenderingDeviceDriver::ShaderID shader_driver_id;
		uint32_t shader_layout_hash = 0;
		Vector<uint32_t> set_formats;
		RenderingDeviceDriver::PipelineID driver_id;
		uint32_t push_constant_size = 0;
		uint32_t local_group_size[3] = { 0, 0, 0 };
	};

	RID_Owner<ComputePipeline, true> compute_pipeline_owner;

	struct RaytracingPipeline {
		RID layout_defining_shader;
		RenderingDeviceDriver::ShaderID layout_defining_shader_driver_id;
		uint32_t layout_defining_shader_layout_hash = 0;
		Vector<uint32_t> set_formats;
		RenderingDeviceDriver::RaytracingPipelineID driver_id;
		uint32_t push_constant_size = 0;
		Buffer sbt_buffer;
		uint32_t raygen_shader_count = 0;
		uint32_t miss_shader_count = 0;
		uint32_t hit_group_count = 0;
	};

	Error _raytracing_pipeline_create_sbt_buffer(RenderingDeviceDriver::RaytracingPipelineID in_raytracing_pipeline, uint32_t in_raygen_shader_count, uint32_t in_miss_shader_count, Buffer &out_sbt_buffer);

	RID_Owner<RaytracingPipeline, true> raytracing_pipeline_owner;

public:
	RID render_pipeline_create(RID in_shader, FramebufferFormatID in_framebuffer_format, VertexFormatID in_vertex_format, RenderPrimitive in_render_primitive, const PipelineRasterizationState &in_rasterization_state, const PipelineMultisampleState &in_multisample_state, const PipelineDepthStencilState &in_depth_stencil_state, const PipelineColorBlendState &in_blend_state, BitField<PipelineDynamicStateFlags> in_dynamic_state_flags = 0, uint32_t in_for_render_pass = 0, const Vector<PipelineSpecializationConstant> &in_specialization_constants = Vector<PipelineSpecializationConstant>());
	bool render_pipeline_is_valid(RID in_pipeline);

	RID compute_pipeline_create(RID in_shader, const Vector<PipelineSpecializationConstant> &in_specialization_constants = Vector<PipelineSpecializationConstant>());
	bool compute_pipeline_is_valid(RID in_pipeline);

	struct PipelineShader {
		RID shader;
		Vector<PipelineSpecializationConstant> specialization_constants;

		bool is_valid() const {
			return shader.is_valid();
		}
	};

	struct HitGroup {
		PipelineShader closest_hit_shader;
		PipelineShader any_hit_shader;
		PipelineShader intersection_shader;
	};

	RID raytracing_pipeline_create(Span<PipelineShader> in_raygen_shaders, Span<PipelineShader> in_miss_shaders, Span<HitGroup> in_hit_groups, uint32_t in_max_trace_recursion_depth);
	bool raytracing_pipeline_is_valid(RID in_pipeline);

	void update_pipeline_cache(bool in_closing = false);

	_FORCE_INLINE_ bool is_pipeline_cache_enabled() const { return pipeline_cache_enabled; }

private:
	/****************/
	/**** SCREEN ****/
	/****************/
	HashMap<DisplaySystemEnums::WindowID, RenderingDeviceDriver::SwapChainID> screen_swap_chains;
	HashMap<DisplaySystemEnums::WindowID, RenderingDeviceDriver::FramebufferID> screen_framebuffers;

	uint32_t _get_swap_chain_desired_count() const;

public:
	Error screen_create(DisplaySystemEnums::WindowID in_screen = DisplaySystemEnums::MAIN_WINDOW_ID);
	Error screen_prepare_for_drawing(DisplaySystemEnums::WindowID in_screen = DisplaySystemEnums::MAIN_WINDOW_ID);
	int screen_get_width(DisplaySystemEnums::WindowID in_screen = DisplaySystemEnums::MAIN_WINDOW_ID) const;
	int screen_get_height(DisplaySystemEnums::WindowID in_screen = DisplaySystemEnums::MAIN_WINDOW_ID) const;
	int screen_get_pre_rotation_degrees(DisplaySystemEnums::WindowID in_screen = DisplaySystemEnums::MAIN_WINDOW_ID) const;
	FramebufferFormatID screen_get_framebuffer_format(DisplaySystemEnums::WindowID in_screen = DisplaySystemEnums::MAIN_WINDOW_ID) const;
	ColorSpace screen_get_color_space(DisplaySystemEnums::WindowID in_screen = DisplaySystemEnums::MAIN_WINDOW_ID) const;
	bool screen_get_hdr_output_supported(DisplaySystemEnums::WindowID in_screen = DisplaySystemEnums::MAIN_WINDOW_ID) const;
	Error screen_free(DisplaySystemEnums::WindowID in_screen = DisplaySystemEnums::MAIN_WINDOW_ID);

private:
	/********************************/
	/**** ACCELERATION STRUCTURE ****/
	/********************************/

	struct AccelerationStructure {
		// --- Shared ---
		RenderingDeviceDriver::AccelerationStructureID driver_id;
		RenderingDeviceDriver::AccelerationStructureType type = {};
		RDG::ResourceTracker *draw_tracker = nullptr;

		// BLAS/TLAS are weakly linked, as opposed to RenderingDevice dependencies.
		HashSet<RID> acceleration_structure_dependencies;
		bool invalidated = true;

		// Scratch buffer used during build, owned by the AS.
		RenderingDeviceDriver::BufferID scratch_buffer;

		// --- Bottom Level ---
		Vector<RDG::ResourceTracker *> draw_trackers;
		HashSet<RID> untracked_buffers;

		// --- Top Level ---
		uint32_t max_instance_count = 0;

		struct InstanceBuffer {
			RenderingDeviceDriver::BufferID driver_id;
			uint64_t frame_used = 0;
			uint32_t used_size = 0;
			uint8_t *data_ptr = nullptr;
		};

		LocalVector<InstanceBuffer> instance_buffers;
	};

	Error _acceleration_structure_scratch_buffer_create(AccelerationStructure *in_acceleration_structure);
	void _blas_remove_tlas_dependencies(AccelerationStructure *in_blas, RID in_blas_id);
	void _tlas_remove_blas_dependencies(AccelerationStructure *in_tlas, RID in_tlas_id);

	RID_Owner<AccelerationStructure, true> acceleration_structure_owner;

public:
	struct AccelerationStructureGeometry {
		BitField<AccelerationStructureGeometryFlagBits> flags = {};
		RID vertex_buffer;
		uint32_t vertex_offset = 0;
		uint32_t vertex_stride = 0;
		uint32_t vertex_count = 0;
		DataFormat vertex_format = DATA_FORMAT_MAX;
		RID index_buffer;
		uint32_t index_offset = 0;
		uint32_t index_count = 0;
	};

	RID blas_create(Span<AccelerationStructureGeometry> in_geometries, BitField<AccelerationStructureFlagBits> in_flags_arg);
	RID tlas_create(uint32_t in_max_instance_count, BitField<AccelerationStructureFlagBits> in_flags_arg);

	typedef int64_t HitShaderBindingTableRange;

	struct AccelerationStructureInstance {
		Transform3D transform;
		uint32_t id = 0;
		uint8_t mask = 0xFF;
		HitShaderBindingTableRange hit_sbt_range = 0;
		BitField<AccelerationStructureInstanceFlagBits> flags = {};
		RID blas;
	};

	Error blas_build(RID in_blas);
	Error tlas_build(RID in_tlas, Span<AccelerationStructureInstance> in_instances);

private:
	/**********************************/
	/**** HIT SHADER BINDING TABLE ****/
	/**********************************/

	struct HitShaderBindingTable : Buffer {
		RID raytracing_pipeline_id;
		RenderingDeviceDriver::RaytracingPipelineID raytracing_pipeline;
		uint32_t index_offset = 0;
		uint32_t raytracing_pipeline_hit_group_count = 0; // Used for validation.

		Vector<uint32_t> hit_group_indices;
		uint32_t used_hit_group_count = 0;

		uint32_t first_dirty_index = UINT32_MAX;
		uint32_t last_dirty_index = 0;

		typedef RBMap<uint32_t, RBSet<uint32_t>> FreeList;
		typedef RBMap<uint32_t, uint32_t> ReverseFreeList;

		FreeList free_list;
		ReverseFreeList reverse_free_list;
	};

	RID_Owner<HitShaderBindingTable, true> hit_sbt_owner;

	RenderingDeviceDriver::BufferID _hit_sbt_buffer_create(uint32_t in_buffer_size);
	Error _hit_sbt_buffer_update(HitShaderBindingTable *in_hit_sbt, RID in_hit_sbt_id, RenderingDeviceDriver::ShaderBindingTable &out_sbt);
	void _hit_sbt_add_dirty_range(HitShaderBindingTable *in_hit_sbt, uint32_t in_offset_arg, uint32_t in_count);

public:
	RID hit_sbt_create(RID in_raytracing_pipeline, uint32_t in_initial_hit_group_capacity);
	Error hit_sbt_set_pipeline(RID in_hit_sbt, RID in_raytracing_pipeline);

	HitShaderBindingTableRange hit_sbt_range_alloc(RID in_hit_sbt, uint32_t in_hit_group_count);
	Error hit_sbt_range_free(RID in_hit_sbt, HitShaderBindingTableRange in_range_arg);
	Error hit_sbt_range_update(RID in_hit_sbt, HitShaderBindingTableRange in_range_arg, uint32_t in_hit_group_offset, Span<uint32_t> in_hit_group_indices);

	/*************************/
	/**** DRAW LISTS (II) ****/
	/*************************/

private:
	// Draw list contains both the command buffer
	// used for drawing as well as a LOT of
	// information used for validation. This
	// validation is cheap so most of it can
	// also run in release builds.

	struct DrawList {
		Rect2i viewport;
		bool active = false;

		struct SetState {
			uint32_t pipeline_expected_format = 0;
			uint32_t uniform_set_format = 0;
			RenderingDeviceDriver::UniformSetID uniform_set_driver_id;
			RID uniform_set;
			bool bound = false;
		};

		struct State {
			SetState sets[MAX_UNIFORM_SETS];
			uint32_t set_count = 0;
			RID pipeline;
			RID pipeline_shader;
			RenderingDeviceDriver::ShaderID pipeline_shader_driver_id;
			uint32_t pipeline_shader_layout_hash = 0;
			uint32_t pipeline_push_constant_size = 0;
			RID vertex_array;
			RID index_array;
			uint32_t draw_count = 0;
		} state;

#ifdef DEBUG_ENABLED
		struct Validation {
			// Actual render pass values.
			uint32_t dynamic_state = 0;
			VertexFormatID vertex_format = INVALID_ID;
			uint32_t vertex_array_size = 0;
			uint32_t vertex_max_instances_allowed = 0xFFFFFFFF;
			bool index_buffer_uses_restart_indices = false;
			uint32_t index_array_count = 0;
			uint32_t index_array_max_index = 0;
			Vector<uint32_t> set_formats;
			Vector<bool> set_bound;
			Vector<RID> set_rids;
			// Last pipeline set values.
			bool pipeline_active = false;
			uint32_t pipeline_dynamic_state = 0;
			VertexFormatID pipeline_vertex_format = INVALID_ID;
			RID pipeline_shader;
			bool pipeline_uses_restart_indices = false;
			uint32_t pipeline_primitive_divisor = 0;
			uint32_t pipeline_primitive_minimum = 0;
			uint32_t pipeline_push_constant_size = 0;
			bool pipeline_push_constant_supplied = false;
		} validation;
#else
		struct Validation {
			uint32_t vertex_array_size = 0;
			uint32_t index_array_count = 0;
		} validation;
#endif
	};

	DrawList draw_list;
	uint32_t draw_list_subpass_count = 0;
#ifdef DEBUG_ENABLED
	FramebufferFormatID draw_list_framebuffer_format = INVALID_ID;
#endif
	uint32_t draw_list_current_subpass = 0;

	LocalVector<RID> draw_list_bound_textures;

	void _draw_list_start(const Rect2i &in_viewport);
	void _draw_list_end(Rect2i *out_last_viewport = nullptr);

public:
	enum DrawFlags {
		DRAW_DEFAULT_ALL = 0,
		DRAW_CLEAR_COLOR_0 = (1 << 0),
		DRAW_CLEAR_COLOR_1 = (1 << 1),
		DRAW_CLEAR_COLOR_2 = (1 << 2),
		DRAW_CLEAR_COLOR_3 = (1 << 3),
		DRAW_CLEAR_COLOR_4 = (1 << 4),
		DRAW_CLEAR_COLOR_5 = (1 << 5),
		DRAW_CLEAR_COLOR_6 = (1 << 6),
		DRAW_CLEAR_COLOR_7 = (1 << 7),
		DRAW_CLEAR_COLOR_MASK = 0xFF,
		DRAW_CLEAR_COLOR_ALL = DRAW_CLEAR_COLOR_MASK,
		DRAW_IGNORE_COLOR_0 = (1 << 8),
		DRAW_IGNORE_COLOR_1 = (1 << 9),
		DRAW_IGNORE_COLOR_2 = (1 << 10),
		DRAW_IGNORE_COLOR_3 = (1 << 11),
		DRAW_IGNORE_COLOR_4 = (1 << 12),
		DRAW_IGNORE_COLOR_5 = (1 << 13),
		DRAW_IGNORE_COLOR_6 = (1 << 14),
		DRAW_IGNORE_COLOR_7 = (1 << 15),
		DRAW_IGNORE_COLOR_MASK = 0xFF00,
		DRAW_IGNORE_COLOR_ALL = DRAW_IGNORE_COLOR_MASK,
		DRAW_CLEAR_DEPTH = (1 << 16),
		DRAW_IGNORE_DEPTH = (1 << 17),
		DRAW_CLEAR_STENCIL = (1 << 18),
		DRAW_IGNORE_STENCIL = (1 << 19),
		DRAW_CLEAR_ALL = DRAW_CLEAR_COLOR_ALL | DRAW_CLEAR_DEPTH | DRAW_CLEAR_STENCIL,
		DRAW_IGNORE_ALL = DRAW_IGNORE_COLOR_ALL | DRAW_IGNORE_DEPTH | DRAW_IGNORE_STENCIL
	};

	/**
	 * @param in_clear_color Must use linear encoding when HDR 2D is active.
	 */
	DrawListID draw_list_begin_for_screen(DisplaySystemEnums::WindowID in_screen = 0, const Color &in_clear_color = Color());
	/**
	 * @param in_clear_color_values Color values must use linear encoding when HDR 2D is active.
	 */
	DrawListID draw_list_begin(RID in_framebuffer, BitField<DrawFlags> in_draw_flags = DRAW_DEFAULT_ALL, VectorView<Color> in_clear_color_values = VectorView<Color>(), float in_clear_depth_value = 1.0f, uint32_t in_clear_stencil_value = 0, const Rect2 &in_region_arg = Rect2(), uint32_t in_breadcrumb = 0);
	DrawListID _draw_list_begin_bind(RID in_framebuffer, BitField<DrawFlags> in_draw_flags = DRAW_DEFAULT_ALL, const Vector<Color> &in_clear_color_values = Vector<Color>(), float in_clear_depth_value = 1.0f, uint32_t in_clear_stencil_value = 0, const Rect2 &in_region_arg = Rect2(), uint32_t in_breadcrumb = 0);

	void draw_list_set_blend_constants(DrawListID in_list_arg, const Color &in_color);
	void draw_list_bind_render_pipeline(DrawListID in_list_arg, RID in_render_pipeline);
	void draw_list_bind_uniform_set(DrawListID in_list_arg, RID in_uniform_set, uint32_t in_index);
	void draw_list_bind_vertex_array(DrawListID in_list_arg, RID in_vertex_array);
	void draw_list_bind_vertex_buffers_format(DrawListID in_list_arg, VertexFormatID in_vertex_format, uint32_t in_vertex_count, const Span<RID> &in_vertex_buffers, const Span<uint64_t> &in_offsets = Vector<uint64_t>());
	void draw_list_bind_index_array(DrawListID in_list_arg, RID in_index_array);
	void draw_list_set_line_width(DrawListID in_list_arg, float in_width_arg);
	void draw_list_set_push_constant(DrawListID in_list_arg, const void *in_data_arg, uint32_t in_data_size);

	void draw_list_draw(DrawListID in_list_arg, bool in_use_indices, uint32_t in_instances = 1, uint32_t in_procedural_vertices = 0);
	void draw_list_draw_indirect(DrawListID in_list_arg, bool in_use_indices, RID in_buffer_arg, uint32_t in_offset_arg = 0, uint32_t in_draw_count = 1, uint32_t in_stride_arg = 0);

	void draw_list_set_viewport(DrawListID in_list_arg, const Rect2i &in_rect_arg);
	void draw_list_enable_scissor(DrawListID in_list_arg, const Rect2 &in_rect_arg);
	void draw_list_disable_scissor(DrawListID in_list_arg);

	uint32_t draw_list_get_current_pass();
	DrawListID draw_list_switch_to_next_pass();

	void draw_list_end();

private:
	/**************************/
	/**** RAYTRACING LISTS ****/
	/**************************/

	struct RaytracingList {
		bool active = false;
		struct SetState {
			uint32_t pipeline_expected_format = 0;
			uint32_t uniform_set_format = 0;
			RenderingDeviceDriver::UniformSetID uniform_set_driver_id;
			RID uniform_set;
			bool bound = false;
		};

		struct State {
			SetState sets[MAX_UNIFORM_SETS];
			uint32_t set_count = 0;
			RID pipeline;
			RenderingDeviceDriver::RaytracingPipelineID pipeline_driver_id;
			RID layout_defining_shader;
			RenderingDeviceDriver::ShaderID layout_defining_shader_driver_id;
			uint32_t layout_defining_shader_layout_hash = 0;
			uint8_t push_constant_data[MAX_PUSH_CONSTANT_SIZE] = {};
			uint32_t push_constant_size = 0;
			RenderingDeviceDriver::BufferID sbt_buffer;
			uint32_t raygen_shader_count = 0;
			uint32_t miss_shader_count = 0;
			uint32_t trace_count = 0;
		} state;

#ifdef DEBUG_ENABLED
		struct Validation {
			bool active = true; // Means command buffer was not closed, so you can keep adding things.
			Vector<uint32_t> set_formats;
			Vector<bool> set_bound;
			Vector<RID> set_rids;
			// Last pipeline set values.
			bool pipeline_active = false;
			RID pipeline_shader;
			uint32_t invalid_set_from = 0;
			uint32_t pipeline_push_constant_size = 0;
			bool pipeline_push_constant_supplied = false;
		} validation;
#endif
	};

	RaytracingList raytracing_list;
	RaytracingList::State raytracing_list_barrier_state;

public:
	RaytracingListID raytracing_list_begin();
	void raytracing_list_bind_raytracing_pipeline(RaytracingListID in_list_arg, RID in_raytracing_pipeline);
	void raytracing_list_bind_uniform_set(RaytracingListID in_list_arg, RID in_uniform_set, uint32_t in_index);
	void raytracing_list_set_push_constant(RaytracingListID in_list_arg, const void *in_data_arg, uint32_t in_data_size);
	void raytracing_list_trace_rays(RaytracingListID in_list_arg, uint32_t in_raygen_shader_index, RID in_hit_sbt, uint32_t in_width_arg, uint32_t in_height_arg, uint32_t in_depth);
	void raytracing_list_end();

private:
	/***********************/
	/**** COMPUTE LISTS ****/
	/***********************/

	struct ComputeList {
		bool active = false;
		struct SetState {
			uint32_t pipeline_expected_format = 0;
			uint32_t uniform_set_format = 0;
			RenderingDeviceDriver::UniformSetID uniform_set_driver_id;
			RID uniform_set;
			bool bound = false;
		};

		struct State {
			SetState sets[MAX_UNIFORM_SETS];
			uint32_t set_count = 0;
			RID pipeline;
			RID pipeline_shader;
			RenderingDeviceDriver::ShaderID pipeline_shader_driver_id;
			uint32_t pipeline_shader_layout_hash = 0;
			uint32_t pipeline_push_constant_size = 0;
			uint32_t local_group_size[3] = { 0, 0, 0 };
			uint8_t push_constant_data[MAX_PUSH_CONSTANT_SIZE] = {};
			uint32_t push_constant_size = 0;
			uint32_t dispatch_count = 0;
		} state;

#ifdef DEBUG_ENABLED
		struct Validation {
			Vector<uint32_t> set_formats;
			Vector<bool> set_bound;
			Vector<RID> set_rids;
			// Last pipeline set values.
			bool pipeline_active = false;
			RID pipeline_shader;
			uint32_t invalid_set_from = 0;
			uint32_t pipeline_push_constant_size = 0;
			bool pipeline_push_constant_supplied = false;
		} validation;
#endif
	};

	ComputeList compute_list;
	ComputeList::State compute_list_barrier_state;

public:
	ComputeListID compute_list_begin();
	void compute_list_bind_compute_pipeline(ComputeListID in_list_arg, RID in_compute_pipeline);
	void compute_list_bind_uniform_set(ComputeListID in_list_arg, RID in_uniform_set, uint32_t in_index);
	void compute_list_set_push_constant(ComputeListID in_list_arg, const void *in_data_arg, uint32_t in_data_size);
	void compute_list_dispatch(ComputeListID in_list_arg, uint32_t in_x_groups, uint32_t in_y_groups, uint32_t in_z_groups);
	void compute_list_dispatch_threads(ComputeListID in_list_arg, uint32_t in_x_threads, uint32_t in_y_threads, uint32_t in_z_threads);
	void compute_list_dispatch_indirect(ComputeListID in_list_arg, RID in_buffer_arg, uint32_t in_offset_arg);
	void compute_list_add_barrier(ComputeListID in_list_arg);

	void compute_list_end();

private:
	/*************************/
	/**** TRANSFER WORKER ****/
	/*************************/

	struct TransferWorker {
		uint32_t index = 0;
		RenderingDeviceDriver::BufferID staging_buffer;
		uint32_t max_transfer_size = 0;
		uint32_t staging_buffer_size_in_use = 0;
		uint32_t staging_buffer_size_allocated = 0;
		RenderingDeviceDriver::CommandBufferID command_buffer;
		RenderingDeviceDriver::CommandPoolID command_pool;
		RenderingDeviceDriver::FenceID command_fence;
		LocalVector<RenderingDeviceDriver::TextureBarrier> texture_barriers;
		bool recording = false;
		bool submitted = false;
		BinaryMutex thread_mutex;
		uint64_t operations_processed = 0;
		uint64_t operations_submitted = 0;
		uint64_t operations_counter = 0;
		BinaryMutex operations_mutex;
	};

	TightLocalVector<TransferWorker *> transfer_worker_pool;
	uint32_t transfer_worker_pool_size = 0;
	uint32_t transfer_worker_pool_max_size = 1;
	TightLocalVector<uint64_t> transfer_worker_operation_used_by_draw;
	LocalVector<uint32_t> transfer_worker_pool_available_list;
	LocalVector<RenderingDeviceDriver::TextureBarrier> transfer_worker_pool_texture_barriers;
	BinaryMutex transfer_worker_pool_mutex;
	BinaryMutex transfer_worker_pool_texture_barriers_mutex;
	ConditionVariable transfer_worker_pool_condition;

	TransferWorker *_acquire_transfer_worker(uint32_t in_transfer_size, uint32_t in_required_align, uint32_t &out_staging_offset);
	void _release_transfer_worker(TransferWorker *in_transfer_worker);
	void _end_transfer_worker(TransferWorker *in_transfer_worker);
	void _submit_transfer_worker(TransferWorker *in_transfer_worker, VectorView<RenderingDeviceDriver::SemaphoreID> in_signal_semaphores = VectorView<RenderingDeviceDriver::SemaphoreID>());
	void _wait_for_transfer_worker(TransferWorker *in_transfer_worker);
	void _flush_barriers_for_transfer_worker(TransferWorker *in_transfer_worker);
	void _check_transfer_worker_operation(uint32_t in_transfer_worker_index, uint64_t in_transfer_worker_operation);
	void _check_transfer_worker_buffer(Buffer *in_buffer_arg);
	void _check_transfer_worker_texture(Texture *in_texture);
	void _check_transfer_worker_vertex_array(VertexArray *in_vertex_array);
	void _check_transfer_worker_index_array(IndexArray *in_index_array);
	void _submit_transfer_workers(RenderingDeviceDriver::CommandBufferID in_draw_command_buffer = RenderingDeviceDriver::CommandBufferID());
	void _submit_transfer_barriers(RenderingDeviceDriver::CommandBufferID in_draw_command_buffer);
	void _wait_for_transfer_workers();
	void _free_transfer_workers();

	/***********************/
	/**** COMMAND GRAPH ****/
	/***********************/

	bool _texture_make_mutable(Texture *in_texture, RID in_texture_id);
	bool _buffer_make_mutable(Buffer *in_buffer_arg, RID in_buffer_id);
	bool _vertex_array_make_mutable(VertexArray *in_vertex_array, RID in_resource_id, RDG::ResourceTracker *in_resource_tracker);
	bool _index_array_make_mutable(IndexArray *in_index_array, RDG::ResourceTracker *in_resource_tracker);
	bool _uniform_set_make_mutable(UniformSet *in_uniform_set, RID in_resource_id, RDG::ResourceTracker *in_resource_tracker);
	bool _acceleration_structure_make_mutable(AccelerationStructure *in_acceleration_structure, RID in_resource_id, RDG::ResourceTracker *in_resource_tracker);
	bool _dependency_make_mutable(RID in_id_arg, RID in_resource_id, RDG::ResourceTracker *in_resource_tracker);
	bool _dependencies_make_mutable_recursive(RID in_id_arg, RDG::ResourceTracker *in_resource_tracker);
	bool _dependencies_make_mutable(RID in_id_arg, RDG::ResourceTracker *in_resource_tracker);

	RenderingDeviceGraph draw_graph;

#ifdef DEBUG_ENABLED
	bool draw_graph_reorder_commands = true;
	bool draw_graph_full_barriers = false;

	void _configure_draw_graph_flags();
#endif

	/**************************/
	/**** QUEUE MANAGEMENT ****/
	/**************************/

	RenderingDeviceDriver::CommandQueueFamilyID main_queue_family;
	RenderingDeviceDriver::CommandQueueFamilyID transfer_queue_family;
	RenderingDeviceDriver::CommandQueueFamilyID present_queue_family;
	RenderingDeviceDriver::CommandQueueID main_queue;
	RenderingDeviceDriver::CommandQueueID transfer_queue;
	RenderingDeviceDriver::CommandQueueID present_queue;

	/**************************/
	/**** FRAME MANAGEMENT ****/
	/**************************/

	// This is the frame structure. There are normally
	// 3 of these (used for triple buffering), or 2
	// (double buffering). They are cycled constantly.
	//
	// It contains two command buffers, one that is
	// used internally for setting up (creating stuff)
	// and another used mostly for drawing.
	//
	// They also contains a list of things that need
	// to be disposed of when deleted, which can't
	// happen immediately due to the asynchronous
	// nature of the GPU. They will get deleted
	// when the frame is cycled.

	struct Frame {
		// List in usage order, from last to free to first to free.
		List<Buffer> buffers_to_dispose_of;
		List<Texture> textures_to_dispose_of;
		List<Framebuffer> framebuffers_to_dispose_of;
		List<RenderingDeviceDriver::SamplerID> samplers_to_dispose_of;
		List<Shader> shaders_to_dispose_of;
		List<UniformSet> uniform_sets_to_dispose_of;
		List<RenderPipeline> render_pipelines_to_dispose_of;
		List<ComputePipeline> compute_pipelines_to_dispose_of;
		List<AccelerationStructure> acceleration_structures_to_dispose_of;
		List<RaytracingPipeline> raytracing_pipelines_to_dispose_of;

		// Pending asynchronous data transfer for buffers.
		LocalVector<RenderingDeviceDriver::BufferID> download_buffer_staging_buffers;
		LocalVector<RenderingDeviceDriver::BufferCopyRegion> download_buffer_copy_regions;
		LocalVector<BufferGetDataRequest> download_buffer_get_data_requests;

		// Pending asynchronous data transfer for textures.
		LocalVector<RenderingDeviceDriver::BufferID> download_texture_staging_buffers;
		LocalVector<RenderingDeviceDriver::BufferTextureCopyRegion> download_buffer_texture_copy_regions;
		LocalVector<uint32_t> download_texture_mipmap_offsets;
		LocalVector<TextureGetDataRequest> download_texture_get_data_requests;

		// The command pool used by the command buffer.
		RenderingDeviceDriver::CommandPoolID command_pool;

		// The command buffer used by the main thread when recording the frame.
		RenderingDeviceDriver::CommandBufferID command_buffer;

		// Signaled by the command buffer submission. Present must wait on this semaphore.
		RenderingDeviceDriver::SemaphoreID semaphore;

		// Signaled by the command buffer submission. Must wait on this fence before beginning command recording for the frame.
		RenderingDeviceDriver::FenceID fence;
		bool fence_signaled = false;

		// Semaphores the frame must wait on before executing the command buffer.
		LocalVector<RenderingDeviceDriver::SemaphoreID> semaphores_to_wait_on;

		// Swap chains prepared for drawing during the frame that must be presented.
		LocalVector<RenderingDeviceDriver::SwapChainID> swap_chains_to_present;

		// Semaphores the transfer workers can use to wait before rendering the frame.
		// This must have the same size of the transfer worker pool.
		TightLocalVector<RenderingDeviceDriver::SemaphoreID> transfer_worker_semaphores;

		// Extra command buffer pool used for driver workarounds or to reduce GPU bubbles by
		// splitting the final render pass to the swapchain into its own cmd buffer.
		RDG::CommandBufferPool command_buffer_pool;

		struct Timestamp {
			String description;
			uint64_t value = 0;
		};

		RenderingDeviceDriver::QueryPoolID timestamp_pool;

		TightLocalVector<String> timestamp_names;
		TightLocalVector<uint64_t> timestamp_cpu_values;
		uint32_t timestamp_count = 0;
		TightLocalVector<String> timestamp_result_names;
		TightLocalVector<uint64_t> timestamp_cpu_result_values;
		TightLocalVector<uint64_t> timestamp_result_values;
		uint32_t timestamp_result_count = 0;
		uint64_t index = 0;
	};

	uint32_t max_timestamp_query_elements = 0;

	int frame = 0;
	TightLocalVector<Frame> frames;
	uint64_t frames_drawn = 0;

	// Whenever logic/physics request a graphics operation (not just deleting a resource) that requires
	// us to flush all graphics commands, we must set frames_pending_resources_for_processing = frames.size().
	// This is important for when the user requested for the logic loop to still be updated while
	// graphics should not (e.g. headless Multiplayer servers, minimized windows that need to still
	// process something on the background).
	uint32_t frames_pending_resources_for_processing = 0u;

public:
	bool has_pending_resources_for_processing() const { return frames_pending_resources_for_processing != 0u; }

private:
	void _free_pending_resources(int in_frame_arg);

	SafeNumeric<uint64_t> texture_memory;
	SafeNumeric<uint64_t> buffer_memory;

protected:
	void execute_chained_cmds(bool in_present_swap_chain,
			RenderingDeviceDriver::FenceID in_draw_fence,
			RenderingDeviceDriver::SemaphoreID in_dst_draw_semaphore_to_signal);

public:
	void _free_internal(RID in_id_arg);
	void _begin_frame(bool in_presented = false);
	void _end_frame();
	void _execute_frame(bool in_present);
	void _stall_for_frame(uint32_t in_frame_arg);
	void _stall_for_previous_frames();
	void _flush_and_stall_for_all_frames(bool in_begin_frame = true);

	template <typename T>
	void _free_rids(T &in_owner, const char *in_type_arg);

#ifdef DEV_ENABLED
	HashMap<RID, String> resource_names;
#endif

public:
	Error initialize(RenderingContextDriver *in_context_arg, DisplaySystemEnums::WindowID in_main_window = DisplaySystemEnums::INVALID_WINDOW_ID);
	void finalize();

	void _set_max_fps(int in_max_fps);

	void free_rid(RID in_rid);
	void texture_replace_rid(RID in_old_texture, RID in_new_texture);

	/****************/
	/**** Timing ****/
	/****************/

	void capture_timestamp(const String &in_name_arg);
	uint32_t get_captured_timestamps_count() const;
	uint64_t get_captured_timestamps_frame() const;
	uint64_t get_captured_timestamp_gpu_time(uint32_t in_index) const;
	uint64_t get_captured_timestamp_cpu_time(uint32_t in_index) const;
	String get_captured_timestamp_name(uint32_t in_index) const;

	/****************/
	/**** LIMITS ****/
	/****************/

	uint64_t limit_get(Limit in_limit) const;

	void swap_buffers(bool in_present);

	uint32_t get_frame_delay() const;

	void submit();
	void sync();

	enum MemoryType {
		MEMORY_TEXTURES,
		MEMORY_BUFFERS,
		MEMORY_TOTAL
	};

	uint64_t get_memory_usage(MemoryType in_type_arg) const;

	RenderingDevice *create_local_device();

	void set_resource_name(RID in_id_arg, const String &in_name_arg);

	void _draw_command_begin_label(String in_label_name, const Color &in_color = Color(1, 1, 1, 1));
	void draw_command_begin_label(const Span<char> in_label_name, const Color &in_color = Color(1, 1, 1, 1));
	void draw_command_end_label();

	String get_device_vendor_name() const;
	String get_device_name() const;
	RenderingDeviceEnums::DeviceType get_device_type() const;
	String get_device_api_name() const;
	String get_device_api_version() const;
	String get_device_pipeline_cache_uuid() const;

	DriverWorkarounds get_driver_workarounds() const;

	uint64_t get_frames_drawn() const { return frames_drawn; }

	bool is_composite_alpha_supported() const;

	uint64_t get_driver_resource(DriverResource in_resource, RID in_rid = RID(), uint64_t in_index = 0);

	String get_driver_and_device_memory_report() const;

	String get_tracked_object_name(uint32_t in_type_index) const;
	uint64_t get_tracked_object_type_count() const;

	uint64_t get_driver_total_memory() const;
	uint64_t get_driver_allocation_count() const;
	uint64_t get_driver_memory_by_object_type(uint32_t in_type_arg) const;
	uint64_t get_driver_allocs_by_object_type(uint32_t in_type_arg) const;

	uint64_t get_device_total_memory() const;
	uint64_t get_device_allocation_count() const;
	uint64_t get_device_memory_by_object_type(uint32_t in_type_arg) const;
	uint64_t get_device_allocs_by_object_type(uint32_t in_type_arg) const;

	static RenderingDevice *get_singleton();

	void make_current();

	RenderingDevice();
	~RenderingDevice();

private:
	/*****************/
	/**** BINDERS ****/
	/*****************/

	RID _texture_create(const Ref<RDTextureFormat> &in_format_arg, const Ref<RDTextureView> &in_view, const TypedArray<PackedByteArray> &in_data_arg = Array());
	RID _texture_create_shared(const Ref<RDTextureView> &in_view, RID in_with_texture);
	RID _texture_create_shared_from_slice(const Ref<RDTextureView> &in_view, RID in_with_texture, uint32_t in_layer, uint32_t in_mipmap, uint32_t in_mipmaps = 1, TextureSliceType in_slice_type = TEXTURE_SLICE_2D, uint32_t in_layers = 0);
	Ref<RDTextureFormat> _texture_get_format(RID in_rd_texture);

	FramebufferFormatID _framebuffer_format_create(const TypedArray<RDAttachmentFormat> &in_attachments, uint32_t in_view_count);
	FramebufferFormatID _framebuffer_format_create_multipass(const TypedArray<RDAttachmentFormat> &in_attachments, const TypedArray<RDFramebufferPass> &in_passes, uint32_t in_view_count);
	RID _framebuffer_create(const TypedArray<RID> &in_textures, FramebufferFormatID in_format_check = INVALID_ID, uint32_t in_view_count = 1);
	RID _framebuffer_create_multipass(const TypedArray<RID> &in_textures, const TypedArray<RDFramebufferPass> &in_passes, FramebufferFormatID in_format_check = INVALID_ID, uint32_t in_view_count = 1);

	RID _sampler_create(const Ref<RDSamplerState> &in_state_arg);

	VertexFormatID _vertex_format_create(const TypedArray<RDVertexAttribute> &in_vertex_formats);
	RID _vertex_array_create(uint32_t in_vertex_count, VertexFormatID in_vertex_format, const TypedArray<RID> &in_src_buffers, const Vector<int64_t> &in_offsets = Vector<int64_t>());
	void _draw_list_bind_vertex_buffers_format(DrawListID in_list_arg, VertexFormatID in_vertex_format, uint32_t in_vertex_count, const TypedArray<RID> &in_vertex_buffers, const Vector<int64_t> &in_offsets = Vector<int64_t>());

	Ref<RDShaderSPIRV> _shader_compile_spirv_from_source(const Ref<RDShaderSource> &in_source, bool in_allow_cache = true);
	Vector<uint8_t> _shader_compile_binary_from_spirv(const Ref<RDShaderSPIRV> &in_bytecode, const String &in_shader_name = "");
	RID _shader_create_from_spirv(const Ref<RDShaderSPIRV> &in_spirv, const String &in_shader_name = "");

	RID _uniform_set_create(const TypedArray<RDUniform> &in_uniforms, RID in_shader, uint32_t in_shader_set);

	Error _buffer_update_bind(RID in_buffer_arg, uint32_t in_offset_arg, uint32_t in_size_arg, const Vector<uint8_t> &in_data_arg);

	RID _blas_create(const TypedArray<RDAccelerationStructureGeometry> &in_geometries, BitField<AccelerationStructureFlagBits> in_flags_arg);
	Error _tlas_build(RID in_tlas, const TypedArray<RDAccelerationStructureInstance> &in_instances);

	Error _hit_sbt_range_update(RID in_hit_sbt, HitShaderBindingTableRange in_range_arg, uint32_t in_offset_arg, const Vector<int32_t> &in_hit_group_indices);

	RID _render_pipeline_create(RID in_shader, FramebufferFormatID in_framebuffer_format, VertexFormatID in_vertex_format, RenderPrimitive in_render_primitive, const Ref<RDPipelineRasterizationState> &in_rasterization_state, const Ref<RDPipelineMultisampleState> &in_multisample_state, const Ref<RDPipelineDepthStencilState> &in_depth_stencil_state, const Ref<RDPipelineColorBlendState> &in_blend_state, BitField<PipelineDynamicStateFlags> in_dynamic_state_flags, uint32_t in_for_render_pass, const TypedArray<RDPipelineSpecializationConstant> &in_specialization_constants);
	RID _compute_pipeline_create(RID in_shader, const TypedArray<RDPipelineSpecializationConstant> &in_specialization_constants);
	RID _raytracing_pipeline_create(const TypedArray<RDPipelineShader> &in_raygen_shaders, const TypedArray<RDPipelineShader> &in_miss_shaders, const TypedArray<RDHitGroup> &in_hit_groups, uint32_t in_max_trace_recursion_depth);

	void _draw_list_set_push_constant(DrawListID in_list_arg, const Vector<uint8_t> &in_data_arg, uint32_t in_data_size);
	void _compute_list_set_push_constant(ComputeListID in_list_arg, const Vector<uint8_t> &in_data_arg, uint32_t in_data_size);
	void _raytracing_list_set_push_constant(RaytracingListID in_list_arg, const Vector<uint8_t> &in_data_arg, uint32_t in_data_size);
};

VARIANT_ENUM_CAST_EXT(RenderingDeviceEnums::DeviceType, RenderingDevice::DeviceType)
DECLARE_VARIANT_ENUM(RenderingDevice::DriverResource)
DECLARE_VARIANT_ENUM(RenderingDevice::ShaderStage)
DECLARE_VARIANT_ENUM(RenderingDevice::ShaderLanguage)
DECLARE_VARIANT_ENUM(RenderingDevice::CompareOperator)
DECLARE_VARIANT_ENUM(RenderingDevice::DataFormat)
DECLARE_VARIANT_ENUM(RenderingDevice::TextureType)
DECLARE_VARIANT_ENUM(RenderingDevice::TextureSamples)
DECLARE_VARIANT_BITFIELD(RenderingDevice::TextureUsageBits)
DECLARE_VARIANT_ENUM(RenderingDevice::TextureSwizzle)
DECLARE_VARIANT_ENUM(RenderingDevice::TextureSliceType)
DECLARE_VARIANT_ENUM(RenderingDevice::SamplerFilter)
DECLARE_VARIANT_ENUM(RenderingDevice::SamplerRepeatMode)
DECLARE_VARIANT_ENUM(RenderingDevice::SamplerBorderColor)
DECLARE_VARIANT_ENUM(RenderingDevice::VertexFrequency)
DECLARE_VARIANT_ENUM(RenderingDevice::IndexBufferFormat)
DECLARE_VARIANT_BITFIELD(RenderingDevice::StorageBufferUsage)
DECLARE_VARIANT_BITFIELD(RenderingDevice::BufferCreationBits)
DECLARE_VARIANT_BITFIELD(RenderingDevice::AccelerationStructureFlagBits)
DECLARE_VARIANT_BITFIELD(RenderingDevice::AccelerationStructureGeometryFlagBits)
DECLARE_VARIANT_BITFIELD(RenderingDevice::AccelerationStructureInstanceFlagBits)
DECLARE_VARIANT_ENUM(RenderingDevice::UniformType)
DECLARE_VARIANT_ENUM(RenderingDevice::RenderPrimitive)
DECLARE_VARIANT_ENUM(RenderingDevice::PolygonCullMode)
DECLARE_VARIANT_ENUM(RenderingDevice::PolygonFrontFace)
DECLARE_VARIANT_ENUM(RenderingDevice::StencilOperation)
DECLARE_VARIANT_ENUM(RenderingDevice::LogicOperation)
DECLARE_VARIANT_ENUM(RenderingDevice::BlendFactor)
DECLARE_VARIANT_ENUM(RenderingDevice::BlendOperation)
DECLARE_VARIANT_BITFIELD(RenderingDevice::PipelineDynamicStateFlags)
DECLARE_VARIANT_ENUM(RenderingDevice::PipelineSpecializationConstantType)
DECLARE_VARIANT_ENUM(RenderingDevice::Limit)
DECLARE_VARIANT_ENUM(RenderingDevice::MemoryType)
DECLARE_VARIANT_ENUM(RenderingDevice::Features)
DECLARE_VARIANT_ENUM(RenderingDevice::BreadcrumbMarker)
DECLARE_VARIANT_BITFIELD(RenderingDevice::DrawFlags);
