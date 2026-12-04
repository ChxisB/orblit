/**************************************************************************/
/*  metal_objects_shared.h                                                */

#pragma once

#include "backends/metal/metal_allocator.h"
#include "backends/metal/metal_device_properties.h"
#include "backends/metal/metal_utils.h"
#include "backends/metal/pixel_formats.h"
#include "backends/metal/rendering_shader_container_metal.h"
#include "backends/metal/sha256_digest.h"

#ifdef DEBUG_ENABLED
#include "core/os/os.h"
#endif

#include <CoreFoundation/CoreFoundation.h>

#include <memory>
#include <optional>

class RenderingDeviceDriverMetal;

enum ShaderStageUsage : uint32_t {
	None = 0,
	Vertex = RenderingDeviceDriver::SHADER_STAGE_VERTEX_BIT,
	Fragment = RenderingDeviceDriver::SHADER_STAGE_FRAGMENT_BIT,
	TesselationControl = RenderingDeviceDriver::SHADER_STAGE_TESSELATION_CONTROL_BIT,
	TesselationEvaluation = RenderingDeviceDriver::SHADER_STAGE_TESSELATION_EVALUATION_BIT,
	Compute = RenderingDeviceDriver::SHADER_STAGE_COMPUTE_BIT,
};

_FORCE_INLINE_ ShaderStageUsage &operator|=(ShaderStageUsage &in_a_arg, int in_b_arg) {
	in_a_arg = ShaderStageUsage(uint32_t(in_a_arg) | uint32_t(in_b_arg));
	return in_a_arg;
}

struct ClearAttKey {
	const static uint32_t COLOR_COUNT = MAX_COLOR_ATTACHMENT_COUNT;
	const static uint32_t DEPTH_INDEX = COLOR_COUNT;
	const static uint32_t STENCIL_INDEX = DEPTH_INDEX + 1;
	const static uint32_t ATTACHMENT_COUNT = STENCIL_INDEX + 1;

	enum Flags : uint16_t {
		CLEAR_FLAGS_NONE = 0,
		CLEAR_FLAGS_LAYERED = 1 << 0,
	};

	Flags flags = CLEAR_FLAGS_NONE;
	uint16_t sample_count = 0;
	uint16_t pixel_formats[ATTACHMENT_COUNT] = { 0 };

	_FORCE_INLINE_ void set_color_format(uint32_t in_idx_arg, MTL::PixelFormat in_fmt) { pixel_formats[in_idx_arg] = in_fmt; }
	_FORCE_INLINE_ void set_depth_format(MTL::PixelFormat in_fmt) { pixel_formats[DEPTH_INDEX] = in_fmt; }
	_FORCE_INLINE_ void set_stencil_format(MTL::PixelFormat in_fmt) { pixel_formats[STENCIL_INDEX] = in_fmt; }
	_FORCE_INLINE_ MTL::PixelFormat depth_format() const { return (MTL::PixelFormat)pixel_formats[DEPTH_INDEX]; }
	_FORCE_INLINE_ MTL::PixelFormat stencil_format() const { return (MTL::PixelFormat)pixel_formats[STENCIL_INDEX]; }
	_FORCE_INLINE_ void enable_layered_rendering() { flags::set(flags, CLEAR_FLAGS_LAYERED); }

	_FORCE_INLINE_ bool is_enabled(uint32_t in_idx_arg) const { return pixel_formats[in_idx_arg] != 0; }

	_FORCE_INLINE_ bool has_color_attachment() const {
		for (uint32_t i = 0; i < COLOR_COUNT; i++) {
			if (is_enabled(i)) {
				return true;
			}
		}
		return false;
	}
	_FORCE_INLINE_ bool is_depth_enabled() const { return pixel_formats[DEPTH_INDEX] != 0; }
	_FORCE_INLINE_ bool is_stencil_enabled() const { return pixel_formats[STENCIL_INDEX] != 0; }
	_FORCE_INLINE_ bool is_layered_rendering_enabled() const { return flags::any(flags, CLEAR_FLAGS_LAYERED); }

	_FORCE_INLINE_ bool operator==(const ClearAttKey &in_rhs) const {
		return memcmp(this, &in_rhs, sizeof(ClearAttKey)) == 0;
	}

	uint32_t hash() const {
		uint32_t h = hash_murmur3_one_32(flags);
		h = hash_murmur3_one_32(sample_count, h);
		h = hash_murmur3_buffer(pixel_formats, ATTACHMENT_COUNT * sizeof(pixel_formats[0]), h);
		return hash_fmix32(h);
	}
};

#pragma mark - Cached Buffer

struct API_AVAILABLE(macos(11.0), ios(14.0), tvos(14.0), visionos(2.0)) MDCachedBuffer {
	MTL::Buffer *buffer = nullptr;
	void *contents = nullptr;
	uint64_t gpu_address = 0;
	NS::UInteger length = 0;

	MDCachedBuffer() = default;

	explicit MDCachedBuffer(MTL::Buffer *in_buffer_arg) :
			buffer(in_buffer_arg),
			contents(in_buffer_arg->contents()),
			length(in_buffer_arg->length()) {
		if (__builtin_available(macOS 13.0, iOS 16.0, tvOS 16.0, *)) {
			gpu_address = in_buffer_arg->gpuAddress();
		}
	}
};

#pragma mark - Ring Buffer

/// A ring buffer backed by MTLBuffer instances for transient GPU allocations.
/// Allocations are 16-byte aligned with a minimum size of 16 bytes.
/// When the current buffer is exhausted, a new buffer is allocated.
class API_AVAILABLE(macos(11.0), ios(14.0), tvos(14.0), visionos(2.0)) MDRingBuffer {
public:
	static constexpr uint32_t DEFAULT_BUFFER_SIZE = 512 * 1024;
	static constexpr uint32_t MIN_BLOCK_SIZE = 16;
	static constexpr uint32_t ALIGNMENT = 16;

	struct Allocation {
		void *ptr = nullptr;
		MTL::Buffer *buffer = nullptr;
		uint64_t gpu_address = 0;
		uint32_t offset = 0;

		_FORCE_INLINE_ bool is_valid() const { return ptr != nullptr; }
	};

private:
	MetalAllocator *allocator = nullptr;
	LocalVector<MetalBuffer> segments;
	LocalVector<MDCachedBuffer> cached_buffers;
	LocalVector<uint32_t> heads;
	uint32_t current_segment = 0;
	uint32_t buffer_size = DEFAULT_BUFFER_SIZE;

