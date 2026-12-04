/**************************************************************************/
/*  rendering_device_graph.h                                              */

#pragma once

#include "core/object/worker_thread_pool.h"
#include "systems/rendering/rendering_device_commons.h"
#include "systems/rendering/rendering_device_driver.h"

#ifdef DEV_ENABLED
#include "core/containers/rb_map.h"
#endif

// Buffer barriers have not shown any significant improvement or shown to be
// even detrimental to performance. However, there are currently some known
// cases where using them can solve problems that using singular memory
// barriers does not, probably due to driver issues.

#define USE_BUFFER_BARRIERS 1

class RenderingDeviceGraph {
public:
	struct RaytracingListInstruction {
		enum Type {
			TYPE_NONE,
			TYPE_BIND_PIPELINE,
			TYPE_BIND_UNIFORM_SET,
			TYPE_SET_PUSH_CONSTANT,
			TYPE_TRACE_RAYS,
			TYPE_UNIFORM_SET_PREPARE_FOR_USE,
		};

		Type type = TYPE_NONE;
	};

	struct ComputeListInstruction {
		enum Type {
			TYPE_NONE,
			TYPE_BIND_PIPELINE,
			TYPE_BIND_UNIFORM_SETS,
			TYPE_DISPATCH,
			TYPE_DISPATCH_INDIRECT,
			TYPE_SET_PUSH_CONSTANT,
			TYPE_UNIFORM_SET_PREPARE_FOR_USE
		};

		Type type = TYPE_NONE;
	};

	struct DrawListInstruction {
		enum Type {
			TYPE_NONE,
			TYPE_BIND_INDEX_BUFFER,
			TYPE_BIND_PIPELINE,
			TYPE_BIND_UNIFORM_SETS,
			TYPE_BIND_VERTEX_BUFFERS,
			TYPE_CLEAR_ATTACHMENTS,
			TYPE_DRAW,
			TYPE_DRAW_INDEXED,
			TYPE_DRAW_INDIRECT,
			TYPE_DRAW_INDEXED_INDIRECT,
			TYPE_EXECUTE_COMMANDS,
			TYPE_NEXT_SUBPASS,
			TYPE_SET_BLEND_CONSTANTS,
			TYPE_SET_LINE_WIDTH,
			TYPE_SET_PUSH_CONSTANT,
			TYPE_SET_SCISSOR,
			TYPE_SET_VIEWPORT,
			TYPE_UNIFORM_SET_PREPARE_FOR_USE
		};

		Type type = TYPE_NONE;
	};

	struct RecordedCommand {
		enum Type {
			TYPE_NONE,
			TYPE_BOTTOM_LEVEL_ACCELERATION_STRUCTURE_BUILD,
			TYPE_TOP_LEVEL_ACCELERATION_STRUCTURE_BUILD,
			TYPE_BUFFER_CLEAR,
			TYPE_BUFFER_COPY,
			TYPE_BUFFER_GET_DATA,
			TYPE_BUFFER_UPDATE,
			TYPE_COMPUTE_LIST,
			TYPE_RAYTRACING_LIST,
			TYPE_DRAW_LIST,
			TYPE_TEXTURE_CLEAR_COLOR,
			TYPE_TEXTURE_CLEAR_DEPTH_STENCIL,
			TYPE_TEXTURE_COPY,
			TYPE_TEXTURE_GET_DATA,
			TYPE_TEXTURE_RESOLVE,
			TYPE_TEXTURE_UPDATE,
			TYPE_CAPTURE_TIMESTAMP,
			TYPE_DRIVER_CALLBACK,
			TYPE_MAX
		};

		Type type = TYPE_NONE;
		int32_t adjacent_command_list_index = -1;
		RenderingDeviceDriver::MemoryAccessBarrier memory_barrier;
		int32_t normalization_barrier_index = -1;
		int normalization_barrier_count = 0;
		int32_t transition_barrier_index = -1;
		int32_t transition_barrier_count = 0;
#if USE_BUFFER_BARRIERS
		int32_t buffer_barrier_index = -1;
		int32_t buffer_barrier_count = 0;
#endif
		int32_t acceleration_structure_barrier_index = -1;
		int32_t acceleration_structure_barrier_count = 0;
		int32_t label_index = -1;
		BitField<RenderingDeviceDriver::PipelineStageBits> previous_stages = {};
		BitField<RenderingDeviceDriver::PipelineStageBits> next_stages = {};
		BitField<RenderingDeviceDriver::PipelineStageBits> self_stages = {};
	};

	struct RecordedBufferCopy {
		RenderingDeviceDriver::BufferID source;
		RenderingDeviceDriver::BufferCopyRegion region;
	};

	struct RecordedBufferToTextureCopy {
		RenderingDeviceDriver::BufferID from_buffer;
		RenderingDeviceDriver::BufferTextureCopyRegion region;
	};

	enum ResourceUsage {
		RESOURCE_USAGE_NONE,
		RESOURCE_USAGE_COPY_FROM,
		RESOURCE_USAGE_COPY_TO,
		RESOURCE_USAGE_RESOLVE_FROM,
		RESOURCE_USAGE_RESOLVE_TO,
		RESOURCE_USAGE_UNIFORM_BUFFER_READ,
		RESOURCE_USAGE_INDIRECT_BUFFER_READ,
		RESOURCE_USAGE_TEXTURE_BUFFER_READ,
		RESOURCE_USAGE_TEXTURE_BUFFER_READ_WRITE,
		RESOURCE_USAGE_STORAGE_BUFFER_READ,
		RESOURCE_USAGE_STORAGE_BUFFER_READ_WRITE,
		RESOURCE_USAGE_VERTEX_BUFFER_READ,
		RESOURCE_USAGE_INDEX_BUFFER_READ,
		RESOURCE_USAGE_TEXTURE_SAMPLE,
		RESOURCE_USAGE_STORAGE_IMAGE_READ,
		RESOURCE_USAGE_STORAGE_IMAGE_READ_WRITE,
		RESOURCE_USAGE_ATTACHMENT_COLOR_READ_WRITE,
		RESOURCE_USAGE_ATTACHMENT_DEPTH_STENCIL_READ_WRITE,
		RESOURCE_USAGE_ATTACHMENT_FRAGMENT_SHADING_RATE_READ,
		RESOURCE_USAGE_ATTACHMENT_FRAGMENT_DENSITY_MAP_READ,
		RESOURCE_USAGE_ATTACHMENT_RASTERIZATION_RATE_MAP_READ,
		RESOURCE_USAGE_GENERAL,
		RESOURCE_USAGE_ACCELERATION_STRUCTURE_READ,
		RESOURCE_USAGE_ACCELERATION_STRUCTURE_READ_WRITE,
		RESOURCE_USAGE_MAX
	};

