/**************************************************************************/
/*  rts_unit_grid.h                                                       */

#pragma once

#include "rts_steering.h"

#include "core/containers/hash_map.h"
#include "core/containers/local_vector.h"
#include "core/math/math_funcs.h"
#include "core/math/rect2.h"
#include "core/math/vector2.h"
#include "core/math/vector3.h"
#include "core/object/object_id.h"

// Where the units stand, in square buckets on the ground plane. A search for the nearest unit looks only at the
// buckets that its range touches, so its cost follows how crowded the range is, not how big the match is. A unit
// off the map sits in the bucket at the nearest edge and is still found.
// shortcut: the search reaches as far as the largest extent ever added, so one huge structure widens every search for
// good, rebuild the grid when that shows up in a profile.
class RtsUnitGrid final {
public:
	static constexpr int MAX_SIDE = 1024;
	static constexpr int MAX_TEAMS = 32;

private:
	struct Entry {
		ObjectID id;
		Vector3 at;
		float extent = 0.0f;
		// Counts up as units join, so units of equal reach are told apart the same way on every run.
		uint32_t serial = 0;
		uint32_t bucket = 0;
		uint32_t slot = 0;
		int team = 0;
	};

	// A search reaches a hair further than its range, so rounding at a bucket edge never hides a unit.
	static constexpr float EDGE_PAD = 0.01f;

	Vector2 origin;
	float bucket_size = 1.0f;
	int width = 1;
	int height = 1;
	LocalVector<LocalVector<uint32_t>> buckets;
	LocalVector<Entry> pool;
	LocalVector<uint32_t> free_pool;
	HashMap<ObjectID, uint32_t> entries;
	uint32_t next_serial = 0;
	float max_extent = 0.0f;

	int _get_coord(float p_value, float p_origin, int p_count) const {
		if (Math::is_nan(p_value)) {
			return 0;
		}
		return int(CLAMP(Math::floor((p_value - p_origin) / bucket_size), 0.0f, float(p_count - 1)));
	}

	uint32_t _get_bucket(const Vector3 &p_at) const {
		return uint32_t(_get_coord(p_at.z, origin.y, height) * width + _get_coord(p_at.x, origin.x, width));
	}

	void _attach(uint32_t p_index, uint32_t p_bucket) {
		LocalVector<uint32_t> &list = buckets[p_bucket];
		pool[p_index].bucket = p_bucket;
		pool[p_index].slot = list.size();
		list.push_back(p_index);
	}

	// Swaps the last entry of the bucket into the gap, so the bucket never shifts.
	void _detach(uint32_t p_index) {
		LocalVector<uint32_t> &list = buckets[pool[p_index].bucket];
		const uint32_t last = list[list.size() - 1];
		list[pool[p_index].slot] = last;
		pool[last].slot = pool[p_index].slot;
		list.resize(list.size() - 1);
	}

public:
	RtsUnitGrid() :
			RtsUnitGrid(Rect2(0, 0, 1, 1), 1.0f) {}

	// The map covers the rectangle, in meters on the ground plane. A side holds at least one bucket and at most
	// MAX_SIDE, and a bucket grows to keep a big map inside that.
	RtsUnitGrid(const Rect2 &p_map, float p_bucket_size) :
			origin(p_map.position) {
		const float longest = MAX(p_map.size.x, p_map.size.y);
		bucket_size = MAX(MAX(p_bucket_size, longest / MAX_SIDE), 0.25f);
		width = CLAMP(int(Math::ceil(p_map.size.x / bucket_size)), 1, MAX_SIDE);
		height = CLAMP(int(Math::ceil(p_map.size.y / bucket_size)), 1, MAX_SIDE);
		buckets.resize(width * height);
	}

