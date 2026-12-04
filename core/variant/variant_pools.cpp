/**************************************************************************/
/*  variant_pools.cpp                                                     */

#include "core/variant/variant_pools.h"

#include "core/containers/paged_allocator.h"
#include "core/math/aabb.h"
#include "core/math/projection.h"
#include "core/math/transform_planar.h"
#include "core/math/transform_spatial.h"

namespace VariantPools {
union BucketSmall {
	BucketSmall() {}
	~BucketSmall() {}
	Transform2D _transform2d;
	::AABB _aabb;
};
static_assert(sizeof(BucketSmall) == VariantPools::BUCKET_SMALL);
static_assert(alignof(BucketSmall) == alignof(real_t));

union BucketMedium {
	BucketMedium() {}
	~BucketMedium() {}
	Basis _basis;
	Transform3D _transform3d;
};
static_assert(sizeof(BucketMedium) == VariantPools::BUCKET_MEDIUM);
static_assert(alignof(BucketMedium) == alignof(real_t));

union BucketLarge {
	BucketLarge() {}
	~BucketLarge() {}
	Projection _projection;
};
static_assert(sizeof(BucketLarge) == VariantPools::BUCKET_LARGE);
static_assert(alignof(BucketLarge) == alignof(real_t));
} //namespace VariantPools

static PagedAllocator<VariantPools::BucketSmall, true> _bucket_small;
static PagedAllocator<VariantPools::BucketMedium, true> _bucket_medium;
static PagedAllocator<VariantPools::BucketLarge, true> _bucket_large;

void *VariantPools::alloc_small() {
	return _bucket_small.alloc();
}

void *VariantPools::alloc_medium() {
	return _bucket_medium.alloc();
}

void *VariantPools::alloc_large() {
	return _bucket_large.alloc();
}

void VariantPools::free_small(void *in_ptr_arg) {
	_bucket_small.free(static_cast<BucketSmall *>(in_ptr_arg));
}

void VariantPools::free_medium(void *in_ptr_arg) {
	_bucket_medium.free(static_cast<BucketMedium *>(in_ptr_arg));
}

void VariantPools::free_large(void *in_ptr_arg) {
	_bucket_large.free(static_cast<BucketLarge *>(in_ptr_arg));
}