	struct ResourceTracker {
		uint32_t reference_count = 0;
		int64_t command_frame = -1;
		int32_t command_index = -1;
		uint32_t usage_index = UINT32_MAX;
		BitField<RenderingDeviceDriver::PipelineStageBits> previous_frame_stages = {};
		BitField<RenderingDeviceDriver::PipelineStageBits> current_frame_stages = {};
		int32_t read_full_command_list_index = -1;
		int32_t read_slice_command_list_index = -1;
		int32_t write_command_or_list_index = -1;
		int32_t draw_list_index = -1;
		ResourceUsage draw_list_usage = RESOURCE_USAGE_NONE;
		int32_t compute_list_index = -1;
		int32_t raytracing_list_index = -1;
		ResourceUsage compute_list_usage = RESOURCE_USAGE_NONE;
		ResourceUsage raytracing_list_usage = RESOURCE_USAGE_NONE;
		ResourceUsage usage = RESOURCE_USAGE_NONE;
		BitField<RenderingDeviceDriver::BarrierAccessBits> usage_access = {};
		RenderingDeviceDriver::BufferID buffer_driver_id;
		RenderingDeviceDriver::TextureID texture_driver_id;
		RenderingDeviceDriver::AccelerationStructureID acceleration_structure_driver_id;
		RenderingDeviceDriver::TextureSubresourceRange texture_subresources;
		Size2i texture_size;
		uint32_t texture_usage = 0;
		int32_t texture_slice_command_index = -1;
		ResourceTracker *parent = nullptr;
		ResourceTracker *dirty_shared_list = nullptr;
		ResourceTracker *next_shared = nullptr;
		Rect2i texture_slice_or_dirty_rect;
		bool in_parent_dirty_list = false;
		bool write_command_list_enabled = false;
		bool is_discardable = false;

		_FORCE_INLINE_ void reset_if_outdated(int64_t new_command_frame) {
			if (new_command_frame != command_frame) {
				command_frame = new_command_frame;
				command_index = -1;
				usage_index = UINT32_MAX;
				previous_frame_stages = current_frame_stages;
				current_frame_stages.clear();
				read_full_command_list_index = -1;
				read_slice_command_list_index = -1;
				write_command_or_list_index = -1;
				draw_list_index = -1;
				compute_list_index = -1;
				raytracing_list_index = -1;
				texture_slice_command_index = -1;
				write_command_list_enabled = false;
			}
		}
	};

	typedef RenderingDeviceDriver::RenderPassID (*RenderPassCreationFunction)(RenderingDeviceDriver *in_driver, VectorView<RenderingDeviceDriver::AttachmentLoadOp> in_load_ops, VectorView<RenderingDeviceDriver::AttachmentStoreOp> in_store_ops, void *in_user_data);

	struct FramebufferStorage {
		RenderingDeviceDriver::FramebufferID framebuffer;
		RenderingDeviceDriver::RenderPassID render_pass;
	};

	struct FramebufferCache {
		uint32_t width = 0;
		uint32_t height = 0;
		LocalVector<RenderingDeviceDriver::TextureID> textures;
		LocalVector<ResourceTracker *> trackers;
		HashMap<uint64_t, FramebufferStorage> storage_map;
		void *render_pass_creation_user_data = nullptr;
	};

	struct CommandBufferPool {
		// Provided by RenderingDevice.
		RenderingDeviceDriver::CommandPoolID pool;

		// Created internally by RenderingDeviceGraph.
		LocalVector<RenderingDeviceDriver::CommandBufferID> buffers;
		LocalVector<RenderingDeviceDriver::SemaphoreID> semaphores;
		uint32_t buffers_used = 0;
	};

	struct WorkaroundsState {
		bool draw_list_found = false;
		bool bound_any_draw_list_pipeline = false;
	};

	enum AttachmentOperation {
		// Loads or ignores if the attachment is discardable.
		ATTACHMENT_OPERATION_DEFAULT,
		// Clear the attachment to a value.
		ATTACHMENT_OPERATION_CLEAR,
		// Ignore any contents from the attachment.
		ATTACHMENT_OPERATION_IGNORE,
	};

private:
	struct InstructionList {
		LocalVector<uint8_t> data;
		LocalVector<ResourceTracker *> command_trackers;
		LocalVector<ResourceUsage> command_tracker_usages;
		BitField<RenderingDeviceDriver::PipelineStageBits> stages = {};
		int32_t index = 0;

		void clear() {
			data.clear();
			command_trackers.clear();
			command_tracker_usages.clear();
			stages.clear();
		}
	};

	struct ComputeInstructionList : InstructionList {
#if defined(DEBUG_ENABLED) || defined(DEV_ENABLED)
		uint32_t breadcrumb;
#endif
	};

	struct RaytracingInstructionList : InstructionList {
		// No extra contents.
	};

	struct DrawInstructionList : InstructionList {
		FramebufferCache *framebuffer_cache = nullptr;
		RenderingDeviceDriver::RenderPassID render_pass;
		RenderingDeviceDriver::FramebufferID framebuffer;
		Rect2i region;
		LocalVector<AttachmentOperation> attachment_operations;
		LocalVector<RenderingDeviceDriver::RenderPassClearValue> attachment_clear_values;

#if defined(DEBUG_ENABLED) || defined(DEV_ENABLED)
		uint32_t breadcrumb;
#endif
		bool split_cmd_buffer = false;
	};

	struct RecordedCommandSort {
		uint32_t level = 0;
		uint32_t priority = 0;
		int32_t index = -1;

		RecordedCommandSort() = default;

		bool operator<(const RecordedCommandSort &in_other) const {
			if (level < in_other.level) {
				return true;
			} else if (level > in_other.level) {
				return false;
			}

			if (priority < in_other.priority) {
				return true;
			} else if (priority > in_other.priority) {
				return false;
			}

			return index < in_other.index;
		}
	};

	struct RecordedCommandListNode {
		int32_t command_index = -1;
		int32_t next_list_index = -1;
	};

	struct RecordedSliceListNode {
		int32_t command_index = -1;
		int32_t next_list_index = -1;
		Rect2i subresources;
		bool partial_coverage = false;
	};

