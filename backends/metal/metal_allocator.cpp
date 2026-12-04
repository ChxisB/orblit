/**************************************************************************/
/*  metal_allocator.cpp                                                   */

#include "backends/metal/metal_allocator.h"

namespace {

class SpinLockGuard {
	const SpinLock &lock;

public:
	explicit SpinLockGuard(const SpinLock &in_lock) :
			lock(in_lock) {
		lock.lock();
	}
	~SpinLockGuard() {
		lock.unlock();
	}
};

} // namespace

#pragma mark - MetalAllocator

MetalAllocator *MetalAllocator::create(MTL::Device *in_device_arg, bool in_use_heaps) {
	if (in_use_heaps) {
		return heap_new(MetalHeapAllocator(in_device_arg));
	}
	return heap_new(MetalDeviceAllocator(in_device_arg));
}

#pragma mark - MetalDeviceAllocator

MetalBuffer MetalDeviceAllocator::new_buffer(NS::UInteger in_length_arg, MTL::ResourceOptions in_options) {
	MetalBuffer result;
	result.buffer = NS::TransferPtr(device->newBuffer(in_length_arg, in_options));
	return result;
}

MetalTexture MetalDeviceAllocator::new_texture(const MTL::TextureDescriptor *in_desc_arg) {
	MetalTexture result;
	result.texture = NS::TransferPtr(device->newTexture(in_desc_arg));
	return result;
}

void MetalDeviceAllocator::free_buffer(MetalBuffer &in_buffer_arg) {
	ASSERT_IN_DEV_BUILD(!in_buffer_arg.allocation.is_valid());
	in_buffer_arg.buffer.reset();
}

void MetalDeviceAllocator::free_texture(MetalTexture &in_texture) {
	ASSERT_IN_DEV_BUILD(!in_texture.allocation.is_valid());
	in_texture.texture.reset();
}

uint64_t MetalDeviceAllocator::get_heaps(LocalVector<MTL::Heap *> &out_heaps) {
	return 0;
}

uint64_t MetalDeviceAllocator::get_heap_generation() const {
	return 0;
}

#ifdef DEBUG_ENABLED
void MetalDeviceAllocator::get_stats(MetalAllocatorStats &out_stats_arg) {
	out_stats_arg = MetalAllocatorStats();
}
#endif

#pragma mark - MetalHeapAllocator

namespace {
constexpr NS::UInteger RESOURCE_CPU_CACHE_MODE_SHIFT = 0;
constexpr NS::UInteger RESOURCE_CPU_CACHE_MODE_MASK = 0xFull << RESOURCE_CPU_CACHE_MODE_SHIFT;
constexpr NS::UInteger RESOURCE_STORAGE_MODE_SHIFT = 4;
constexpr NS::UInteger RESOURCE_STORAGE_MODE_MASK = 0xFull << RESOURCE_STORAGE_MODE_SHIFT;
} // namespace

uint64_t MetalHeapAllocator::_preferred_block_size(uint32_t in_pool) {
	switch (in_pool) {
		case POOL_PRIVATE:
			return 128ull * 1024 * 1024;
		case POOL_SHARED:
			return 32ull * 1024 * 1024;
		case POOL_SHARED_WC:
		default:
			return 16ull * 1024 * 1024;
	}
}

uint32_t MetalHeapAllocator::_pool_for_options(MTL::ResourceOptions in_options) {
	MTL::StorageMode storage = (MTL::StorageMode)((in_options & RESOURCE_STORAGE_MODE_MASK) >> RESOURCE_STORAGE_MODE_SHIFT);
	MTL::CPUCacheMode cache = (MTL::CPUCacheMode)((in_options & RESOURCE_CPU_CACHE_MODE_MASK) >> RESOURCE_CPU_CACHE_MODE_SHIFT);
	if (storage == MTL::StorageModeShared) {
		return cache == MTL::CPUCacheModeWriteCombined ? POOL_SHARED_WC : POOL_SHARED;
	}
	// Private and Memoryless both land in the private pool.
	return POOL_PRIVATE;
}

