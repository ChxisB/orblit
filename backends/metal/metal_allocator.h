/**************************************************************************/
/*  metal_allocator.h                                                     */

#pragma once

#include "core/containers/local_vector.h"
#include "core/os/spin_lock.h"

#include <plugins/offset_allocator/offsetAllocator.hpp>

#include <Metal/Metal.hpp>

#include <atomic>

/// Opaque allocation handle. POOL entries reference a pool block plus the
/// OffsetAllocator range (in 256-byte units); DEDICATED entries own a
/// single-resource placement heap. INVALID means there is nothing to return
/// to the allocator (passthrough allocations, committed resources, texture
/// views, external imports).
struct MetalAllocation {
	enum class Kind : uint8_t {
		INVALID,
		POOL,
		DEDICATED,
	};

	Kind kind = Kind::INVALID;
	uint8_t pool = 0;
	uint32_t block = 0; // POOL only.
	OffsetAllocator::Allocation alloc; // POOL only.
	MTL::Heap *heap = nullptr; // DEDICATED only.

	_FORCE_INLINE_ bool is_valid() const { return kind != Kind::INVALID; }
	_FORCE_INLINE_ void invalidate() {
		kind = Kind::INVALID;
		heap = nullptr;
	}
};

struct MetalBuffer {
	NS::SharedPtr<MTL::Buffer> buffer;
	MetalAllocation allocation;
};

struct MetalTexture {
	NS::SharedPtr<MTL::Texture> texture;
	MetalAllocation allocation;
};

#ifdef DEBUG_ENABLED
struct MetalAllocatorStats {
	/// Live statistics for the associated pool.
	struct Pool {
		uint64_t reserved_bytes = 0;
		uint64_t used_bytes = 0;
		// The number of blocks.
		uint32_t block_count = 0;
		// Total number of allocations.
		uint32_t allocation_count = 0;
		// Total number of dedicated heaps.
		uint32_t dedicated_count = 0;
		// Total size of dedicated heaps.
		uint64_t dedicated_bytes = 0;
	};
	Pool pools[3];
};
#endif

/// Abstract allocation interface for the Metal driver. The driver holds a
/// single instance selected by sync mode.
class API_AVAILABLE(macos(11.0), ios(14.0), tvos(14.0)) MetalAllocator {
public:
	static MetalAllocator *create(MTL::Device *in_device_arg, bool in_use_heaps);
	virtual ~MetalAllocator() = default;

	virtual MetalBuffer new_buffer(NS::UInteger in_length_arg, MTL::ResourceOptions in_options) = 0;
	virtual MetalTexture new_texture(const MTL::TextureDescriptor *in_desc_arg) = 0;
	virtual void free_buffer(MetalBuffer &in_buffer_arg) = 0;
	virtual void free_texture(MetalTexture &in_texture) = 0;

	/// Appends all live heaps to out_heaps and returns the generation the
	/// snapshot corresponds to. The generation increments whenever a heap is
	/// created or destroyed; callers cache their heap arrays against it.
	virtual uint64_t get_heaps(LocalVector<MTL::Heap *> &out_heaps) = 0;
	virtual uint64_t get_heap_generation() const = 0;

#ifdef DEBUG_ENABLED
	virtual void get_stats(MetalAllocatorStats &out_stats_arg) = 0;
#endif
};

/// Passthrough: forwards to MTL::Device, returns empty allocation handles.
/// Used in hazard tracking mode. Behavior identical to the pre-allocator
/// driver.
class API_AVAILABLE(macos(11.0), ios(14.0), tvos(14.0)) MetalDeviceAllocator final : public MetalAllocator {
	MTL::Device *device = nullptr;

public:
	explicit MetalDeviceAllocator(MTL::Device *in_device_arg) :
			device(in_device_arg) {}

	MetalBuffer new_buffer(NS::UInteger in_length_arg, MTL::ResourceOptions in_options) override;
	MetalTexture new_texture(const MTL::TextureDescriptor *in_desc_arg) override;
	void free_buffer(MetalBuffer &in_buffer_arg) override;
	void free_texture(MetalTexture &in_texture) override;
	uint64_t get_heaps(LocalVector<MTL::Heap *> &out_heaps) override;
	uint64_t get_heap_generation() const override;
#ifdef DEBUG_ENABLED
	void get_stats(MetalAllocatorStats &out_stats_arg) override;
#endif
};