	struct RecordedBottomLevelAccelerationStructureBuildCommand : RecordedCommand {
		RenderingDeviceDriver::AccelerationStructureID acceleration_structure;
		RenderingDeviceDriver::BufferID scratch_buffer;
	};

	struct RecordedTopLevelAccelerationStructureBuildCommand : RecordedCommand {
		RenderingDeviceDriver::AccelerationStructureID acceleration_structure;
		RenderingDeviceDriver::BufferID scratch_buffer;
		RenderingDeviceDriver::BufferID instance_buffer;
		uint32_t instance_offset = 0;
		uint32_t instance_count = 0;
	};

	struct RecordedBufferClearCommand : RecordedCommand {
		RenderingDeviceDriver::BufferID buffer;
		uint32_t offset = 0;
		uint32_t size = 0;
	};

	struct RecordedBufferCopyCommand : RecordedCommand {
		RenderingDeviceDriver::BufferID source;
		RenderingDeviceDriver::BufferID destination;
		RenderingDeviceDriver::BufferCopyRegion region;
	};

	struct RecordedBufferGetDataCommand : RecordedCommand {
		RenderingDeviceDriver::BufferID source;
		RenderingDeviceDriver::BufferID destination;
		RenderingDeviceDriver::BufferCopyRegion region;
	};

	struct RecordedBufferUpdateCommand : RecordedCommand {
		RenderingDeviceDriver::BufferID destination;
		uint32_t buffer_copies_count = 0;

		_FORCE_INLINE_ RecordedBufferCopy *buffer_copies() {
			return reinterpret_cast<RecordedBufferCopy *>(&this[1]);
		}

		_FORCE_INLINE_ const RecordedBufferCopy *buffer_copies() const {
			return reinterpret_cast<const RecordedBufferCopy *>(&this[1]);
		}
	};

	struct RecordedDriverCallbackCommand : RecordedCommand {
		RenderingDeviceDriver::DriverCallback callback;
		void *userdata = nullptr;
	};

	struct RecordedRaytracingListCommand : RecordedCommand {
		uint32_t instruction_data_size = 0;

		_FORCE_INLINE_ uint8_t *instruction_data() {
			return reinterpret_cast<uint8_t *>(&this[1]);
		}

		_FORCE_INLINE_ const uint8_t *instruction_data() const {
			return reinterpret_cast<const uint8_t *>(&this[1]);
		}
	};

	struct RecordedComputeListCommand : RecordedCommand {
		uint32_t instruction_data_size = 0;
		uint32_t breadcrumb = 0;

		_FORCE_INLINE_ uint8_t *instruction_data() {
			return reinterpret_cast<uint8_t *>(&this[1]);
		}

		_FORCE_INLINE_ const uint8_t *instruction_data() const {
			return reinterpret_cast<const uint8_t *>(&this[1]);
		}
	};

	struct RecordedDrawListCommand : RecordedCommand {
		FramebufferCache *framebuffer_cache = nullptr;
		RenderingDeviceDriver::FramebufferID framebuffer;
		RenderingDeviceDriver::RenderPassID render_pass;
		uint32_t instruction_data_size = 0;
		RenderingDeviceDriver::CommandBufferType command_buffer_type;
		Rect2i region;
		uint32_t clear_values_count = 0;
		uint32_t trackers_count = 0;

#if defined(DEBUG_ENABLED) || defined(DEV_ENABLED)
		uint32_t breadcrumb = 0;
#endif
		bool split_cmd_buffer = false;

		_FORCE_INLINE_ RenderingDeviceDriver::RenderPassClearValue *clear_values() {
			return reinterpret_cast<RenderingDeviceDriver::RenderPassClearValue *>(&this[1]);
		}

		_FORCE_INLINE_ const RenderingDeviceDriver::RenderPassClearValue *clear_values() const {
			return reinterpret_cast<const RenderingDeviceDriver::RenderPassClearValue *>(&this[1]);
		}

		_FORCE_INLINE_ ResourceTracker **trackers() {
			return reinterpret_cast<ResourceTracker **>(&clear_values()[clear_values_count]);
		}

		_FORCE_INLINE_ ResourceTracker *const *trackers() const {
			return reinterpret_cast<ResourceTracker *const *>(&clear_values()[clear_values_count]);
		}

		_FORCE_INLINE_ RenderingDeviceDriver::AttachmentLoadOp *load_ops() {
			return reinterpret_cast<RenderingDeviceDriver::AttachmentLoadOp *>(&trackers()[trackers_count]);
		}

		_FORCE_INLINE_ const RenderingDeviceDriver::AttachmentLoadOp *load_ops() const {
			return reinterpret_cast<const RenderingDeviceDriver::AttachmentLoadOp *>(&trackers()[trackers_count]);
		}

		_FORCE_INLINE_ RenderingDeviceDriver::AttachmentStoreOp *store_ops() {
			return reinterpret_cast<RenderingDeviceDriver::AttachmentStoreOp *>(&load_ops()[trackers_count]);
		}

		_FORCE_INLINE_ const RenderingDeviceDriver::AttachmentStoreOp *store_ops() const {
			return reinterpret_cast<const RenderingDeviceDriver::AttachmentStoreOp *>(&load_ops()[trackers_count]);
		}

		_FORCE_INLINE_ uint8_t *instruction_data() {
			return reinterpret_cast<uint8_t *>(&store_ops()[trackers_count]);
		}

		_FORCE_INLINE_ const uint8_t *instruction_data() const {
			return reinterpret_cast<const uint8_t *>(&store_ops()[trackers_count]);
		}
	};

	struct RecordedTextureClearColorCommand : RecordedCommand {
		RenderingDeviceDriver::TextureID texture;
		RenderingDeviceDriver::TextureSubresourceRange range;
		Color color;
	};

	struct RecordedTextureClearDepthStencilCommand : RecordedCommand {
		RenderingDeviceDriver::TextureID texture;
		RenderingDeviceDriver::TextureSubresourceRange range;
		float depth;
		uint8_t stencil;
	};

	struct RecordedTextureCopyCommand : RecordedCommand {
		RenderingDeviceDriver::TextureID from_texture;
		RenderingDeviceDriver::TextureID to_texture;
		uint32_t texture_copy_regions_count = 0;

		_FORCE_INLINE_ RenderingDeviceDriver::TextureCopyRegion *texture_copy_regions() {
			return reinterpret_cast<RenderingDeviceDriver::TextureCopyRegion *>(&this[1]);
		}