	_FORCE_INLINE_ uint32_t alloc_segment() {
		MetalBuffer segment = allocator->new_buffer(buffer_size, MTL::ResourceStorageModeShared | MTL::ResourceHazardTrackingModeUntracked);
		MTL::Buffer *buffer = segment.buffer.get();
		segments.push_back(segment);
		cached_buffers.push_back(MDCachedBuffer(buffer));
		heads.push_back(0);

		return cached_buffers.size() - 1;
	}

public:
	MDRingBuffer() = default;

	MDRingBuffer(MetalAllocator *in_allocator, uint32_t in_buffer_size = DEFAULT_BUFFER_SIZE) :
			allocator(in_allocator), buffer_size(in_buffer_size) {}

	~MDRingBuffer() {
		for (MetalBuffer &segment : segments) {
			allocator->free_buffer(segment);
		}
	}

	/// Allocates a block of memory from the ring buffer.
	/// Returns an Allocation with the pointer, buffer, and offset.
	_FORCE_INLINE_ Allocation allocate(uint32_t in_size_arg) {
		in_size_arg = MAX(in_size_arg, MIN_BLOCK_SIZE);
		in_size_arg = (in_size_arg + ALIGNMENT - 1) & ~(ALIGNMENT - 1);

		if (cached_buffers.is_empty()) {
			alloc_segment();
		}

		uint32_t aligned_head = (heads[current_segment] + ALIGNMENT - 1) & ~(ALIGNMENT - 1);

		if (aligned_head + in_size_arg > buffer_size) {
			// Current segment exhausted, try to find one with space or allocate new.
			bool found = false;
			for (uint32_t i = 0; i < cached_buffers.size(); i++) {
				uint32_t ah = (heads[i] + ALIGNMENT - 1) & ~(ALIGNMENT - 1);
				if (ah + in_size_arg <= buffer_size) {
					current_segment = i;
					aligned_head = ah;
					found = true;
					break;
				}
			}

			if (!found) {
				current_segment = alloc_segment();
				aligned_head = 0;
			}
		}

		MDCachedBuffer &cb = cached_buffers[current_segment];
		Allocation alloc;
		alloc.buffer = cb.buffer;
		alloc.offset = aligned_head;
		alloc.ptr = static_cast<uint8_t *>(cb.contents) + aligned_head;
		alloc.gpu_address = cb.gpu_address + aligned_head;
		heads[current_segment] = aligned_head + in_size_arg;

		return alloc;
	}

	/// Resets all segments for reuse. Call at frame boundaries when GPU work is complete.
	_FORCE_INLINE_ void reset() {
		for (uint32_t &head : heads) {
			head = 0;
		}
		current_segment = 0;
	}
};

#pragma mark - Resource Factory

class API_AVAILABLE(macos(11.0), ios(14.0), tvos(14.0), visionos(2.0)) MDResourceFactory {
private:
	MTL::Device *device;
	PixelFormats &pixel_formats;
	uint32_t max_buffer_count;

	NS::SharedPtr<MTL::Function> new_func(NS::String *in_source, NS::String *in_name_arg, NS::Error **in_error_arg);
	NS::SharedPtr<MTL::Function> new_clear_vert_func(ClearAttKey &in_key);
	NS::SharedPtr<MTL::Function> new_clear_frag_func(ClearAttKey &in_key);
	const char *get_format_type_string(MTL::PixelFormat in_fmt) const;

	_FORCE_INLINE_ uint32_t get_vertex_buffer_index(uint32_t in_binding) {
		return (max_buffer_count - 1) - in_binding;
	}

public:
	NS::SharedPtr<MTL::RenderPipelineState> new_clear_pipeline_state(ClearAttKey &in_key, NS::Error **in_error_arg);
	NS::SharedPtr<MTL::RenderPipelineState> new_empty_draw_pipeline_state(ClearAttKey &in_key, NS::Error **in_error_arg);
	NS::SharedPtr<MTL::DepthStencilState> new_depth_stencil_state(bool in_use_depth, bool in_use_stencil);

	MDResourceFactory(MTL::Device *in_device_arg, PixelFormats &in_pixel_formats, uint32_t in_max_buffer_count) :
			device(in_device_arg), pixel_formats(in_pixel_formats), max_buffer_count(in_max_buffer_count) {}
	~MDResourceFactory() = default;
};

class API_AVAILABLE(macos(11.0), ios(14.0), tvos(14.0), visionos(2.0)) MDResourceCache {
private:
	typedef HashMap<ClearAttKey, NS::SharedPtr<MTL::RenderPipelineState>> HashMap;
	std::unique_ptr<MDResourceFactory> resource_factory;
	HashMap clear_states;
	HashMap empty_draw_states;

	struct {
		NS::SharedPtr<MTL::DepthStencilState> all;
		NS::SharedPtr<MTL::DepthStencilState> depth_only;
		NS::SharedPtr<MTL::DepthStencilState> stencil_only;
		NS::SharedPtr<MTL::DepthStencilState> none;
	} clear_depth_stencil_state;

public:
	MTL::RenderPipelineState *get_clear_render_pipeline_state(ClearAttKey &in_key, NS::Error **in_error_arg);
	MTL::RenderPipelineState *get_empty_draw_pipeline_state(ClearAttKey &in_key, NS::Error **in_error_arg);
	MTL::DepthStencilState *get_depth_stencil_state(bool in_use_depth, bool in_use_stencil);

	explicit MDResourceCache(MTL::Device *in_device_arg, PixelFormats &in_pixel_formats, uint32_t in_max_buffer_count) :
			resource_factory(new MDResourceFactory(in_device_arg, in_pixel_formats, in_max_buffer_count)) {}
	~MDResourceCache() = default;
};

/**
 * Returns an index that can be used to map a shader stage to an index in a fixed-size array that is used for
 * a single pipeline type.
 */
_FORCE_INLINE_ static uint32_t to_index(RenderingDeviceDriver::ShaderStage in_s) {
	switch (in_s) {
		case RenderingDeviceCommons::SHADER_STAGE_VERTEX:
		case RenderingDeviceCommons::SHADER_STAGE_TESSELATION_CONTROL:
		case RenderingDeviceCommons::SHADER_STAGE_TESSELATION_EVALUATION:
		case RenderingDeviceCommons::SHADER_STAGE_COMPUTE:
		default:
			return 0;
		case RenderingDeviceCommons::SHADER_STAGE_FRAGMENT:
			return 1;
	}
}