uint32_t MetalHeapAllocator::_pool_for_texture(const MTL::TextureDescriptor *in_desc_arg) {
	// Memoryless textures may be placed into any heap:
	// newTextureWithDescriptor:offset: permits StorageModeMemoryless
	// regardless of the heap's storage mode.
	return in_desc_arg->storageMode() == MTL::StorageModeShared ? POOL_SHARED : POOL_PRIVATE;
}

NS::SharedPtr<MTL::Heap> MetalHeapAllocator::_create_heap(uint32_t in_pool, uint64_t in_size_arg) {
	NS::SharedPtr<MTL::HeapDescriptor> desc = NS::TransferPtr(MTL::HeapDescriptor::alloc()->init());
	desc->setType(MTL::HeapTypePlacement);
	desc->setStorageMode(in_pool == POOL_PRIVATE ? MTL::StorageModePrivate : MTL::StorageModeShared);
	desc->setCpuCacheMode(in_pool == POOL_SHARED_WC ? MTL::CPUCacheModeWriteCombined : MTL::CPUCacheModeDefaultCache);
	desc->setHazardTrackingMode(MTL::HazardTrackingModeUntracked);
	desc->setSize(in_size_arg);
	return NS::TransferPtr(device->newHeap(desc.get()));
}

bool MetalHeapAllocator::_pool_allocate(uint32_t in_pool, uint64_t in_size_arg, uint64_t in_align, MetalAllocation &out_allocation, MTL::Heap *&out_heap, uint64_t &out_offset_arg) {
	Pool &pool = pools[in_pool];
	uint64_t padded = in_size_arg + (in_align > UNIT ? in_align - 1 : 0);
	uint32_t units = (uint32_t)((padded + UNIT - 1) / UNIT);

	SpinLockGuard lock(pool.mutex);

	uint32_t block_index = UINT32_MAX;
	OffsetAllocator::Allocation alloc{};
	for (uint32_t i = 0; i < pool.blocks.size(); i++) {
		if (pool.blocks[i].metadata == nullptr) {
			continue; // Reclaimed slot.
		}
		alloc = pool.blocks[i].metadata->allocate(units);
		if (alloc.offset != OffsetAllocator::Allocation::NO_SPACE) {
			block_index = i;
			break;
		}
	}

	if (block_index == UINT32_MAX) {
		uint64_t block_size = MAX(_preferred_block_size(in_pool), (padded + UNIT - 1) & ~(UNIT - 1));
		NS::SharedPtr<MTL::Heap> heap = _create_heap(in_pool, block_size);
		RETURN_VALUE_IF_NULL_MSG(heap.get(), false, "Unable to create placement heap.");

		Block block;
		block.heap = heap;
		block.metadata = heap_new(OffsetAllocator::Allocator((uint32_t)(block_size / UNIT), MAX_ALLOCS_PER_BLOCK));

		// Reuse a reclaimed slot if one exists, else append. Block indices
		// stored in live handles must stay stable, so blocks are never erased.
		block_index = pool.blocks.size();
		for (uint32_t i = 0; i < pool.blocks.size(); i++) {
			if (pool.blocks[i].metadata == nullptr && pool.blocks[i].heap.get() == nullptr) {
				block_index = i;
				break;
			}
		}
		if (block_index == pool.blocks.size()) {
			pool.blocks.push_back(block);
		} else {
			pool.blocks[block_index] = block;
		}
#ifdef DEBUG_ENABLED
		pool.stats.block_count++;
		pool.stats.reserved_bytes += heap->size();
#endif
		generation.fetch_add(1, std::memory_order_relaxed);

		alloc = pool.blocks[block_index].metadata->allocate(units);
		RETURN_VALUE_IF(alloc.offset == OffsetAllocator::Allocation::NO_SPACE, false);
	}

	Block &block = pool.blocks[block_index];
	if (block.live == 0 && pool.empty_blocks > 0) {
		pool.empty_blocks--;
	}
	block.live++;
#ifdef DEBUG_ENABLED
	pool.stats.allocation_count++;
	pool.stats.used_bytes += (uint64_t)units * UNIT;
#endif

	uint64_t raw_offset = (uint64_t)alloc.offset * UNIT;
	out_offset_arg = (raw_offset + in_align - 1) & ~(in_align - 1);
	out_heap = block.heap.get();
	out_allocation.kind = MetalAllocation::Kind::POOL;
	out_allocation.pool = (uint8_t)in_pool;
	out_allocation.block = block_index;
	out_allocation.alloc = alloc;
	return true;
}

