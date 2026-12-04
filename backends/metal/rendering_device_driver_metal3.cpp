/**************************************************************************/
/*  rendering_device_driver_metal3.cpp                                    */

#include "rendering_device_driver_metal3.h"

#include "backends/metal/pixel_formats.h"
#include "backends/metal/rendering_context_driver_metal.h"
#include "core/config/project_settings.h"
#include "core/os/os.h"
#include "core/string/ustring.h"

namespace MTL3 {

#pragma mark - Fence

void RenderingDeviceDriverMetal::Fence::signal(MTL::CommandBuffer *in_cb) {
	if (in_cb) {
		value++;
		in_cb->encodeSignalEvent(event.get(), value);
	}
}

Error RenderingDeviceDriverMetal::Fence::wait(uint32_t in_timeout_ms) {
	if (unlikely(value == 0)) {
		PRINT_WARNING_ONCE("Never signaled fence.");
		return OK;
	}
	bool signaled = event->waitUntilSignaledValue(value, in_timeout_ms);
	if (!signaled) {
#ifdef DEBUG_ENABLED
		PRINT_ERROR("timeout waiting for fence");
#endif
		return ERR_TIMEOUT;
	}
	return OK;
}

#pragma mark - Constructor / Destructor

RenderingDeviceDriverMetal::RenderingDeviceDriverMetal(RenderingContextDriverMetal *in_context_driver) :
		::RenderingDeviceDriverMetal(in_context_driver) {
}

RenderingDeviceDriverMetal::~RenderingDeviceDriverMetal() {
	for (MDCommandBuffer *cb : command_buffers) {
		heap_delete(cb);
	}
}

#pragma mark - Initialization

Error RenderingDeviceDriverMetal::_create_device() {
	Error err = ::RenderingDeviceDriverMetal::_create_device();
	RETURN_VALUE_IF(err, err);

	device_queue = NS::TransferPtr(device->newCommandQueue());
	RETURN_VALUE_IF_NULL(device_queue.get(), ERR_CANT_CREATE);
	device_queue->setLabel(MTLSTR("Orblit Main Command Queue"));

	return OK;
}

void RenderingDeviceDriverMetal::_resolve_sync_mode() {
	if (sync_mode == Barriers) {
		print_verbose("Metal 3: Barrier synchronization enabled.");
		base_hazard_tracking = MTL::ResourceHazardTrackingModeUntracked;
		// Apple GPUs only sample counters at stage boundaries, which is all the
		// timestamp encoders rely on.
		timestamp_queries_supported = device->supportsCounterSampling(MTL::CounterSamplingPointAtStageBoundary);
	} else {
		print_verbose("Metal 3: Native hazard tracking enabled.");
	}
}

Error RenderingDeviceDriverMetal::initialize(uint32_t in_device_index, uint32_t in_frame_count_arg) {
	Error err = _initialize(in_device_index, in_frame_count_arg);
	RETURN_VALUE_IF(err, err);

	return OK;
}

#pragma mark - Residency

void RenderingDeviceDriverMetal::add_residency_set_to_main_queue(MTL::ResidencySet *in_set_arg) {
}

void RenderingDeviceDriverMetal::remove_residency_set_to_main_queue(MTL::ResidencySet *in_set_arg) {
}

#pragma mark - Fences

RenderingDeviceDriver::FenceID RenderingDeviceDriverMetal::fence_create() {
	Fence *fence = heap_new(Fence(NS::TransferPtr(device->newSharedEvent())));
	return FenceID(fence);
}

Error RenderingDeviceDriverMetal::fence_wait(FenceID in_fence) {
	Fence *fence = (Fence *)(in_fence.id);
	return fence->wait(2000);
}

void RenderingDeviceDriverMetal::fence_free(FenceID in_fence) {
	Fence *fence = (Fence *)(in_fence.id);
	heap_delete(fence);
}

#pragma mark - Semaphores

RenderingDeviceDriver::SemaphoreID RenderingDeviceDriverMetal::semaphore_create() {
	if (sync_mode != HazardTracking) {
		Semaphore *sem = heap_new(Semaphore(NS::TransferPtr(device->newEvent())));
		return SemaphoreID(sem);
	}
	return SemaphoreID(1);
}

void RenderingDeviceDriverMetal::semaphore_free(SemaphoreID in_semaphore) {
	if (sync_mode != HazardTracking) {
		Semaphore *sem = (Semaphore *)(in_semaphore.id);
		heap_delete(sem);
	}
}

#pragma mark - Command Queues

RenderingDeviceDriver::CommandQueueID RenderingDeviceDriverMetal::command_queue_create(CommandQueueFamilyID in_cmd_queue_family, bool in_identify_as_main_queue) {
	return CommandQueueID(1);
}

Error RenderingDeviceDriverMetal::_execute_and_present_barriers(CommandQueueID in_cmd_queue, VectorView<SemaphoreID> in_wait_sem, VectorView<CommandBufferID> in_cmd_buffers, VectorView<SemaphoreID> in_cmd_sem, FenceID in_cmd_fence, VectorView<SwapChainID> in_swap_chains) {
	uint32_t size = in_cmd_buffers.size();
	if (size == 0) {
		return OK;
	}

	if (in_wait_sem.size() > 0) {
		MTL::CommandBuffer *cb = device_queue->commandBuffer();
#ifdef DEV_ENABLED
		cb->setLabel(MTLSTR("Wait Command Buffer"));
#endif
		for (uint32_t i = 0; i < in_wait_sem.size(); i++) {
			Semaphore *sem = (Semaphore *)in_wait_sem[i].id;
			cb->encodeWait(sem->event.get(), sem->value);
		}
		cb->commit();
	}

	for (uint32_t i = 0; i < size - 1; i++) {
		MDCommandBuffer *cmd_buffer = (MDCommandBuffer *)(in_cmd_buffers[i].id);
		cmd_buffer->commit();
	}

	// The last command buffer will signal the fence and semaphores.
	MDCommandBuffer *cmd_buffer = (MDCommandBuffer *)(in_cmd_buffers[size - 1].id);
	Fence *fence = (Fence *)(in_cmd_fence.id);
	if (fence != nullptr) {
		cmd_buffer->end();
		MTL::CommandBuffer *cb = cmd_buffer->get_command_buffer();
		fence->signal(cb);
	}

	for (uint32_t i = 0; i < in_swap_chains.size(); i++) {
		SwapChain *swap_chain = (SwapChain *)(in_swap_chains[i].id);
		RenderingContextDriverMetal::Surface *metal_surface = (RenderingContextDriverMetal::Surface *)(swap_chain->surface);
		metal_surface->present(cmd_buffer);
	}

	cmd_buffer->commit();

	if (in_cmd_sem.size() > 0) {
		MTL::CommandBuffer *cb = device_queue->commandBuffer();
		for (uint32_t i = 0; i < in_cmd_sem.size(); i++) {
			Semaphore *sem = (Semaphore *)in_cmd_sem[i].id;
			sem->value++;
			cb->encodeSignalEvent(sem->event.get(), sem->value);
		}
		cb->commit();
	}

	return OK;
}

Error RenderingDeviceDriverMetal::_execute_and_present(CommandQueueID in_cmd_queue, VectorView<SemaphoreID> in_wait_sem, VectorView<CommandBufferID> in_cmd_buffers, VectorView<SemaphoreID> in_cmd_sem, FenceID in_cmd_fence, VectorView<SwapChainID> in_swap_chains) {
	uint32_t size = in_cmd_buffers.size();
	if (size == 0) {
		return OK;
	}

	for (uint32_t i = 0; i < size - 1; i++) {
		MDCommandBuffer *cmd_buffer = (MDCommandBuffer *)(in_cmd_buffers[i].id);
		cmd_buffer->commit();
	}

	// The last command buffer will signal the fence and semaphores.
	MDCommandBuffer *cmd_buffer = (MDCommandBuffer *)(in_cmd_buffers[size - 1].id);
	Fence *fence = (Fence *)(in_cmd_fence.id);
	if (fence != nullptr) {
		cmd_buffer->end();
		MTL::CommandBuffer *cb = cmd_buffer->get_command_buffer();
		fence->signal(cb);
	}

	for (uint32_t i = 0; i < in_swap_chains.size(); i++) {
		SwapChain *swap_chain = (SwapChain *)(in_swap_chains[i].id);
		RenderingContextDriverMetal::Surface *metal_surface = (RenderingContextDriverMetal::Surface *)(swap_chain->surface);
		metal_surface->present(cmd_buffer);
	}

	cmd_buffer->commit();

	return OK;
}

Error RenderingDeviceDriverMetal::command_queue_execute_and_present(CommandQueueID in_cmd_queue, VectorView<SemaphoreID> in_wait_sem, VectorView<CommandBufferID> in_cmd_buffers, VectorView<SemaphoreID> in_cmd_sem, FenceID in_cmd_fence, VectorView<SwapChainID> in_swap_chains) {
	Error res;
	if (sync_mode != HazardTracking) {
		res = _execute_and_present_barriers(in_cmd_queue, in_wait_sem, in_cmd_buffers, in_cmd_sem, in_cmd_fence, in_swap_chains);
	} else {
		res = _execute_and_present(in_cmd_queue, in_wait_sem, in_cmd_buffers, in_cmd_sem, in_cmd_fence, in_swap_chains);
	}
	RETURN_VALUE_IF(res != OK, res);

	if (in_swap_chains.size() > 0) {
		// Used as a signal that we're presenting, so this is the end of a frame.
		MTL::CaptureScope *scope = device_scope.get();
		scope->endScope();
		scope->beginScope();
	}

	return OK;
}

void RenderingDeviceDriverMetal::command_queue_free(CommandQueueID in_cmd_queue) {
}

#pragma mark - Command Pools

RenderingDeviceDriver::CommandPoolID RenderingDeviceDriverMetal::command_pool_create(CommandQueueFamilyID in_cmd_queue_family, CommandBufferType in_cmd_buffer_type) {
	ASSERT_IN_DEV_BUILD(in_cmd_buffer_type == COMMAND_BUFFER_TYPE_PRIMARY);
	return CommandPoolID(reinterpret_cast<uint64_t>(device_queue.get()));
}

bool RenderingDeviceDriverMetal::command_pool_reset(CommandPoolID in_cmd_pool) {
	return true;
}

void RenderingDeviceDriverMetal::command_pool_free(CommandPoolID in_cmd_pool) {
	// Nothing to free - the device_queue is managed by SharedPtr.
}

#pragma mark - Timestamp

RenderingDeviceDriver::QueryPoolID RenderingDeviceDriverMetal::timestamp_query_pool_create(uint32_t in_query_count) {
	if (timestamp_queries_supported) {
		QueryPool *pool = QueryPool::create(device, in_query_count);
		if (pool != nullptr) {
			return QueryPoolID(pool);
		}
		PRINT_WARNING_ONCE("Metal 3: The device does not expose the timestamp counter set; GPU timestamps are unavailable.");
		timestamp_queries_supported = false;
	}
	return ::RenderingDeviceDriverMetal::timestamp_query_pool_create(in_query_count);
}

void RenderingDeviceDriverMetal::timestamp_query_pool_free(QueryPoolID in_pool_id) {
	if (!timestamp_queries_supported) {
		return ::RenderingDeviceDriverMetal::timestamp_query_pool_free(in_pool_id);
	}
	QueryPool *pool = (QueryPool *)(in_pool_id.id);
	heap_delete(pool);
}

void RenderingDeviceDriverMetal::timestamp_query_pool_get_results(QueryPoolID in_pool_id, uint32_t in_query_count, uint64_t *out_results) {
	if (!timestamp_queries_supported) {
		return ::RenderingDeviceDriverMetal::timestamp_query_pool_get_results(in_pool_id, in_query_count, out_results);
	}
	QueryPool *pool = (QueryPool *)(in_pool_id.id);
	pool->get_results(in_query_count, out_results);
}

uint64_t RenderingDeviceDriverMetal::timestamp_query_result_to_time(uint64_t in_result) {
	return in_result; // Already converted to nanoseconds in get_results.
}

void RenderingDeviceDriverMetal::command_timestamp_write(CommandBufferID in_cmd_buffer, QueryPoolID in_pool_id, uint32_t in_index) {
	if (!timestamp_queries_supported) {
		return ::RenderingDeviceDriverMetal::command_timestamp_write(in_cmd_buffer, in_pool_id, in_index);
	}
	MDCommandBuffer *cmd = (MDCommandBuffer *)(in_cmd_buffer.id);
	QueryPool *pool = (QueryPool *)(in_pool_id.id);
	cmd->timestamp_write(pool, in_index);
}

#pragma mark - Command Buffers

RenderingDeviceDriver::CommandBufferID RenderingDeviceDriverMetal::command_buffer_create(CommandPoolID in_cmd_pool) {
	MTL::CommandQueue *queue = reinterpret_cast<MTL::CommandQueue *>(in_cmd_pool.id);
	MDCommandBuffer *obj = heap_new(MDCommandBuffer(queue, this));
	command_buffers.push_back(obj);
	return CommandBufferID(obj);
}

} // namespace MTL3