class API_AVAILABLE(macos(11.0), ios(14.0), tvos(14.0), visionos(2.0)) MDFrameBuffer {
public:
	Size2i size;
	MTL::RasterizationRateMap *rasterization_rate_map = nullptr;

	virtual MTL::Texture *get_texture(uint32_t in_idx_arg) const = 0;
	virtual bool has_texture(uint32_t in_idx_arg) const = 0;

	virtual ~MDFrameBuffer() = default;
};

class API_AVAILABLE(macos(11.0), ios(14.0), tvos(14.0), visionos(2.0)) MDFrameBufferTexture : public MDFrameBuffer {
	Vector<MTL::Texture *> textures;

public:
	MDFrameBufferTexture(Vector<MTL::Texture *> in_textures, Size2i in_size_arg) {
		textures = in_textures;
		size = in_size_arg;
	}
	MDFrameBufferTexture() {}

	MTL::Texture *get_texture(uint32_t in_idx_arg) const override {
		return textures[in_idx_arg];
	}

	bool has_texture(uint32_t in_idx_arg) const override {
		return textures[in_idx_arg] != nullptr;
	}

	void set_texture(uint32_t in_idx_arg, MTL::Texture *in_texture) {
		textures.write[in_idx_arg] = in_texture;
	}

	void unset_texture(uint32_t in_idx_arg) {
		textures.write[in_idx_arg] = nullptr;
	}

	void set_texture_count(uint32_t in_size_arg) {
		textures.resize(in_size_arg);
	}
};

template <>
struct HashMapComparatorDefault<RenderingDeviceDriver::ShaderID> {
	static bool compare(const RenderingDeviceDriver::ShaderID &in_lhs, const RenderingDeviceDriver::ShaderID &in_rhs) {
		return in_lhs.id == in_rhs.id;
	}
};

template <>
struct HashMapComparatorDefault<RenderingDeviceDriver::BufferID> {
	static bool compare(const RenderingDeviceDriver::BufferID &in_lhs, const RenderingDeviceDriver::BufferID &in_rhs) {
		return in_lhs.id == in_rhs.id;
	}
};

template <>
struct HashMapComparatorDefault<RenderingDeviceDriver::TextureID> {
	static bool compare(const RenderingDeviceDriver::TextureID &in_lhs, const RenderingDeviceDriver::TextureID &in_rhs) {
		return in_lhs.id == in_rhs.id;
	}
};

template <>
struct HashMapHasherDefaultImpl<RenderingDeviceDriver::BufferID> {
	static _FORCE_INLINE_ uint32_t hash(const RenderingDeviceDriver::BufferID &in_value) {
		return HashMapHasherDefaultImpl<uint64_t>::hash(in_value.id);
	}
};

template <>
struct HashMapHasherDefaultImpl<RenderingDeviceDriver::TextureID> {
	static _FORCE_INLINE_ uint32_t hash(const RenderingDeviceDriver::TextureID &in_value) {
		return HashMapHasherDefaultImpl<uint64_t>::hash(in_value.id);
	}
};

namespace rid {

template <typename T>
_FORCE_INLINE_ T *get(RenderingDeviceDriver::ID in_id_arg) {
	return reinterpret_cast<T *>(in_id_arg.id);
}

template <typename T>
_FORCE_INLINE_ T *get(uint64_t in_id_arg) {
	return reinterpret_cast<T *>(in_id_arg);
}

} // namespace rid

#pragma mark - Render Pass Types

class MDRenderPass;

enum class MDAttachmentType : uint8_t {
	None = 0,
	Color = 1 << 0,
	Depth = 1 << 1,
	Stencil = 1 << 2,
};

_FORCE_INLINE_ MDAttachmentType &operator|=(MDAttachmentType &in_a_arg, MDAttachmentType in_b_arg) {
	flags::set(in_a_arg, in_b_arg);
	return in_a_arg;
}

_FORCE_INLINE_ bool operator&(MDAttachmentType in_a_arg, MDAttachmentType in_b_arg) {
	return uint8_t(in_a_arg) & uint8_t(in_b_arg);
}

struct MDSubpass {
	uint32_t subpass_index = 0;
	uint32_t view_count = 0;
	LocalVector<RenderingDeviceDriver::AttachmentReference> input_references;
	LocalVector<RenderingDeviceDriver::AttachmentReference> color_references;
	RenderingDeviceDriver::AttachmentReference depth_stencil_reference;
	LocalVector<RenderingDeviceDriver::AttachmentReference> resolve_references;
	RenderingDeviceDriver::AttachmentReference depth_resolve_reference;

	MTLFmtCaps getRequiredFmtCapsForAttachmentAt(uint32_t in_index) const;
};

struct API_AVAILABLE(macos(11.0), ios(14.0), tvos(14.0), visionos(2.0)) MDAttachment {
private:
	uint32_t index = 0;
	uint32_t firstUseSubpassIndex = 0;
	uint32_t lastUseSubpassIndex = 0;

public:
	MTL::PixelFormat format = MTL::PixelFormatInvalid;
	MDAttachmentType type = MDAttachmentType::None;
	MTL::LoadAction loadAction = MTL::LoadActionDontCare;
	MTL::StoreAction storeAction = MTL::StoreActionDontCare;
	MTL::LoadAction stencilLoadAction = MTL::LoadActionDontCare;
	MTL::StoreAction stencilStoreAction = MTL::StoreActionDontCare;
	uint32_t samples = 1;

	/*!
	 * @brief Returns true if this attachment is first used in the given subpass.
	 * @param in_subpass
	 * @return
	 */
	_FORCE_INLINE_ bool isFirstUseOf(const MDSubpass &in_subpass) const {
		return in_subpass.subpass_index == firstUseSubpassIndex;
	}

	/*!
	 * @brief Returns true if this attachment is last used in the given subpass.
	 * @param in_subpass
	 * @return
	 */
	_FORCE_INLINE_ bool isLastUseOf(const MDSubpass &in_subpass) const {
		return in_subpass.subpass_index == lastUseSubpassIndex;
	}

	void linkToSubpass(const MDRenderPass &in_pass);