		_FORCE_INLINE_ const RenderingDeviceDriver::TextureCopyRegion *texture_copy_regions() const {
			return reinterpret_cast<const RenderingDeviceDriver::TextureCopyRegion *>(&this[1]);
		}
	};

	struct RecordedTextureGetDataCommand : RecordedCommand {
		RenderingDeviceDriver::TextureID from_texture;
		RenderingDeviceDriver::BufferID to_buffer;
		uint32_t buffer_texture_copy_regions_count = 0;

		_FORCE_INLINE_ RenderingDeviceDriver::BufferTextureCopyRegion *buffer_texture_copy_regions() {
			return reinterpret_cast<RenderingDeviceDriver::BufferTextureCopyRegion *>(&this[1]);
		}

		_FORCE_INLINE_ const RenderingDeviceDriver::BufferTextureCopyRegion *buffer_texture_copy_regions() const {
			return reinterpret_cast<const RenderingDeviceDriver::BufferTextureCopyRegion *>(&this[1]);
		}
	};

	struct RecordedTextureResolveCommand : RecordedCommand {
		RenderingDeviceDriver::TextureID from_texture;
		RenderingDeviceDriver::TextureID to_texture;
		uint32_t src_layer = 0;
		uint32_t src_mipmap = 0;
		uint32_t dst_layer = 0;
		uint32_t dst_mipmap = 0;
	};

	struct RecordedTextureUpdateCommand : RecordedCommand {
		RenderingDeviceDriver::TextureID to_texture;
		uint32_t buffer_to_texture_copies_count = 0;

		_FORCE_INLINE_ RecordedBufferToTextureCopy *buffer_to_texture_copies() {
			return reinterpret_cast<RecordedBufferToTextureCopy *>(&this[1]);
		}

		_FORCE_INLINE_ const RecordedBufferToTextureCopy *buffer_to_texture_copies() const {
			return reinterpret_cast<const RecordedBufferToTextureCopy *>(&this[1]);
		}
	};

	struct RecordedCaptureTimestampCommand : RecordedCommand {
		RenderingDeviceDriver::QueryPoolID pool;
		uint32_t index = 0;
	};

	struct DrawListBindIndexBufferInstruction : DrawListInstruction {
		RenderingDeviceDriver::BufferID buffer;
		RenderingDeviceCommons::IndexBufferFormat format;
		uint32_t offset = 0;
	};

	struct DrawListBindPipelineInstruction : DrawListInstruction {
		RenderingDeviceDriver::PipelineID pipeline;
	};

	struct DrawListBindUniformSetsInstruction : DrawListInstruction {
		RenderingDeviceDriver::ShaderID shader;
		uint32_t first_set_index = 0;
		uint32_t set_count = 0;
		uint32_t dynamic_offsets_mask = 0u;

		_FORCE_INLINE_ RenderingDeviceDriver::UniformSetID *uniform_set_ids() {
			return reinterpret_cast<RenderingDeviceDriver::UniformSetID *>(&this[1]);
		}

		_FORCE_INLINE_ const RenderingDeviceDriver::UniformSetID *uniform_set_ids() const {
			return reinterpret_cast<const RenderingDeviceDriver::UniformSetID *>(&this[1]);
		}
	};

	struct DrawListBindVertexBuffersInstruction : DrawListInstruction {
		uint32_t vertex_buffers_count = 0;
		uint64_t dynamic_offsets_mask = 0;

		_FORCE_INLINE_ RenderingDeviceDriver::BufferID *vertex_buffers() {
			return reinterpret_cast<RenderingDeviceDriver::BufferID *>(&this[1]);
		}

		_FORCE_INLINE_ const RenderingDeviceDriver::BufferID *vertex_buffers() const {
			return reinterpret_cast<const RenderingDeviceDriver::BufferID *>(&this[1]);
		}

		_FORCE_INLINE_ uint64_t *vertex_buffer_offsets() {
			return reinterpret_cast<uint64_t *>(&vertex_buffers()[vertex_buffers_count]);
		}

		_FORCE_INLINE_ const uint64_t *vertex_buffer_offsets() const {
			return reinterpret_cast<const uint64_t *>(&vertex_buffers()[vertex_buffers_count]);
		}
	};

	struct DrawListClearAttachmentsInstruction : DrawListInstruction {
		uint32_t attachments_clear_count = 0;
		uint32_t attachments_clear_rect_count = 0;

		_FORCE_INLINE_ RenderingDeviceDriver::AttachmentClear *attachments_clear() {
			return reinterpret_cast<RenderingDeviceDriver::AttachmentClear *>(&this[1]);
		}

		_FORCE_INLINE_ const RenderingDeviceDriver::AttachmentClear *attachments_clear() const {
			return reinterpret_cast<const RenderingDeviceDriver::AttachmentClear *>(&this[1]);
		}

		_FORCE_INLINE_ Rect2i *attachments_clear_rect() {
			return reinterpret_cast<Rect2i *>(&attachments_clear()[attachments_clear_count]);
		}

		_FORCE_INLINE_ const Rect2i *attachments_clear_rect() const {
			return reinterpret_cast<const Rect2i *>(&attachments_clear()[attachments_clear_count]);
		}
	};

	struct DrawListDrawInstruction : DrawListInstruction {
		uint32_t vertex_count = 0;
		uint32_t instance_count = 0;
	};

	struct DrawListDrawIndexedInstruction : DrawListInstruction {
		uint32_t index_count = 0;
		uint32_t instance_count = 0;
		uint32_t first_index = 0;
	};

	struct DrawListDrawIndirectInstruction : DrawListInstruction {
		RenderingDeviceDriver::BufferID buffer;
		uint32_t offset = 0;
		uint32_t draw_count = 0;
		uint32_t stride = 0;
	};

	struct DrawListDrawIndexedIndirectInstruction : DrawListInstruction {
		RenderingDeviceDriver::BufferID buffer;
		uint32_t offset = 0;
		uint32_t draw_count = 0;
		uint32_t stride = 0;
	};

	struct DrawListEndRenderPassInstruction : DrawListInstruction {
		// No contents.
	};

	struct DrawListExecuteCommandsInstruction : DrawListInstruction {
		RenderingDeviceDriver::CommandBufferID command_buffer;
	};

	struct DrawListSetPushConstantInstruction : DrawListInstruction {
		uint32_t size = 0;
		RenderingDeviceDriver::ShaderID shader;

		_FORCE_INLINE_ uint8_t *data() {
			return reinterpret_cast<uint8_t *>(&this[1]);
		}