bool MetalHeapAllocator::_dedicated_allocate(uint32_t in_pool, uint64_t in_size_arg, MetalAllocation &out_allocation, MTL::Heap *&out_heap) {
	NS::SharedPtr<MTL::Heap> heap = _create_heap(in_pool, in_size_arg);
	RETURN_VALUE_IF_NULL_MSG(heap.get(), false, "Unable to create dedicated placement heap.");

	Pool &pool = pools[in_pool];
	SpinLockGuard lock(pool.mutex);
	pool.dedicated_heaps.push_back(heap.get());
	heap->retain(); // dedicated_heaps holds an owned reference.
#ifdef DEBUG_ENABLED
	pool.stats.dedicated_count++;
	pool.stats.dedicated_bytes += heap->size();
#endif
	generation.fetch_add(1, std::memory_order_relaxed);

	out_heap = heap.get();
	out_allocation.kind = MetalAllocation::Kind::DEDICATED;
	out_allocation.pool = (uint8_t)in_pool;
	out_allocation.heap = heap.get();
	out_allocation.heap->retain(); // Handle's owned reference, released in _free_allocation.
	return true;
}

void MetalHeapAllocator::_free_allocation(MetalAllocation &in_allocation) {
	// old_heap takes ownership of the MTL::Heap, so it is released outside any locks.
	NS::SharedPtr<MTL::Heap> old_heap;

	switch (in_allocation.kind) {
		case MetalAllocation::Kind::INVALID:
			break;
		case MetalAllocation::Kind::POOL: {
			Pool &pool = pools[in_allocation.pool];
			SpinLockGuard lock(pool.mutex);
			Block &block = pool.blocks[in_allocation.block];
#ifdef DEBUG_ENABLED
			uint64_t freed_bytes = (uint64_t)block.metadata->allocationSize(in_allocation.alloc) * UNIT;
			pool.stats.allocation_count--;
			pool.stats.used_bytes -= freed_bytes;
#endif
			block.metadata->free(in_allocation.alloc);
			block.live--;
			if (block.live == 0) {
				pool.empty_blocks++;
				// Keep one empty block cached; reclaim beyond that.
				if (pool.empty_blocks > 1) {
#ifdef DEBUG_ENABLED
					pool.stats.block_count--;
					pool.stats.reserved_bytes -= block.heap->size();
#endif
					heap_delete(block.metadata);
					block.metadata = nullptr;
					old_heap = std::move(block.heap);
					pool.empty_blocks--;
					generation.fetch_add(1, std::memory_order_relaxed);
				}
			}
		} break;
		case MetalAllocation::Kind::DEDICATED: {
			Pool &pool = pools[in_allocation.pool];
			SpinLockGuard lock(pool.mutex);
			int64_t idx = pool.dedicated_heaps.find(in_allocation.heap);
			ASSERT_IN_DEV_BUILD(idx >= 0);
			if (likely(idx >= 0)) {
#ifdef DEBUG_ENABLED
				pool.stats.dedicated_count--;
				pool.stats.dedicated_bytes -= in_allocation.heap->size();
#endif
				pool.dedicated_heaps[idx]->release(); // not released here, as in_allocation also has a reference
				pool.dedicated_heaps.remove_at_unordered(idx);
			}
			old_heap = NS::TransferPtr(in_allocation.heap);
			in_allocation.heap = nullptr;
			generation.fetch_add(1, std::memory_order_relaxed);
		} break;
	}
	in_allocation.invalidate();
}