	MTL::StoreAction getMTLStoreAction(const MDSubpass &in_subpass,
			bool in_is_rendering_entire_area,
			bool in_has_resolve,
			bool in_can_resolve,
			bool in_is_stencil) const;
	bool configureDescriptor(MTL::RenderPassAttachmentDescriptor *in_desc_arg,
			PixelFormats &in_pf,
			const MDSubpass &in_subpass,
			MTL::Texture *in_attachment,
			bool in_is_rendering_entire_area,
			bool in_has_resolve,
			bool in_can_resolve,
			bool in_is_stencil) const {
		in_desc_arg->setTexture(in_attachment);

		MTL::LoadAction load;
		if (!in_is_rendering_entire_area || !isFirstUseOf(in_subpass)) {
			load = MTL::LoadActionLoad;
		} else {
			load = in_is_stencil ? (MTL::LoadAction)stencilLoadAction : (MTL::LoadAction)loadAction;
		}

		in_desc_arg->setLoadAction(load);

		MTL::PixelFormat mtlFmt = in_attachment->pixelFormat();
		bool isDepthFormat = in_pf.isDepthFormat(mtlFmt);
		bool isStencilFormat = in_pf.isStencilFormat(mtlFmt);
		if (isStencilFormat && !in_is_stencil && !isDepthFormat) {
			in_desc_arg->setStoreAction(MTL::StoreActionDontCare);
		} else {
			in_desc_arg->setStoreAction(getMTLStoreAction(in_subpass, in_is_rendering_entire_area, in_has_resolve, in_can_resolve, in_is_stencil));
		}

		return load == MTL::LoadActionClear;
	}

	/** Returns whether this attachment should be cleared in the subpass. */
	bool shouldClear(const MDSubpass &in_subpass, bool in_is_stencil) const;
};

class API_AVAILABLE(macos(11.0), ios(14.0), tvos(14.0), visionos(2.0)) MDRenderPass {
public:
	LocalVector<MDAttachment> attachments;
	LocalVector<MDSubpass> subpasses;

	uint32_t get_sample_count() const {
		return attachments.is_empty() ? 1 : attachments[0].samples;
	}

	MDRenderPass(LocalVector<MDAttachment> &&in_attachments, LocalVector<MDSubpass> &&in_subpasses);
};

#pragma mark - Command Buffer Helpers

_FORCE_INLINE_ static MTL::Size MTLSizeFromVector3i(Vector3i in_size_arg) {
	return MTL::Size{ (NS::UInteger)in_size_arg.x, (NS::UInteger)in_size_arg.y, (NS::UInteger)in_size_arg.z };
}

_FORCE_INLINE_ static MTL::Origin MTLOriginFromVector3i(Vector3i in_origin) {
	return MTL::Origin{ (NS::UInteger)in_origin.x, (NS::UInteger)in_origin.y, (NS::UInteger)in_origin.z };
}

// Clamps the size so that the sum of the origin and size do not exceed the maximum size.
_FORCE_INLINE_ static MTL::Size clampMTLSize(MTL::Size in_size_arg, MTL::Origin in_origin, MTL::Size in_max_size) {
	MTL::Size clamped;
	clamped.width = MIN(in_size_arg.width, in_max_size.width - in_origin.x);
	clamped.height = MIN(in_size_arg.height, in_max_size.height - in_origin.y);
	clamped.depth = MIN(in_size_arg.depth, in_max_size.depth - in_origin.z);
	return clamped;
}

API_AVAILABLE(macos(11.0), ios(14.0), tvos(14.0))
_FORCE_INLINE_ static bool isArrayTexture(MTL::TextureType in_type_arg) {
	return (in_type_arg == MTL::TextureType3D ||
			in_type_arg == MTL::TextureType2DArray ||
			in_type_arg == MTL::TextureType2DMultisampleArray ||
			in_type_arg == MTL::TextureType1DArray);
}

_FORCE_INLINE_ static bool operator==(MTL::Size in_a_arg, MTL::Size in_b_arg) {
	return in_a_arg.width == in_b_arg.width && in_a_arg.height == in_b_arg.height && in_a_arg.depth == in_b_arg.depth;
}

#pragma mark - Command Buffer Base

enum class MDCommandBufferStateType {
	None, // No encoder is currently active.
	Render, // A render pass encoder opened by the regular render-pass flow is active.
	InlineRender, // A one-off render encoder for clear/resolve helper commands is active.
	Compute, // A compute encoder is active.
	Blit, // A blit-style encoder is active.
};

/// Base struct for render state shared between MTL3 and MTL4 implementations.
struct RenderStateBase {
	LocalVector<MTL::Viewport> viewports;
	LocalVector<MTL::ScissorRect> scissors;
	std::optional<Color> blend_constants;

	// clang-format off
	enum DirtyFlag : uint16_t {
		DIRTY_NONE     = 0,
		DIRTY_PIPELINE = 1 << 0,
		DIRTY_UNIFORMS = 1 << 1,
		DIRTY_PUSH     = 1 << 2,
		DIRTY_VERTEX   = 1 << 3,
		DIRTY_VIEWPORT = 1 << 4,
		DIRTY_SCISSOR  = 1 << 5,
		DIRTY_RASTER   = 1 << 6,
		DIRTY_ALL      = (1 << 7) - 1,
	};
	// clang-format on
	BitField<DirtyFlag> dirty = DIRTY_NONE;
};

/// Abstract base class for Metal command buffers, shared between MTL3 and MTL4 implementations.
class API_AVAILABLE(macos(11.0), ios(14.0), tvos(14.0), visionos(2.0)) MDCommandBufferBase {
	LocalVector<CFTypeRef> _retained_resources;

protected:
	// From RenderingDevice
	static constexpr uint32_t MAX_PUSH_CONSTANT_SIZE = 128;

	MDCommandBufferStateType type = MDCommandBufferStateType::None;

	uint8_t push_constant_data[MAX_PUSH_CONSTANT_SIZE] = {};
	uint32_t push_constant_data_len = 0;
	MetalPushConstantBinding push_constant_binding;

	::RenderingDeviceDriverMetal *device_driver = nullptr;

	// Tracks where each begin_label() pushed its debug group, so that end_label()
	// can pop from the matching place. When an encoder is closed it pops every
	// label still on it (keeping the encoder balanced) and flags those entries
	// stale so the matching end_label() consumes the stack as a no-op.
	struct LabelStackEntry {
		MDCommandBufferStateType type;
		bool stale;
	};
	LocalVector<LabelStackEntry> label_stack;

