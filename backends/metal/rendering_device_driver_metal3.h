/**************************************************************************/
/*  rendering_device_driver_metal3.h                                      */

#pragma once

#include "backends/metal/metal3_objects.h"
#include "backends/metal/rendering_device_driver_metal.h"

#include <Metal/Metal.hpp>

namespace MTL3 {

class API_AVAILABLE(macos(11.0), ios(14.0), tvos(14.0)) RenderingDeviceDriverMetal final : public ::RenderingDeviceDriverMetal {
	friend class MDCommandBuffer;
#pragma mark - Generic

	NS::SharedPtr<MTL::CommandQueue> device_queue;

	struct Fence {
		NS::SharedPtr<MTL::SharedEvent> event;
		uint64_t value = 0;
		Fence(NS::SharedPtr<MTL::SharedEvent> in_event) :
				event(in_event) {}
		void signal(MTL::CommandBuffer *in_cb);
		Error wait(uint32_t in_timeout_ms);
	};

	struct Semaphore {
		NS::SharedPtr<MTL::Event> event;
		uint64_t value = 0;
		Semaphore(NS::SharedPtr<MTL::Event> in_event) :
				event(in_event) {}
	};

	Vector<MDCommandBuffer *> command_buffers;

	// GPU timestamps require barrier synchronization, so the level fences order the
	// timestamp encoders against the work they bracket.
	bool timestamp_queries_supported = false;

	Error _execute_and_present_barriers(CommandQueueID in_cmd_queue, VectorView<SemaphoreID> in_wait_semaphores, VectorView<CommandBufferID> in_cmd_buffers, VectorView<SemaphoreID> in_cmd_semaphores, FenceID in_cmd_fence, VectorView<SwapChainID> in_swap_chains);
	Error _execute_and_present(CommandQueueID in_cmd_queue, VectorView<SemaphoreID> in_wait_semaphores, VectorView<CommandBufferID> in_cmd_buffers, VectorView<SemaphoreID> in_cmd_semaphores, FenceID in_cmd_fence, VectorView<SwapChainID> in_swap_chains);

protected:
	Error _create_device() override;
	void _resolve_sync_mode() override;
	MTL::CommandQueue *get_command_queue() const override { return device_queue.get(); }
	void add_residency_set_to_main_queue(MTL::ResidencySet *in_set_arg) override API_AVAILABLE(macos(15.0), ios(18.0), tvos(18.0), visionos(2.0));
	void remove_residency_set_to_main_queue(MTL::ResidencySet *in_set_arg) override API_AVAILABLE(macos(15.0), ios(18.0), tvos(18.0), visionos(2.0));

public:
	Error initialize(uint32_t in_device_index, uint32_t in_frame_count_arg) override;

	FenceID fence_create() override;
	Error fence_wait(FenceID in_fence) override;
	void fence_free(FenceID in_fence) override;

	SemaphoreID semaphore_create() override;
	void semaphore_free(SemaphoreID in_semaphore) override;

	CommandQueueID command_queue_create(CommandQueueFamilyID in_cmd_queue_family, bool in_identify_as_main_queue = false) override;
	Error command_queue_execute_and_present(CommandQueueID in_cmd_queue, VectorView<SemaphoreID> in_wait_semaphores, VectorView<CommandBufferID> in_cmd_buffers, VectorView<SemaphoreID> in_cmd_semaphores, FenceID in_cmd_fence, VectorView<SwapChainID> in_swap_chains) override;
	void command_queue_free(CommandQueueID in_cmd_queue) override;

	CommandPoolID command_pool_create(CommandQueueFamilyID in_cmd_queue_family, CommandBufferType in_cmd_buffer_type) override;
	bool command_pool_reset(CommandPoolID in_cmd_pool) override;
	void command_pool_free(CommandPoolID in_cmd_pool) override;

	CommandBufferID command_buffer_create(CommandPoolID in_cmd_pool) override;

#pragma mark - Timestamp

	QueryPoolID timestamp_query_pool_create(uint32_t in_query_count) override;
	void timestamp_query_pool_free(QueryPoolID in_pool_id) override;
	void timestamp_query_pool_get_results(QueryPoolID in_pool_id, uint32_t in_query_count, uint64_t *out_results) override;
	uint64_t timestamp_query_result_to_time(uint64_t in_result) override;
	void command_timestamp_write(CommandBufferID in_cmd_buffer, QueryPoolID in_pool_id, uint32_t in_index) override;

#pragma mark - Miscellaneous

	String get_api_name() const override { return "Metal"; }

	RenderingDeviceDriverMetal(RenderingContextDriverMetal *in_context_driver);
	~RenderingDeviceDriverMetal();
};

} // namespace MTL3