	[[nodiscard]] int size() const { return int(entries.size()); }
	[[nodiscard]] bool has(const ObjectID &p_id) const { return entries.has(p_id); }
	[[nodiscard]] float get_bucket_size() const { return bucket_size; }
	// The team the unit was added with, or -1 for a unit that is not in the grid.
	[[nodiscard]] int get_team(const ObjectID &p_id) const {
		const uint32_t *found = entries.getptr(p_id);
		return found != nullptr ? pool[*found].team : -1;
	}

	// False for a null id, one that is already in the grid, or a team outside 0 to MAX_TEAMS. The extent is how far
	// the body reaches from its middle, and a value that is not finite counts as zero.
	bool add(const ObjectID &p_id, const Vector3 &p_at, float p_extent, int p_team) {
		if (p_id.is_null() || entries.has(p_id) || p_team < 0 || p_team >= MAX_TEAMS) {
			return false;
		}
		Entry entry;
		entry.id = p_id;
		entry.at = p_at;
		entry.extent = Math::is_finite(p_extent) ? MAX(p_extent, 0.0f) : 0.0f;
		entry.serial = next_serial++;
		entry.team = p_team;
		max_extent = MAX(max_extent, entry.extent);
		uint32_t index = pool.size();
		if (free_pool.is_empty()) {
			pool.push_back(entry);
		} else {
			index = free_pool[free_pool.size() - 1];
			free_pool.resize(free_pool.size() - 1);
			pool[index] = entry;
		}
		entries[p_id] = index;
		_attach(index, _get_bucket(p_at));
		return true;
	}

	// A unit that is not in the grid is ignored.
	void move(const ObjectID &p_id, const Vector3 &p_at) {
		const uint32_t *found = entries.getptr(p_id);
		if (found == nullptr) {
			return;
		}
		const uint32_t index = *found;
		pool[index].at = p_at;
		const uint32_t bucket = _get_bucket(p_at);
		if (bucket != pool[index].bucket) {
			_detach(index);
			_attach(index, bucket);
		}
	}

	// A unit that is not in the grid is ignored.
	void remove(const ObjectID &p_id) {
		const uint32_t *found = entries.getptr(p_id);
		if (found == nullptr) {
			return;
		}
		const uint32_t index = *found;
		_detach(index);
		free_pool.push_back(index);
		entries.erase(p_id);
	}

	// The unit of a team in the mask whose edge is nearest to the point and within the range of it, or a null id.
	// Reach is the flat distance from the point to the middle of the unit, less its extent. Of two units at the same
	// reach the one that joined later wins. The accept function is asked about the units that would improve the
	// result, nearest first is not promised, and it can refuse one, for a unit the caller cannot see.
	template <typename Accept>
	[[nodiscard]] ObjectID find_nearest(const Vector3 &p_from, float p_range, uint32_t p_team_mask, const Accept &p_accept) const {
		const float radius = p_range + max_extent + EDGE_PAD;
		if (!p_from.is_finite() || !(radius >= 0.0f)) {
			return ObjectID();
		}
		const int first_x = _get_coord(p_from.x - radius, origin.x, width);
		const int last_x = _get_coord(p_from.x + radius, origin.x, width);
		const int first_z = _get_coord(p_from.z - radius, origin.y, height);
		const int last_z = _get_coord(p_from.z + radius, origin.y, height);
		const Entry *nearest = nullptr;
		float best = p_range;
		for (int z = first_z; z <= last_z; z++) {
			for (int x = first_x; x <= last_x; x++) {
				for (const uint32_t index : buckets[z * width + x]) {
					const Entry &entry = pool[index];
					const float reach = RtsSteering::get_flat_distance(p_from, entry.at) - entry.extent;
					const bool improves = nearest == nullptr || reach < best || entry.serial > nearest->serial;
					if (((p_team_mask >> entry.team) & 1u) != 0 && reach <= best && improves && p_accept(entry.id, entry.at)) {
						best = reach;
						nearest = &entry;
					}
				}
			}
		}
		return nearest != nullptr ? nearest->id : ObjectID();
	}
};