	void release_resources();

#pragma mark - Level Fences

	// Alternating fences between render graph levels.
	// Every encoder in level k waits on _fences[(k + 1) & 1]
	// and updates _fences[k & 1]. _fence_level is used for k.
	//
	// Unused for hazard tracking
	NS::SharedPtr<MTL::Fence> _fences[2];
	uint32_t _fence_level = 0;
	// true when a fence was updated in the prior level and therefore must be
	// waited in the current level.
	bool _fence_updated[2] = { false, false };
	bool _fence_level_dirty = false;
	// true when the next encoder continues the encoder just closed and must
	// therefore wait F_cur rather than F_prev. Metal does not order encoders, so
	// subpasses split across encoders require an explicit dependency.
	bool _fence_wait_current_level = false;
#ifdef DEV_ENABLED
	// Set by _fence_to_wait(), consumed by _fence_to_update(): every encoder
	// that updates F_cur must have waited F_prev, or the level chain breaks.
	bool _fence_wait_issued = false;
#endif

	void _create_level_fences(MTL::Device *in_device_arg);
	MTL::Fence *_fence_to_wait();
	MTL::Fence *_fence_to_update();

	/// Called when push constants are modified to mark the appropriate dirty flags.
	virtual void mark_push_constants_dirty() = 0;
	virtual void _begin() = 0;
	virtual void _commit() = 0;
	virtual void _end() = 0;

	/// Returns a reference to the render state base for viewport/scissor/blend operations.
	virtual RenderStateBase &get_render_state_base() = 0;

	/// Returns the view count for the current subpass.
	virtual uint32_t get_current_view_count() const = 0;

	/// Accessors for render pass state.
	virtual MDRenderPass *get_render_pass() const = 0;
	virtual MDFrameBuffer *get_frame_buffer() const = 0;
	virtual const MDSubpass &get_current_subpass() const = 0;
	virtual LocalVector<RenderingDeviceDriver::RenderPassClearValue> &get_clear_values() = 0;
	virtual const Rect2i &get_render_area() const = 0;
	virtual void end_render_encoding() = 0;

	void _populate_vertices(simd::float4 *in_vertices, Size2i in_fb_size, VectorView<Rect2i> in_rects);
	uint32_t _populate_vertices(simd::float4 *in_vertices, uint32_t in_index, const Rect2i &in_rect_arg, Size2i in_fb_size);
	void _end_render_pass();
	void _render_clear_render_area();

public:
	virtual ~MDCommandBufferBase();

	void begin();
	void commit();
	void end();

	/// Closes the current level (command group) and opens the next one.
	void advance_sync_level();

	/// Returns the fence an externally encoded pass (MetalFX) must wait for and
	/// update, or nullptr under hazard tracking.
	MTL::Fence *external_pass_fence();

	virtual void bind_pipeline(RenderingDeviceDriver::PipelineID in_pipeline) = 0;
	void encode_push_constant_data(RenderingDeviceDriver::ShaderID in_shader, VectorView<uint32_t> in_data_arg);

	void retain_resource(CFTypeRef in_resource);

#pragma mark - Render Commands

	virtual void render_bind_uniform_sets(VectorView<RenderingDeviceDriver::UniformSetID> in_uniform_sets, RenderingDeviceDriver::ShaderID in_shader, uint32_t in_first_set_index, uint32_t in_set_count, uint32_t in_dynamic_offsets) = 0;
	virtual void render_clear_attachments(VectorView<RenderingDeviceDriver::AttachmentClear> in_attachment_clears, VectorView<Rect2i> in_rects) = 0;
	void render_set_viewport(VectorView<Rect2i> in_viewports);
	void render_set_scissor(VectorView<Rect2i> in_scissors);
	void render_set_blend_constants(const Color &in_constants);
	virtual void render_begin_pass(RenderingDeviceDriver::RenderPassID in_render_pass,
			RenderingDeviceDriver::FramebufferID in_frameBuffer,
			RenderingDeviceDriver::CommandBufferType in_cmd_buffer_type,
			const Rect2i &in_rect_arg,
			VectorView<RenderingDeviceDriver::RenderPassClearValue> in_clear_values) = 0;
	virtual void render_next_subpass() = 0;
	virtual void render_draw(uint32_t in_vertex_count,
			uint32_t in_instance_count,
			uint32_t in_base_vertex,
			uint32_t in_first_instance) = 0;
	virtual void render_bind_vertex_buffers(uint32_t in_binding_count, const RenderingDeviceDriver::BufferID *in_buffers, const uint64_t *in_offsets, uint64_t in_dynamic_offsets) = 0;
	virtual void render_bind_index_buffer(RenderingDeviceDriver::BufferID in_buffer_arg, RenderingDeviceDriver::IndexBufferFormat in_format_arg, uint64_t in_offset_arg) = 0;

	virtual void render_draw_indexed(uint32_t in_index_count,
			uint32_t in_instance_count,
			uint32_t in_first_index,
			int32_t in_vertex_offset,
			uint32_t in_first_instance) = 0;

	virtual void render_draw_indexed_indirect(RenderingDeviceDriver::BufferID in_indirect_buffer, uint64_t in_offset_arg, uint32_t in_draw_count, uint32_t in_stride_arg) = 0;
	virtual void render_draw_indexed_indirect_count(RenderingDeviceDriver::BufferID in_indirect_buffer, uint64_t in_offset_arg, RenderingDeviceDriver::BufferID in_count_buffer, uint64_t in_count_buffer_offset, uint32_t in_max_draw_count, uint32_t in_stride_arg) = 0;
	virtual void render_draw_indirect(RenderingDeviceDriver::BufferID in_indirect_buffer, uint64_t in_offset_arg, uint32_t in_draw_count, uint32_t in_stride_arg) = 0;
	virtual void render_draw_indirect_count(RenderingDeviceDriver::BufferID in_indirect_buffer, uint64_t in_offset_arg, RenderingDeviceDriver::BufferID in_count_buffer, uint64_t in_count_buffer_offset, uint32_t in_max_draw_count, uint32_t in_stride_arg) = 0;

	virtual void render_end_pass() = 0;

#pragma mark - Compute Commands