		_FORCE_INLINE_ const uint8_t *data() const {
			return reinterpret_cast<const uint8_t *>(&this[1]);
		}
	};

	struct DrawListNextSubpassInstruction : DrawListInstruction {
		RenderingDeviceDriver::CommandBufferType command_buffer_type;
	};

	struct DrawListSetBlendConstantsInstruction : DrawListInstruction {
		Color color;
	};

	struct DrawListSetLineWidthInstruction : DrawListInstruction {
		float width;
	};

	struct DrawListSetScissorInstruction : DrawListInstruction {
		Rect2i rect;
	};

	struct DrawListSetViewportInstruction : DrawListInstruction {
		Rect2i rect;
	};

	struct DrawListUniformSetPrepareForUseInstruction : DrawListInstruction {
		RenderingDeviceDriver::UniformSetID uniform_set;
		RenderingDeviceDriver::ShaderID shader;
		uint32_t set_index = 0;
	};

	struct RaytracingListBuildAccelerationStructureInstruction : RaytracingListInstruction {
		RenderingDeviceDriver::AccelerationStructureID acceleration_structure;
		RenderingDeviceDriver::AccelerationStructureType acceleration_structure_type;
	};

	struct RaytracingListBindPipelineInstruction : RaytracingListInstruction {
		RenderingDeviceDriver::RaytracingPipelineID pipeline;
	};

	struct RaytracingListBindUniformSetInstruction : RaytracingListInstruction {
		RenderingDeviceDriver::UniformSetID uniform_set;
		RenderingDeviceDriver::ShaderID shader;
		uint32_t set_index = 0;
	};

	struct RaytracingListSetPushConstantInstruction : RaytracingListInstruction {
		uint32_t size = 0;
		RenderingDeviceDriver::ShaderID shader;

		_FORCE_INLINE_ uint8_t *data() {
			return reinterpret_cast<uint8_t *>(&this[1]);
		}

		_FORCE_INLINE_ const uint8_t *data() const {
			return reinterpret_cast<const uint8_t *>(&this[1]);
		}
	};

	struct RaytracingListTraceRaysInstruction : RaytracingListInstruction {
		RenderingDeviceDriver::ShaderBindingTable raygen_sbt;
		RenderingDeviceDriver::ShaderBindingTable miss_sbt;
		RenderingDeviceDriver::ShaderBindingTable hit_sbt;
		uint32_t width = 0;
		uint32_t height = 0;
		uint32_t depth = 0;
	};

	struct RaytracingListUniformSetPrepareForUseInstruction : RaytracingListInstruction {
		RenderingDeviceDriver::UniformSetID uniform_set;
		RenderingDeviceDriver::ShaderID shader;
		uint32_t set_index = 0;
	};

	struct ComputeListBindPipelineInstruction : ComputeListInstruction {
		RenderingDeviceDriver::PipelineID pipeline;
	};

	struct ComputeListBindUniformSetsInstruction : ComputeListInstruction {
		RenderingDeviceDriver::ShaderID shader;
		uint32_t first_set_index = 0;
		uint32_t set_count = 0;
		uint32_t dynamic_offsets_mask = 0u;

		_FORCE_INLINE_ RenderingDeviceDriver::UniformSetID *uniform_set_ids() {
			return reinterpret_cast<RenderingDeviceDriver::UniformSetID *>(&this[1]);
		}

		_FORCE_INLINE_ const RenderingDeviceDriver::UniformSetID *uniform_set_ids() const {
			return reinterpret_cast<const RenderingDeviceDriver::UniformSetID *>(&this[1]);
		}
	};

	struct ComputeListDispatchInstruction : ComputeListInstruction {
		uint32_t x_groups = 0;
		uint32_t y_groups = 0;
		uint32_t z_groups = 0;
	};

	struct ComputeListDispatchIndirectInstruction : ComputeListInstruction {
		RenderingDeviceDriver::BufferID buffer;
		uint32_t offset = 0;
	};

	struct ComputeListSetPushConstantInstruction : ComputeListInstruction {
		uint32_t size = 0;
		RenderingDeviceDriver::ShaderID shader;

		_FORCE_INLINE_ uint8_t *data() {
			return reinterpret_cast<uint8_t *>(&this[1]);
		}

		_FORCE_INLINE_ const uint8_t *data() const {
			return reinterpret_cast<const uint8_t *>(&this[1]);
		}
	};

	struct ComputeListUniformSetPrepareForUseInstruction : ComputeListInstruction {
		RenderingDeviceDriver::UniformSetID uniform_set;
		RenderingDeviceDriver::ShaderID shader;
		uint32_t set_index = 0;
	};

	struct BarrierGroup {
		BitField<RenderingDeviceDriver::PipelineStageBits> src_stages = {};
		BitField<RenderingDeviceDriver::PipelineStageBits> dst_stages = {};
		RenderingDeviceDriver::MemoryAccessBarrier memory_barrier;
		LocalVector<RenderingDeviceDriver::TextureBarrier> normalization_barriers;
		LocalVector<RenderingDeviceDriver::TextureBarrier> transition_barriers;
#if USE_BUFFER_BARRIERS
		LocalVector<RenderingDeviceDriver::BufferBarrier> buffer_barriers;
#endif
		LocalVector<RenderingDeviceDriver::AccelerationStructureBarrier> acceleration_structure_barriers;

		void clear() {
			src_stages.clear();
			dst_stages.clear();
			memory_barrier.src_access.clear();
			memory_barrier.dst_access.clear();
			normalization_barriers.clear();
			transition_barriers.clear();
#if USE_BUFFER_BARRIERS
			buffer_barriers.clear();
#endif
			acceleration_structure_barriers.clear();
		}
	};

	struct SecondaryCommandBuffer {
		LocalVector<uint8_t> instruction_data;
		RenderingDeviceDriver::CommandBufferID command_buffer;
		RenderingDeviceDriver::CommandPoolID command_pool;
		RenderingDeviceDriver::RenderPassID render_pass;
		RenderingDeviceDriver::FramebufferID framebuffer;
		WorkerThreadPool::TaskID task;
	};

	struct Frame {
		TightLocalVector<SecondaryCommandBuffer> secondary_command_buffers;
		uint32_t secondary_command_buffers_used = 0;
	};