/// Placement-heap suballocator for barriers mode. Three pools keyed by
/// storage mode (+ CPU cache mode for the write-combined pool); blocks are
/// placement heaps with OffsetAllocator metadata in 256-byte units;
/// resources larger than half a pool's preferred block size get a dedicated
/// single-resource heap.
class API_AVAILABLE(macos(11.0), ios(14.0), tvos(14.0)) MetalHeapAllocator final : public MetalAllocator {
public:
	enum PoolIndex : uint32_t {
		POOL_PRIVATE = 0, // StorageModePrivate; memoryless textures also land here.
		POOL_SHARED = 1, // StorageModeShared, default CPU cache.
		POOL_SHARED_WC = 2, // StorageModeShared, write-combined CPU cache.
		POOL_COUNT = 3,
	};

	/// The smallest allocation the allocator works in, in bytes. OffsetAllocator
	/// hands out ranges in whole units, so every offset is a multiple of 256,
	/// which satisfies the alignment of every resource on Apple silicon
	/// (buffers report 256, textures 128) with no per-allocation padding.
	/// Should a format ever report more than 256, _pool_allocate defends
	/// itself by overallocating and rounding the offset up.
	static constexpr uint64_t UNIT = 256;
	/// How many allocations one block can hold at once. OffsetAllocator
	/// asks for this up front (its default is 128K) because it allocates
	/// all of its bookkeeping in one go, at about 32 bytes per entry.
	///
	/// 16K entries costs about 512 KiB of bookkeeping per block instead of
	/// 4 MiB at the default.
	static constexpr uint32_t MAX_ALLOCS_PER_BLOCK = 16384;

private:
	struct Block {
		NS::SharedPtr<MTL::Heap> heap;
		OffsetAllocator::Allocator *metadata = nullptr;
		// The number of live allocations in this block.
		uint32_t live = 0;
	};

	struct Pool {
		SpinLock mutex;
		LocalVector<Block> blocks;
		LocalVector<MTL::Heap *> dedicated_heaps; // Owned (+1) refs, for get_heaps enumeration.
#ifdef DEBUG_ENABLED
		MetalAllocatorStats::Pool stats;
#endif
		uint32_t empty_blocks = 0;
	};

	MTL::Device *device = nullptr;
	Pool pools[POOL_COUNT];
	/// Incremented each time a heap is created or destroyed so clients know when to update
	/// their own state and refresh residency.
	std::atomic<uint64_t> generation = 1;

	static uint64_t _preferred_block_size(uint32_t in_pool);
	static uint32_t _pool_for_options(MTL::ResourceOptions in_options);
	static uint32_t _pool_for_texture(const MTL::TextureDescriptor *in_desc_arg);
	NS::SharedPtr<MTL::Heap> _create_heap(uint32_t in_pool, uint64_t in_size_arg);
	/// Allocates in_size_arg bytes aligned to in_align from pool in_pool.
	/// On success fills out_allocation (Kind::POOL), out_heap and out_offset_arg.
	bool _pool_allocate(uint32_t in_pool, uint64_t in_size_arg, uint64_t in_align, MetalAllocation &out_allocation, MTL::Heap *&out_heap, uint64_t &out_offset_arg);
	/// Creates a dedicated single-resource heap (Kind::DEDICATED).
	bool _dedicated_allocate(uint32_t in_pool, uint64_t in_size_arg, MetalAllocation &out_allocation, MTL::Heap *&out_heap);
	void _free_allocation(MetalAllocation &in_allocation);

public:
	explicit MetalHeapAllocator(MTL::Device *in_device_arg) :
			device(in_device_arg) {}
	~MetalHeapAllocator() override;

	MetalBuffer new_buffer(NS::UInteger in_length_arg, MTL::ResourceOptions in_options) override;
	MetalTexture new_texture(const MTL::TextureDescriptor *in_desc_arg) override;
	void free_buffer(MetalBuffer &in_buffer_arg) override;
	void free_texture(MetalTexture &in_texture) override;
	uint64_t get_heaps(LocalVector<MTL::Heap *> &out_heaps) override;
	uint64_t get_heap_generation() const override;
#ifdef DEBUG_ENABLED
	void get_stats(MetalAllocatorStats &out_stats_arg) override;
#endif
};