	virtual void compute_begin_pass() = 0;
	virtual void compute_end_pass() = 0;
	virtual void compute_bind_uniform_sets(VectorView<RenderingDeviceDriver::UniformSetID> in_uniform_sets, RenderingDeviceDriver::ShaderID in_shader, uint32_t in_first_set_index, uint32_t in_set_count, uint32_t in_dynamic_offsets) = 0;
	virtual void compute_dispatch(uint32_t in_x_groups, uint32_t in_y_groups, uint32_t in_z_groups) = 0;
	virtual void compute_dispatch_indirect(RenderingDeviceDriver::BufferID in_indirect_buffer, uint64_t in_offset_arg) = 0;

#pragma mark - Transfer

	virtual void resolve_texture(RenderingDeviceDriver::TextureID in_src_texture, RenderingDeviceDriver::TextureLayout in_src_texture_layout, uint32_t in_src_layer, uint32_t in_src_mipmap, RenderingDeviceDriver::TextureID in_dst_texture, RenderingDeviceDriver::TextureLayout in_dst_texture_layout, uint32_t in_dst_layer, uint32_t in_dst_mipmap) = 0;
	virtual void clear_color_texture(RenderingDeviceDriver::TextureID in_texture, RenderingDeviceDriver::TextureLayout in_texture_layout, const Color &in_color, const RenderingDeviceDriver::TextureSubresourceRange &in_subresources) = 0;
	virtual void clear_depth_stencil_texture(RenderingDeviceDriver::TextureID in_texture, RenderingDeviceDriver::TextureLayout in_texture_layout, float in_depth, uint8_t in_stencil, const RenderingDeviceDriver::TextureSubresourceRange &in_subresources) = 0;
	virtual void clear_buffer(RenderingDeviceDriver::BufferID in_buffer_arg, uint64_t in_offset_arg, uint64_t in_size_arg) = 0;
	virtual void copy_buffer(RenderingDeviceDriver::BufferID in_src_buffer, RenderingDeviceDriver::BufferID in_dst_buffer, VectorView<RenderingDeviceDriver::BufferCopyRegion> in_regions) = 0;
	virtual void copy_texture(RenderingDeviceDriver::TextureID in_src_texture, RenderingDeviceDriver::TextureID in_dst_texture, VectorView<RenderingDeviceDriver::TextureCopyRegion> in_regions) = 0;
	virtual void copy_buffer_to_texture(RenderingDeviceDriver::BufferID in_src_buffer, RenderingDeviceDriver::TextureID in_dst_texture, VectorView<RenderingDeviceDriver::BufferTextureCopyRegion> in_regions) = 0;
	virtual void copy_texture_to_buffer(RenderingDeviceDriver::TextureID in_src_texture, RenderingDeviceDriver::BufferID in_dst_buffer, VectorView<RenderingDeviceDriver::BufferTextureCopyRegion> in_regions) = 0;

#pragma mark - Synchronization

	virtual void pipeline_barrier(BitField<RenderingDeviceDriver::PipelineStageBits> in_src_stages,
			BitField<RenderingDeviceDriver::PipelineStageBits> in_dst_stages,
			VectorView<RenderingDeviceDriver::MemoryAccessBarrier> in_memory_barriers,
			VectorView<RenderingDeviceDriver::BufferBarrier> in_buffer_barriers,
			VectorView<RenderingDeviceDriver::TextureBarrier> in_texture_barriers,
			VectorView<RenderingDeviceDriver::AccelerationStructureBarrier> in_acceleration_structure_barriers) = 0;

#pragma mark - Debugging

	virtual void begin_label(const char *in_label_name, const Color &in_color) = 0;
	virtual void end_label() = 0;
};

#pragma mark - Uniform Types

struct API_AVAILABLE(macos(11.0), ios(14.0), tvos(14.0), visionos(2.0)) UniformInfo {
	uint32_t binding;
	BitField<RenderingDeviceDriver::ShaderStage> active_stages;
	MTL::DataType dataType = MTL::DataTypeNone;
	MTL::BindingAccess access = MTL::BindingAccessReadOnly;
	MTL::ResourceUsage usage = 0;
	MTL::TextureType textureType = MTL::TextureType2D;
	uint32_t imageFormat = 0;
	uint32_t arrayLength = 0;
	bool isMultisampled = false;

	struct Indexes {
		uint32_t buffer = UINT32_MAX;
		uint32_t texture = UINT32_MAX;
		uint32_t sampler = UINT32_MAX;
	};
	Indexes slot;
	Indexes arg_buffer;

	enum class IndexType {
		SLOT,
		ARG,
	};

	_FORCE_INLINE_ Indexes &get_indexes(IndexType in_type_arg) {
		switch (in_type_arg) {
			case IndexType::SLOT:
				return slot;
			case IndexType::ARG:
				return arg_buffer;
			default:
				CRASH_ALWAYS_MSG("Invalid IndexType");
		}
	}
};

struct API_AVAILABLE(macos(11.0), ios(14.0), tvos(14.0), visionos(2.0)) UniformSet {
	LocalVector<UniformInfo> uniforms;
	LocalVector<uint32_t> dynamic_uniforms;
	uint32_t buffer_size = 0;
	BitField<RenderingDeviceDriver::ShaderStage> active_stages = {};
};

class API_AVAILABLE(macos(11.0), ios(14.0), tvos(14.0), visionos(2.0)) DynamicOffsetLayout {
	struct Data {
		uint8_t offset : 4;
		uint8_t count : 4;
	};

	union {
		Data data[MAX_DYNAMIC_BUFFERS];
		uint64_t _val = 0;
	};

public:
	_FORCE_INLINE_ bool is_empty() const { return _val == 0; }

	_FORCE_INLINE_ uint32_t get_count(uint32_t in_set_index) const {
		return data[in_set_index].count;
	}

	_FORCE_INLINE_ uint32_t get_offset(uint32_t in_set_index) const {
		return data[in_set_index].offset;
	}

	_FORCE_INLINE_ void set_offset_count(uint32_t in_set_index, uint8_t in_offset_arg, uint8_t in_count) {
		data[in_set_index].offset = in_offset_arg;
		data[in_set_index].count = in_count;
	}

	_FORCE_INLINE_ uint32_t get_offset_index_shift(uint32_t in_set_index, uint32_t in_dynamic_index = 0) const {
		return (data[in_set_index].offset + in_dynamic_index) * 4u;
	}
};

#pragma mark - Shader Types