	RenderingDeviceDriver *driver = nullptr;
	RenderingDeviceDriver::DriverWorkarounds driver_workarounds;
	RenderPassCreationFunction render_pass_creation_function = nullptr;
	int64_t tracking_frame = 0;
	LocalVector<uint8_t> command_data;
	LocalVector<uint32_t> command_data_offsets;
	LocalVector<RenderingDeviceDriver::TextureBarrier> command_normalization_barriers;
	LocalVector<RenderingDeviceDriver::TextureBarrier> command_transition_barriers;
	LocalVector<RenderingDeviceDriver::BufferBarrier> command_buffer_barriers;
	LocalVector<RenderingDeviceDriver::AccelerationStructureBarrier> command_acceleration_structure_barriers;
	LocalVector<char> command_label_chars;
	LocalVector<Color> command_label_colors;
	LocalVector<uint32_t> command_label_offsets;
	int32_t command_label_index = -1;
	DrawInstructionList draw_instruction_list;
	ComputeInstructionList compute_instruction_list;
	RaytracingInstructionList raytracing_instruction_list;
	uint32_t command_count = 0;
	uint32_t command_label_count = 0;
	LocalVector<RecordedCommandListNode> command_list_nodes;
	LocalVector<RecordedSliceListNode> read_slice_list_nodes;
	LocalVector<RecordedSliceListNode> write_slice_list_nodes;
	int32_t command_timestamp_index = -1;
	int32_t command_synchronization_index = -1;
	bool command_synchronization_pending = false;
	BarrierGroup barrier_group;
	bool driver_honors_barriers : 1;
	bool driver_buffer_clears_with_copy_engine : 1;
	bool driver_texture_clears_with_copy_engine : 1;
	bool driver_buffers_require_transitions : 1;
	bool driver_textures_require_layout_transitions : 1;
	WorkaroundsState workarounds_state;
	TightLocalVector<Frame> frames;
	uint32_t frame = 0;

#ifdef DEV_ENABLED
	RBMap<ResourceTracker *, uint32_t> write_dependency_counters;
#endif