MetalBuffer MetalHeapAllocator::new_buffer(NS::UInteger in_length_arg, MTL::ResourceOptions in_options) {
	uint32_t pool_index = _pool_for_options(in_options);
	MTL::SizeAndAlign sa = device->heapBufferSizeAndAlign(in_length_arg, in_options);
	// Placement-heap resources inherit the heap's hazard tracking; strip
	// hazard bits and pass storage/cache + untracked only.
	MTL::ResourceOptions heap_options = (in_options & (RESOURCE_STORAGE_MODE_MASK | RESOURCE_CPU_CACHE_MODE_MASK)) | MTL::ResourceHazardTrackingModeUntracked;

	MetalBuffer result;
	MTL::Heap *heap = nullptr;
	if (sa.size > _preferred_block_size(pool_index) / 2) {
		if (!_dedicated_allocate(pool_index, sa.size, result.allocation, heap)) {
			return result;
		}
		result.buffer = NS::TransferPtr(heap->newBuffer(in_length_arg, heap_options, 0));
	} else {
		uint64_t offset = 0;
		if (!_pool_allocate(pool_index, sa.size, sa.align, result.allocation, heap, offset)) {
			return result;
		}
		result.buffer = NS::TransferPtr(heap->newBuffer(in_length_arg, heap_options, offset));
	}
	if (!result.buffer) {
		_free_allocation(result.allocation);
	}
	return result;
}

MetalTexture MetalHeapAllocator::new_texture(const MTL::TextureDescriptor *in_desc_arg) {
	uint32_t pool_index = _pool_for_texture(in_desc_arg);
	MTL::SizeAndAlign sa = device->heapTextureSizeAndAlign(in_desc_arg);

	MetalTexture result;
	MTL::Heap *heap = nullptr;
	if (sa.size > _preferred_block_size(pool_index) / 2) {
		if (!_dedicated_allocate(pool_index, sa.size, result.allocation, heap)) {
			return result;
		}
		result.texture = NS::TransferPtr(heap->newTexture(in_desc_arg, 0));
	} else {
		uint64_t offset = 0;
		if (!_pool_allocate(pool_index, sa.size, sa.align, result.allocation, heap, offset)) {
			return result;
		}
		result.texture = NS::TransferPtr(heap->newTexture(in_desc_arg, offset));
	}
	if (!result.texture) {
		_free_allocation(result.allocation);
	}
	return result;
}

void MetalHeapAllocator::free_buffer(MetalBuffer &in_buffer_arg) {
	in_buffer_arg.buffer.reset();
	_free_allocation(in_buffer_arg.allocation);
}

void MetalHeapAllocator::free_texture(MetalTexture &in_texture) {
	in_texture.texture.reset();
	_free_allocation(in_texture.allocation);
}

uint64_t MetalHeapAllocator::get_heaps(LocalVector<MTL::Heap *> &out_heaps) {
	uint64_t gen = generation.load(std::memory_order_relaxed);
	for (uint32_t p = 0; p < POOL_COUNT; p++) {
		Pool &pool = pools[p];
		SpinLockGuard lock(pool.mutex);
		for (const Block &block : pool.blocks) {
			if (block.heap.get() != nullptr) {
				out_heaps.push_back(block.heap.get());
			}
		}
		for (MTL::Heap *heap : pool.dedicated_heaps) {
			out_heaps.push_back(heap);
		}
	}
	return gen;
}

uint64_t MetalHeapAllocator::get_heap_generation() const {
	return generation.load(std::memory_order_relaxed);
}

#ifdef DEBUG_ENABLED
void MetalHeapAllocator::get_stats(MetalAllocatorStats &out_stats_arg) {
	for (uint32_t p = 0; p < POOL_COUNT; p++) {
		SpinLockGuard lock(pools[p].mutex);
		out_stats_arg.pools[p] = pools[p].stats;
	}
}
#endif

MetalHeapAllocator::~MetalHeapAllocator() {
	for (uint32_t p = 0; p < POOL_COUNT; p++) {
		Pool &pool = pools[p];
		for (Block &block : pool.blocks) {
			if (block.metadata != nullptr) {
				heap_delete(block.metadata);
			}
		}
		for (MTL::Heap *heap : pool.dedicated_heaps) {
			heap->release();
		}
	}
}