class MDLibrary; // Forward declaration for C++ code
struct ShaderCacheEntry; // Forward declaration for C++ code

enum class ShaderLoadStrategy {
	IMMEDIATE,
	LAZY,

	/// The default strategy is to load the shader immediately.
	DEFAULT = IMMEDIATE,
};

/// A Metal shader library.
class MDLibrary : public std::enable_shared_from_this<MDLibrary> {
protected:
	ShaderCacheEntry *_entry = nullptr;
#ifdef DEV_ENABLED
	NS::SharedPtr<NS::String> _original_source = nullptr;
#endif

	MDLibrary(ShaderCacheEntry *in_entry
#ifdef DEV_ENABLED
			,
			NS::String *in_source
#endif
	);

public:
	virtual ~MDLibrary();

	virtual MTL::Library *get_library() = 0;
	virtual NS::Error *get_error() = 0;
	virtual void set_label(NS::String *in_label);
#ifdef DEV_ENABLED
	NS::String *get_original_source() const { return _original_source.get(); }
#endif

	static std::shared_ptr<MDLibrary> create(ShaderCacheEntry *in_entry,
			MTL::Device *in_device_arg,
			NS::String *in_source,
			MTL::CompileOptions *in_options,
			ShaderLoadStrategy in_strategy);

	static std::shared_ptr<MDLibrary> create(ShaderCacheEntry *in_entry,
			MTL::Device *in_device_arg,
#ifdef DEV_ENABLED
			NS::String *in_source,
#endif
			dispatch_data_t in_data_arg);
};

/// A cache entry for a Metal shader library.
struct ShaderCacheEntry {
	RenderingDeviceDriverMetal &owner;
	/// A hash of the Metal shader source code.
	SHA256Digest key;
	CharString name;
	RenderingDeviceCommons::ShaderStage stage = RenderingDeviceCommons::SHADER_STAGE_VERTEX;
	/// Weak reference to the library; allows cache lookup without preventing cleanup.
	std::weak_ptr<MDLibrary> library;

	/// Notify the cache that this entry is no longer needed.
	void notify_free();

	ShaderCacheEntry(RenderingDeviceDriverMetal &in_owner, SHA256Digest in_key) :
			owner(in_owner), key(in_key) {
	}
	~ShaderCacheEntry() = default;
};

class API_AVAILABLE(macos(11.0), ios(14.0), tvos(14.0), visionos(2.0)) MDShader {
public:
	CharString name;
	Vector<UniformSet> sets;
	struct {
		MetalPushConstantBinding stage_binding;
		uint32_t size = 0;
	} push_constants;
	DynamicOffsetLayout dynamic_offset_layout;
	bool uses_argument_buffers = true;

	MDShader(CharString in_name_arg, Vector<UniformSet> in_sets, bool in_uses_argument_buffers) :
			name(in_name_arg), sets(in_sets), uses_argument_buffers(in_uses_argument_buffers) {}
	virtual ~MDShader() = default;
};

class API_AVAILABLE(macos(11.0), ios(14.0), tvos(14.0), visionos(2.0)) MDComputeShader final : public MDShader {
public:
	MTL::Size local = {};

	std::shared_ptr<MDLibrary> kernel;

	MDComputeShader(CharString in_name_arg, Vector<UniformSet> in_sets, bool in_uses_argument_buffers, std::shared_ptr<MDLibrary> in_kernel);
};

class API_AVAILABLE(macos(11.0), ios(14.0), tvos(14.0), visionos(2.0)) MDRenderShader final : public MDShader {
public:
	bool needs_view_mask_buffer = false;

	std::shared_ptr<MDLibrary> vert;
	std::shared_ptr<MDLibrary> frag;

	MDRenderShader(CharString in_name_arg,
			Vector<UniformSet> in_sets,
			bool in_needs_view_mask_buffer,
			bool in_uses_argument_buffers,
			std::shared_ptr<MDLibrary> in_vert, std::shared_ptr<MDLibrary> in_frag);
};

#pragma mark - Uniform Set

enum StageResourceUsage : uint32_t {
	ResourceUnused = 0,
	VertexRead = (MTL::ResourceUsageRead << RenderingDeviceDriver::SHADER_STAGE_VERTEX * 2),
	VertexWrite = (MTL::ResourceUsageWrite << RenderingDeviceDriver::SHADER_STAGE_VERTEX * 2),
	FragmentRead = (MTL::ResourceUsageRead << RenderingDeviceDriver::SHADER_STAGE_FRAGMENT * 2),
	FragmentWrite = (MTL::ResourceUsageWrite << RenderingDeviceDriver::SHADER_STAGE_FRAGMENT * 2),
	TesselationControlRead = (MTL::ResourceUsageRead << RenderingDeviceDriver::SHADER_STAGE_TESSELATION_CONTROL * 2),
	TesselationControlWrite = (MTL::ResourceUsageWrite << RenderingDeviceDriver::SHADER_STAGE_TESSELATION_CONTROL * 2),
	TesselationEvaluationRead = (MTL::ResourceUsageRead << RenderingDeviceDriver::SHADER_STAGE_TESSELATION_EVALUATION * 2),
	TesselationEvaluationWrite = (MTL::ResourceUsageWrite << RenderingDeviceDriver::SHADER_STAGE_TESSELATION_EVALUATION * 2),
	ComputeRead = (MTL::ResourceUsageRead << RenderingDeviceDriver::SHADER_STAGE_COMPUTE * 2),
	ComputeWrite = (MTL::ResourceUsageWrite << RenderingDeviceDriver::SHADER_STAGE_COMPUTE * 2),
};

typedef LocalVector<MTL::Resource *> ResourceVector;
typedef HashMap<StageResourceUsage, ResourceVector> ResourceUsageMap;

_FORCE_INLINE_ StageResourceUsage &operator|=(StageResourceUsage &in_a_arg, uint32_t in_b_arg) {
	in_a_arg = StageResourceUsage(uint32_t(in_a_arg) | in_b_arg);
	return in_a_arg;
}

_FORCE_INLINE_ StageResourceUsage stage_resource_usage(RenderingDeviceCommons::ShaderStage in_stage, MTL::ResourceUsage in_usage) {
	return StageResourceUsage(in_usage << (in_stage * 2));
}

_FORCE_INLINE_ MTL::ResourceUsage resource_usage_for_stage(StageResourceUsage in_usage, RenderingDeviceCommons::ShaderStage in_stage) {
	return MTL::ResourceUsage((in_usage >> (in_stage * 2)) & 0b11);
}