	static String _usage_to_string(ResourceUsage in_usage);
	static bool _is_write_usage(ResourceUsage in_usage);
	static RenderingDeviceDriver::TextureLayout _usage_to_image_layout(ResourceUsage in_usage);
	static RenderingDeviceDriver::BarrierAccessBits _usage_to_access_bits(ResourceUsage in_usage);
	bool _check_command_intersection(ResourceTracker *in_resource_tracker, int32_t in_previous_command_index, int32_t in_command_index) const;
	bool _check_command_partial_coverage(ResourceTracker *in_resource_tracker, int32_t in_command_index) const;
	int32_t _add_to_command_list(int32_t in_command_index, int32_t in_list_index);
	void _add_adjacent_command(int32_t in_previous_command_index, int32_t in_command_index, RecordedCommand *out_command);
	int32_t _add_to_slice_read_list(int32_t in_command_index, Rect2i in_subresources, int32_t in_list_index);
	int32_t _add_to_write_list(int32_t in_command_index, Rect2i in_subresources, int32_t in_list_index, bool in_partial_coverage);
	RecordedCommand *_allocate_command(uint32_t in_command_size, int32_t &out_command_index);
	DrawListInstruction *_allocate_draw_list_instruction(uint32_t in_instruction_size);
	ComputeListInstruction *_allocate_compute_list_instruction(uint32_t in_instruction_size);
	void _check_discardable_attachment_dependency(ResourceTracker *in_resource_tracker, int32_t in_previous_command_index, int32_t in_command_index);
	RaytracingListInstruction *_allocate_raytracing_list_instruction(uint32_t in_instruction_size);
	void _add_command_to_graph(ResourceTracker **in_resource_trackers, ResourceUsage *in_resource_usages, uint32_t in_resource_count, int32_t in_command_index, RecordedCommand *out_command);
	void _add_texture_barrier_to_command(RenderingDeviceDriver::TextureID in_texture_id, BitField<RenderingDeviceDriver::BarrierAccessBits> in_src_access, BitField<RenderingDeviceDriver::BarrierAccessBits> in_dst_access, ResourceUsage in_prev_usage, ResourceUsage in_next_usage, RenderingDeviceDriver::TextureSubresourceRange in_subresources, LocalVector<RenderingDeviceDriver::TextureBarrier> &out_barrier_vector, int32_t &out_barrier_index, int32_t &out_barrier_count);
#if USE_BUFFER_BARRIERS
	void _add_buffer_barrier_to_command(RenderingDeviceDriver::BufferID in_buffer_id, BitField<RenderingDeviceDriver::BarrierAccessBits> in_src_access, BitField<RenderingDeviceDriver::BarrierAccessBits> in_dst_access, int32_t &out_barrier_index, int32_t &out_barrier_count);
#endif
	void _add_acceleration_structure_barrier_to_command(RenderingDeviceDriver::AccelerationStructureID in_acceleration_structure_id, BitField<RenderingDeviceDriver::BarrierAccessBits> in_src_access, BitField<RenderingDeviceDriver::BarrierAccessBits> in_dst_access, LocalVector<RenderingDeviceDriver::AccelerationStructureBarrier> &out_barrier_vector, int32_t &out_barrier_index, int32_t &out_barrier_count);
	void _run_compute_list_command(RenderingDeviceDriver::CommandBufferID in_command_buffer, const uint8_t *in_instruction_data, uint32_t in_instruction_data_size);
	void _get_draw_list_render_pass_and_framebuffer(const RecordedDrawListCommand *in_draw_list_command, RenderingDeviceDriver::RenderPassID &out_render_pass, RenderingDeviceDriver::FramebufferID &out_framebuffer);
	void _run_raytracing_list_command(RenderingDeviceDriver::CommandBufferID in_command_buffer, const uint8_t *in_instruction_data, uint32_t in_instruction_data_size);
	void _run_draw_list_command(RenderingDeviceDriver::CommandBufferID in_command_buffer, const uint8_t *in_instruction_data, uint32_t in_instruction_data_size);
	void _add_draw_list_begin(FramebufferCache *in_framebuffer_cache, RenderingDeviceDriver::RenderPassID in_render_pass, RenderingDeviceDriver::FramebufferID in_framebuffer, Rect2i in_region_arg, VectorView<AttachmentOperation> in_attachment_operations, VectorView<RenderingDeviceDriver::RenderPassClearValue> in_attachment_clear_values, BitField<RenderingDeviceDriver::PipelineStageBits> in_stages, uint32_t in_breadcrumb, bool in_split_cmd_buffer);
	void _run_secondary_command_buffer_task(const SecondaryCommandBuffer *in_secondary);
	void _wait_for_secondary_command_buffer_tasks();
	void _run_render_commands(int32_t in_level, const RecordedCommandSort *in_sorted_commands, uint32_t in_sorted_commands_count, RenderingDeviceDriver::CommandBufferID &out_command_buffer, CommandBufferPool &out_command_buffer_pool, int32_t &out_current_label_index, int32_t &out_current_label_level);
	void _run_label_command_change(RenderingDeviceDriver::CommandBufferID in_command_buffer, int32_t in_new_label_index, int32_t in_new_level, bool in_ignore_previous_value, bool in_use_label_for_empty, const RecordedCommandSort *in_sorted_commands, uint32_t in_sorted_commands_count, int32_t &out_current_label_index, int32_t &out_current_label_level);
	void _boost_priority_for_render_commands(RecordedCommandSort *in_sorted_commands, uint32_t in_sorted_commands_count, uint32_t &out_boosted_priority);
	void _group_barriers_for_render_commands(RenderingDeviceDriver::CommandBufferID in_command_buffer, const RecordedCommandSort *in_sorted_commands, uint32_t in_sorted_commands_count, bool in_full_memory_barrier);
	void _print_render_commands(const RecordedCommandSort *in_sorted_commands, uint32_t in_sorted_commands_count);
	void _print_draw_list(const uint8_t *in_instruction_data, uint32_t in_instruction_data_size);
	void _print_compute_list(const uint8_t *in_instruction_data, uint32_t in_instruction_data_size);
	void _print_raytracing_list(const uint8_t *in_instruction_data, uint32_t in_instruction_data_size);

public:
	RenderingDeviceGraph();
	~RenderingDeviceGraph();
	void initialize(RenderingDeviceDriver *in_driver, RenderPassCreationFunction in_render_pass_creation_function, uint32_t in_frame_count_arg, RenderingDeviceDriver::CommandQueueFamilyID in_secondary_command_queue_family, uint32_t in_secondary_command_buffers_per_frame);
	void finalize();
	void begin();
	void add_blas_build(RenderingDeviceDriver::AccelerationStructureID in_blas, RenderingDeviceDriver::BufferID in_scratch_buffer, ResourceTracker *in_dst_tracker, VectorView<ResourceTracker *> in_src_trackers);
	void add_tlas_build(RenderingDeviceDriver::AccelerationStructureID in_tlas, RenderingDeviceDriver::BufferID in_scratch_buffer, RenderingDeviceDriver::BufferID in_instance_buffer, uint32_t in_instance_offset, uint32_t in_instance_count, ResourceTracker *in_dst_tracker, VectorView<ResourceTracker *> in_src_trackers);
	void add_buffer_clear(RenderingDeviceDriver::BufferID in_dst, ResourceTracker *in_dst_tracker, uint32_t in_offset_arg, uint32_t in_size_arg);
	void add_buffer_copy(RenderingDeviceDriver::BufferID in_src, ResourceTracker *in_src_tracker, RenderingDeviceDriver::BufferID in_dst, ResourceTracker *in_dst_tracker, RenderingDeviceDriver::BufferCopyRegion in_region_arg);
	void add_buffer_get_data(RenderingDeviceDriver::BufferID in_src, ResourceTracker *in_src_tracker, RenderingDeviceDriver::BufferID in_dst, RenderingDeviceDriver::BufferCopyRegion in_region_arg);
	void add_buffer_update(RenderingDeviceDriver::BufferID in_dst, ResourceTracker *in_dst_tracker, VectorView<RecordedBufferCopy> in_buffer_copies);
	void add_driver_callback(RenderingDeviceDriver::DriverCallback in_callback, void *in_userdata, VectorView<ResourceTracker *> in_trackers, VectorView<ResourceUsage> in_usages);
	void add_raytracing_list_begin();
	void add_raytracing_list_bind_pipeline(RenderingDeviceDriver::RaytracingPipelineID in_pipeline);
	void add_raytracing_list_bind_uniform_set(RenderingDeviceDriver::ShaderID in_shader, RenderingDeviceDriver::UniformSetID in_uniform_set, uint32_t set_index);
	void add_raytracing_list_set_push_constant(RenderingDeviceDriver::ShaderID in_shader, const void *in_data_arg, uint32_t in_data_size);
	void add_raytracing_list_trace_rays(const RenderingDeviceDriver::ShaderBindingTable &in_raygen_sbt, const RenderingDeviceDriver::ShaderBindingTable &in_miss_sbt, const RenderingDeviceDriver::ShaderBindingTable &in_hit_sbt, uint32_t in_width_arg, uint32_t in_height_arg, uint32_t in_depth);
	void add_raytracing_list_uniform_set_prepare_for_use(RenderingDeviceDriver::ShaderID in_shader, RenderingDeviceDriver::UniformSetID in_uniform_set, uint32_t set_index);
	void add_raytracing_list_usage(ResourceTracker *in_tracker, ResourceUsage in_usage);
	void add_raytracing_list_usages(VectorView<ResourceTracker *> in_trackers, VectorView<ResourceUsage> in_usages);
	void add_raytracing_list_end();
	void add_compute_list_begin(RenderingDeviceDriver::BreadcrumbMarker in_phase = RenderingDeviceDriver::BreadcrumbMarker::NONE, uint32_t in_breadcrumb_data = 0);
	void add_compute_list_bind_pipeline(RenderingDeviceDriver::PipelineID in_pipeline);
	void add_compute_list_bind_uniform_set(RenderingDeviceDriver::ShaderID in_shader, RenderingDeviceDriver::UniformSetID in_uniform_set, uint32_t set_index);
	void add_compute_list_bind_uniform_sets(RenderingDeviceDriver::ShaderID in_shader, VectorView<RenderingDeviceDriver::UniformSetID> in_uniform_set, uint32_t in_first_set_index, uint32_t in_set_count);
	void add_compute_list_dispatch(uint32_t in_x_groups, uint32_t in_y_groups, uint32_t in_z_groups);
	void add_compute_list_dispatch_indirect(RenderingDeviceDriver::BufferID in_buffer_arg, uint32_t in_offset_arg);
	void add_compute_list_set_push_constant(RenderingDeviceDriver::ShaderID in_shader, const void *in_data_arg, uint32_t in_data_size);
	void add_compute_list_uniform_set_prepare_for_use(RenderingDeviceDriver::ShaderID in_shader, RenderingDeviceDriver::UniformSetID in_uniform_set, uint32_t set_index);
	void add_compute_list_usage(ResourceTracker *in_tracker, ResourceUsage in_usage);
	void add_compute_list_usages(VectorView<ResourceTracker *> in_trackers, VectorView<ResourceUsage> in_usages);
	void add_compute_list_end();
	void add_draw_list_begin(FramebufferCache *in_framebuffer_cache, Rect2i in_region_arg, VectorView<AttachmentOperation> in_attachment_operations, VectorView<RenderingDeviceDriver::RenderPassClearValue> in_attachment_clear_values, BitField<RenderingDeviceDriver::PipelineStageBits> in_stages, uint32_t in_breadcrumb = 0, bool in_split_cmd_buffer = false);
	void add_draw_list_begin(RenderingDeviceDriver::RenderPassID in_render_pass, RenderingDeviceDriver::FramebufferID in_framebuffer, Rect2i in_region_arg, VectorView<AttachmentOperation> in_attachment_operations, VectorView<RenderingDeviceDriver::RenderPassClearValue> in_attachment_clear_values, BitField<RenderingDeviceDriver::PipelineStageBits> in_stages, uint32_t in_breadcrumb = 0, bool in_split_cmd_buffer = false);
	void add_draw_list_bind_index_buffer(RenderingDeviceDriver::BufferID in_buffer_arg, RenderingDeviceDriver::IndexBufferFormat in_format_arg, uint32_t in_offset_arg);
	void add_draw_list_bind_pipeline(RenderingDeviceDriver::PipelineID in_pipeline, BitField<RenderingDeviceDriver::PipelineStageBits> in_pipeline_stage_bits);
	void add_draw_list_bind_uniform_set(RenderingDeviceDriver::ShaderID in_shader, RenderingDeviceDriver::UniformSetID in_uniform_set, uint32_t set_index);
	void add_draw_list_bind_uniform_sets(RenderingDeviceDriver::ShaderID in_shader, VectorView<RenderingDeviceDriver::UniformSetID> in_uniform_set, uint32_t in_first_index, uint32_t in_set_count);
	void add_draw_list_bind_vertex_buffers(Span<RenderingDeviceDriver::BufferID> in_vertex_buffers, Span<uint64_t> in_vertex_buffer_offsets);
	void add_draw_list_clear_attachments(VectorView<RenderingDeviceDriver::AttachmentClear> in_attachments_clear, VectorView<Rect2i> in_attachments_clear_rect);
	void add_draw_list_draw(uint32_t in_vertex_count, uint32_t in_instance_count);
	void add_draw_list_draw_indexed(uint32_t in_index_count, uint32_t in_instance_count, uint32_t in_first_index);
	void add_draw_list_draw_indirect(RenderingDeviceDriver::BufferID in_buffer_arg, uint32_t in_offset_arg, uint32_t in_draw_count, uint32_t in_stride_arg);
	void add_draw_list_draw_indexed_indirect(RenderingDeviceDriver::BufferID in_buffer_arg, uint32_t in_offset_arg, uint32_t in_draw_count, uint32_t in_stride_arg);
	void add_draw_list_execute_commands(RenderingDeviceDriver::CommandBufferID in_command_buffer);
	void add_draw_list_next_subpass(RenderingDeviceDriver::CommandBufferType in_command_buffer_type);
	void add_draw_list_set_blend_constants(const Color &in_color);
	void add_draw_list_set_line_width(float in_width_arg);
	void add_draw_list_set_push_constant(RenderingDeviceDriver::ShaderID in_shader, const void *in_data_arg, uint32_t in_data_size);
	void add_draw_list_set_scissor(Rect2i in_rect_arg);
	void add_draw_list_set_viewport(Rect2i in_rect_arg);
	void add_draw_list_uniform_set_prepare_for_use(RenderingDeviceDriver::ShaderID in_shader, RenderingDeviceDriver::UniformSetID in_uniform_set, uint32_t set_index);
	void add_draw_list_usage(ResourceTracker *in_tracker, ResourceUsage in_usage);
	void add_draw_list_usages(VectorView<ResourceTracker *> in_trackers, VectorView<ResourceUsage> in_usages);
	void add_draw_list_end();
	void add_texture_clear_color(RenderingDeviceDriver::TextureID in_dst, ResourceTracker *in_dst_tracker, const Color &in_color, const RenderingDeviceDriver::TextureSubresourceRange &in_range_arg);
	void add_texture_clear_depth_stencil(RenderingDeviceDriver::TextureID in_dst, ResourceTracker *in_dst_tracker, float in_depth, uint8_t in_stencil, const RenderingDeviceDriver::TextureSubresourceRange &in_range_arg);
	void add_texture_copy(RenderingDeviceDriver::TextureID in_src, ResourceTracker *in_src_tracker, RenderingDeviceDriver::TextureID in_dst, ResourceTracker *in_dst_tracker, VectorView<RenderingDeviceDriver::TextureCopyRegion> in_texture_copy_regions);
	void add_texture_get_data(RenderingDeviceDriver::TextureID in_src, ResourceTracker *in_src_tracker, RenderingDeviceDriver::BufferID in_dst, VectorView<RenderingDeviceDriver::BufferTextureCopyRegion> in_buffer_texture_copy_regions, ResourceTracker *in_dst_tracker = nullptr);
	void add_texture_resolve(RenderingDeviceDriver::TextureID in_src, ResourceTracker *in_src_tracker, RenderingDeviceDriver::TextureID in_dst, ResourceTracker *in_dst_tracker, uint32_t in_src_layer, uint32_t in_src_mipmap, uint32_t in_dst_layer, uint32_t in_dst_mipmap);
	void add_texture_update(RenderingDeviceDriver::TextureID in_dst, ResourceTracker *in_dst_tracker, VectorView<RecordedBufferToTextureCopy> in_buffer_copies, VectorView<ResourceTracker *> in_buffer_trackers = VectorView<ResourceTracker *>());
	void add_capture_timestamp(RenderingDeviceDriver::QueryPoolID in_query_pool, uint32_t in_index);
	void add_synchronization();
	void begin_label(const Span<char> &in_label_name, const Color &in_color);
	void end_label();
	void end(bool in_reorder_commands, bool in_full_barriers, RenderingDeviceDriver::CommandBufferID &out_command_buffer, CommandBufferPool &out_command_buffer_pool);
	static ResourceTracker *resource_tracker_create();
	static void resource_tracker_free(ResourceTracker *in_tracker);
	static FramebufferCache *framebuffer_cache_create();
	static void framebuffer_cache_free(RenderingDeviceDriver *in_driver, FramebufferCache *in_cache);
};

using RDG = RenderingDeviceGraph;