class API_AVAILABLE(macos(11.0), ios(14.0), tvos(14.0), visionos(2.0)) MDUniformSet {
public:
	MetalBuffer arg_buffer;
	Vector<uint8_t> arg_buffer_data; // Stored for dynamic uniform sets.
	ResourceUsageMap usage_to_resources; // Used by Metal 3 for resource tracking.
	Vector<RenderingDeviceDriver::BoundUniform> uniforms;
};

#pragma mark - Pipeline Types

enum class MDPipelineType {
	None,
	Render,
	Compute,
};

class API_AVAILABLE(macos(11.0), ios(14.0), tvos(14.0), visionos(2.0)) MDPipeline {
public:
	MDPipelineType type;

	explicit MDPipeline(MDPipelineType in_type_arg) :
			type(in_type_arg) {}
	virtual ~MDPipeline() = default;
};

class API_AVAILABLE(macos(11.0), ios(14.0), tvos(14.0), visionos(2.0)) MDRenderPipeline final : public MDPipeline {
public:
	NS::SharedPtr<MTL::RenderPipelineState> state;
	SampleCount sample_count = SampleCount1;

	struct RasterState {
		MTL::DepthStencilState *depth_stencil = nullptr;
		MTL::CullMode cull_mode = MTL::CullModeNone;
		MTL::TriangleFillMode fill_mode = MTL::TriangleFillModeFill;
		MTL::DepthClipMode clip_mode = MTL::DepthClipModeClip;
		MTL::Winding winding = MTL::WindingClockwise;
		MTL::PrimitiveType render_primitive = MTL::PrimitiveTypePoint;

		struct {
			bool enabled = false;
		} depth_test;

		struct DepthBias {
			bool enabled = false;
			float depth_bias = 0.0;
			float slope_scale = 0.0;
			float clamp = 0.0;

			template <typename T>
			_FORCE_INLINE_ void apply(T *in_enc) const {
				if (enabled) {
					in_enc->setDepthBias(depth_bias, slope_scale, clamp);
				} else {
					// When disabled, the bias must be returned to the default value.
					in_enc->setDepthBias(0.0, 0.0, 0.0);
				}
			}

			_FORCE_INLINE_ bool operator==(const DepthBias &in_rhs) const {
				if (!enabled && !in_rhs.enabled) {
					return true;
				}
				return enabled == in_rhs.enabled && depth_bias == in_rhs.depth_bias &&
						slope_scale == in_rhs.slope_scale && clamp == in_rhs.clamp;
			}

			_FORCE_INLINE_ bool operator!=(const DepthBias &in_rhs) const {
				return !(*this == in_rhs);
			}
		} depth_bias;

		struct Stencil {
			bool enabled = false;
			uint32_t front_reference = 0;
			uint32_t back_reference = 0;

			template <typename T>
			_FORCE_INLINE_ void apply(T *in_enc) const {
				if (!enabled) {
					return;
				}
				in_enc->setStencilReferenceValues(front_reference, back_reference);
			}

			_FORCE_INLINE_ bool operator==(const Stencil &in_rhs) const {
				return front_reference == in_rhs.front_reference && back_reference == in_rhs.back_reference;
			}

			_FORCE_INLINE_ bool operator!=(const Stencil &in_rhs) const {
				return !(*this == in_rhs);
			}
		} stencil;

		struct Blend {
			bool enabled = false;
			float r = 0.0;
			float g = 0.0;
			float b = 0.0;
			float a = 0.0;

			template <typename T>
			_FORCE_INLINE_ void apply(T *in_enc) const {
				in_enc->setBlendColor(r, g, b, a);
			}

			_FORCE_INLINE_ void set_color(const Color &in_color) {
				r = in_color.r;
				g = in_color.g;
				b = in_color.b;
				a = in_color.a;
			}

			_FORCE_INLINE_ bool operator==(const Blend &in_rhs) const {
				return r == in_rhs.r && g == in_rhs.g && b == in_rhs.b && a == in_rhs.a;
			}

			_FORCE_INLINE_ bool operator!=(const Blend &in_rhs) const {
				return !(*this == in_rhs);
			}
		} blend;

		template <typename T>
		_FORCE_INLINE_ void apply(T *in_enc, RasterState &out_last) const {
			if (depth_stencil != out_last.depth_stencil) {
				in_enc->setDepthStencilState(depth_stencil);
				out_last.depth_stencil = depth_stencil;
			}
			if (cull_mode != out_last.cull_mode) {
				in_enc->setCullMode(cull_mode);
				out_last.cull_mode = cull_mode;
			}
			if (fill_mode != out_last.fill_mode) {
				in_enc->setTriangleFillMode(fill_mode);
				out_last.fill_mode = fill_mode;
			}
			if (clip_mode != out_last.clip_mode) {
				in_enc->setDepthClipMode(clip_mode);
				out_last.clip_mode = clip_mode;
			}
			if (winding != out_last.winding) {
				in_enc->setFrontFacingWinding(winding);
				out_last.winding = winding;
			}
			if (depth_bias != out_last.depth_bias) {
				depth_bias.apply(in_enc);
				out_last.depth_bias = depth_bias;
			}
			if (stencil.enabled && stencil != out_last.stencil) {
				stencil.apply(in_enc);
				out_last.stencil = stencil;
			}
			if (blend != out_last.blend) {
				blend.apply(in_enc);
				out_last.blend = blend;
			}
		}
	};

	RasterState raster_state;
	NS::SharedPtr<MTL::DepthStencilState> depth_stencil;

	MDRenderShader *shader = nullptr;

	MDRenderPipeline() :
			MDPipeline(MDPipelineType::Render) {}
	~MDRenderPipeline() override = default;
};

class API_AVAILABLE(macos(11.0), ios(14.0), tvos(14.0), visionos(2.0)) MDComputePipeline final : public MDPipeline {
public:
	NS::SharedPtr<MTL::ComputePipelineState> state;
	struct {
		MTL::Size local = {};
	} compute_state;

	MDComputeShader *shader = nullptr;

	explicit MDComputePipeline(NS::SharedPtr<MTL::ComputePipelineState> in_state_arg) :
			MDPipeline(MDPipelineType::Compute), state(std::move(in_state_arg)) {}
	~MDComputePipeline() override = default;
};
