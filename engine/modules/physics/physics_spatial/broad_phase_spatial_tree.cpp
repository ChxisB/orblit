/**************************************************************************/
/*  broad_phase_spatial_tree.cpp                                          */

#include "broad_phase_spatial_tree.h"

#include "collision_object_spatial.h"
#include "crew_spatial.h"

OrblitBroadPhase3D::ID OrblitBroadPhase3DTree::create(OrblitCollisionObject3D *p_object, int p_subindex, const AABB &p_aabb, bool p_static) {
	ERR_FAIL_NULL_V(p_object, 0);
	uint32_t index = proxies.size();
	if (free_proxies.is_empty()) {
		proxies.push_back(Proxy());
	} else {
		index = free_proxies[free_proxies.size() - 1];
		free_proxies.remove_at(free_proxies.size() - 1);
	}
	Proxy &proxy = proxies[index];
	proxy.object = p_object;
	proxy.subindex = p_subindex;
	proxy.is_static = p_static;
	proxy.box = _box_of(p_aabb);
	proxy.leaf = _tree_of(proxy).insert(proxy.box, index);
	_queue(index);
	return index + 1;
}

void OrblitBroadPhase3DTree::move(ID p_id, const AABB &p_aabb) {
	ERR_FAIL_COND(!_is_live(p_id));
	const uint32_t index = p_id - 1;
	Proxy &proxy = proxies[index];
	const OrblitBoxTree3D::Box box = _box_of(p_aabb);
	if (box == proxy.box) {
		return;
	}
	_tree_of(proxy).enlarge(proxy.leaf, box);
	proxy.box = box;
	_queue(index);
}

void OrblitBroadPhase3DTree::set_static(ID p_id, bool p_static) {
	ERR_FAIL_COND(!_is_live(p_id));
	const uint32_t index = p_id - 1;
	Proxy &proxy = proxies[index];
	if (proxy.is_static == p_static) {
		return;
	}
	_tree_of(proxy).remove(proxy.leaf);
	proxy.is_static = p_static;
	proxy.recheck = true;
	proxy.leaf = _tree_of(proxy).insert(proxy.box, index);
	_queue(index);
}

void OrblitBroadPhase3DTree::remove(ID p_id) {
	ERR_FAIL_COND(!_is_live(p_id));
	const uint32_t index = p_id - 1;
	Proxy &proxy = proxies[index];
	for (const Link &link : proxy.links) {
		_unlink(link.other, index);
		_report_unpair(index, link);
	}
	_tree_of(proxy).remove(proxy.leaf);
	// Clearing keeps the list's memory for the next object that takes this slot.
	proxy.links.clear();
	proxy.object = nullptr;
	proxy.leaf = OrblitBoxTree3D::NONE;
	proxy.queued = false;
	proxy.recheck = false;
	proxy.moved_in = 0;
	free_proxies.push_back(index);
}

OrblitCollisionObject3D *OrblitBroadPhase3DTree::get_object(ID p_id) const {
	ERR_FAIL_COND_V(!_is_live(p_id), nullptr);
	return proxies[p_id - 1].object;
}

bool OrblitBroadPhase3DTree::is_static(ID p_id) const {
	ERR_FAIL_COND_V(!_is_live(p_id), false);
	return proxies[p_id - 1].is_static;
}

int OrblitBroadPhase3DTree::get_subindex(ID p_id) const {
	ERR_FAIL_COND_V(!_is_live(p_id), 0);
	return proxies[p_id - 1].subindex;
}

template <typename TEST>
int OrblitBroadPhase3DTree::_cull(const TEST &p_test, OrblitCollisionObject3D **p_results, int p_max_results, int *p_result_indices) const {
	int count = 0;
	const auto record = [&](uint32_t p_index) {
		if (count >= p_max_results) {
			return;
		}
		const Proxy &proxy = proxies[p_index];
		p_results[count] = proxy.object;
		if (p_result_indices) {
			p_result_indices[count] = proxy.subindex;
		}
		count++;
	};
	trees[STATIC].walk(p_test, record);
	trees[MOVING].walk(p_test, record);
	return count;
}

int OrblitBroadPhase3DTree::cull_point(const Vector3 &p_point, OrblitCollisionObject3D **p_results, int p_max_results, int *p_result_indices) {
	const auto test = [&p_point](const OrblitBoxTree3D::Box &p_box) { return p_box.contains(p_point); };
	return _cull(test, p_results, p_max_results, p_result_indices);
}

int OrblitBroadPhase3DTree::cull_segment(const Vector3 &p_from, const Vector3 &p_to, OrblitCollisionObject3D **p_results, int p_max_results, int *p_result_indices) {
	const OrblitBoxTree3D::Ray ray(p_from, p_to);
	const auto test = [&ray](const OrblitBoxTree3D::Box &p_box) {
		real_t entry;
		return ray.enters(p_box, 1, entry);
	};
	return _cull(test, p_results, p_max_results, p_result_indices);
}

int OrblitBroadPhase3DTree::cull_aabb(const AABB &p_aabb, OrblitCollisionObject3D **p_results, int p_max_results, int *p_result_indices) {
	const OrblitBoxTree3D::Box box = _box_of(p_aabb);
	const auto test = [&box](const OrblitBoxTree3D::Box &p_box) { return box.overlaps(p_box); };
	return _cull(test, p_results, p_max_results, p_result_indices);
}

void OrblitBroadPhase3DTree::ray_nearest(const Vector3 &p_from, const Vector3 &p_to, RayVisitor p_visitor, void *p_userdata) {
	const OrblitBoxTree3D::Ray ray(p_from, p_to);
	const auto visit = [&](uint32_t p_index, real_t p_limit) {
		const Proxy &proxy = proxies[p_index];
		return p_visitor(proxy.object, proxy.subindex, p_limit, p_userdata);
	};
	// The limit carries from one tree to the next, so a hit in the first prunes the second.
	real_t limit = 1;
	trees[STATIC].ray_nearest(ray, limit, visit);
	trees[MOVING].ray_nearest(ray, limit, visit);
}

void OrblitBroadPhase3DTree::set_pair_callback(PairCallback p_pair_callback, void *p_userdata) {
	pair_callback = p_pair_callback;
	pair_userdata = p_userdata;
}

void OrblitBroadPhase3DTree::set_unpair_callback(UnpairCallback p_unpair_callback, void *p_userdata) {
	unpair_callback = p_unpair_callback;
	unpair_userdata = p_userdata;
}

void OrblitBroadPhase3DTree::update(OrblitCrew3D &p_crew) {
	if (moved.is_empty()) {
		return;
	}
	update_count++;
	// The moves since the last update only grew the trees, and the search below wants them tight.
	trees[STATIC].rebuild();
	trees[MOVING].rebuild();
	_take_moved();
	// Leavers go first, so a pair that breaks and forms again in one update is reported in that order.
	for (const uint32_t index : moved) {
		_drop_leavers(index);
	}
	const uint32_t chunk_count = (moved.size() + FIND_CHUNK - 1) / FIND_CHUNK;
	enterers.resize(MAX(enterers.size(), chunk_count));
	p_crew.run(OrblitCrew3D::job_of<&OrblitBroadPhase3DTree::_find_enterers>(this), chunk_count, p_crew.get_helper_limit());
	// In chunk order, so pairs are made in the same order on any number of threads.
	for (uint32_t chunk = 0; chunk < chunk_count; chunk++) {
		for (const Enterer &enterer : enterers[chunk]) {
			_add_pair(enterer.index, enterer.other);
		}
	}
	for (const uint32_t index : moved) {
		proxies[index].recheck = false;
	}
	moved.clear();
}

void OrblitBroadPhase3DTree::_queue(uint32_t p_index) {
	Proxy &proxy = proxies[p_index];
	if (!proxy.queued) {
		proxy.queued = true;
		moved.push_back(p_index);
	}
}

// Keeps each live moved proxy once. A removed proxy leaves its index behind, and a reused slot can appear twice.
void OrblitBroadPhase3DTree::_take_moved() {
	uint32_t kept = 0;
	for (const uint32_t index : moved) {
		Proxy &proxy = proxies[index];
		if (proxy.queued) {
			proxy.queued = false;
			proxy.moved_in = update_count;
			moved[kept++] = index;
		}
	}
	moved.resize(kept);
}

bool OrblitBroadPhase3DTree::_may_pair(const Proxy &p_a, const Proxy &p_b) const {
	return !(p_a.is_static && p_b.is_static) && p_a.object->interacts_with(p_b.object);
}

bool OrblitBroadPhase3DTree::_keeps_pair(const Proxy &p_a, const Proxy &p_b) const {
	if (!p_a.box.overlaps(p_b.box)) {
		return false;
	}
	return !(p_a.recheck || p_b.recheck) || _may_pair(p_a, p_b);
}

bool OrblitBroadPhase3DTree::_has_pair(uint32_t p_a, uint32_t p_b) const {
	const bool a_shorter = proxies[p_a].links.size() <= proxies[p_b].links.size();
	const uint32_t from = a_shorter ? p_a : p_b;
	const uint32_t to = a_shorter ? p_b : p_a;
	for (const Link &link : proxies[from].links) {
		if (link.other == to) {
			return true;
		}
	}
	return false;
}

void OrblitBroadPhase3DTree::_drop_leavers(uint32_t p_index) {
	Proxy &proxy = proxies[p_index];
	// Backwards, because removing a link moves the last one into its place.
	for (int64_t i = int64_t(proxy.links.size()) - 1; i >= 0; i--) {
		const Link link = proxy.links[i];
		if (_keeps_pair(proxy, proxies[link.other])) {
			continue;
		}
		proxy.links.remove_at_unordered(i);
		_unlink(link.other, p_index);
		_report_unpair(p_index, link);
	}
}

void OrblitBroadPhase3DTree::_find_enterers(uint32_t p_chunk) {
	LocalVector<Enterer> &found = enterers[p_chunk];
	found.clear();
	const uint32_t end = MIN(moved.size(), (p_chunk + 1) * FIND_CHUNK);
	for (uint32_t i = p_chunk * FIND_CHUNK; i < end; i++) {
		const uint32_t index = moved[i];
		const OrblitBoxTree3D::Box box = proxies[index].box;
		const auto overlaps = [&box](const OrblitBoxTree3D::Box &p_box) { return box.overlaps(p_box); };
		const auto visit = [this, index, &found](uint32_t p_other) {
			if (_is_enterer(index, p_other)) {
				found.push_back({ index, p_other });
			}
		};
		trees[MOVING].walk(overlaps, visit);
		// Static objects never pair with each other.
		if (!proxies[index].is_static) {
			trees[STATIC].walk(overlaps, visit);
		}
	}
}

bool OrblitBroadPhase3DTree::_is_enterer(uint32_t p_index, uint32_t p_other) const {
	const Proxy &proxy = proxies[p_index];
	const Proxy &other = proxies[p_other];
	// Two objects that both moved find each other twice. The one with the lower index makes the pair, so no pair is
	// found twice in one update.
	if (other.moved_in == update_count && p_other < p_index) {
		return false;
	}
	// The shapes of one object never pair with each other.
	return proxy.object != other.object && !_has_pair(p_index, p_other) && _may_pair(proxy, other);
}

void OrblitBroadPhase3DTree::_add_pair(uint32_t p_index, uint32_t p_other) {
	Proxy &proxy = proxies[p_index];
	Proxy &other = proxies[p_other];
	void *data = nullptr;
	if (pair_callback) {
		// The lower index goes first, so a pair gets the same body order whichever proxy moved.
		const Proxy &a = p_index < p_other ? proxy : other;
		const Proxy &b = p_index < p_other ? other : proxy;
		data = pair_callback(a.object, a.subindex, b.object, b.subindex, pair_userdata);
	}
	proxy.links.push_back({ p_other, data });
	other.links.push_back({ p_index, data });
}

void OrblitBroadPhase3DTree::_unlink(uint32_t p_from, uint32_t p_to) {
	LocalVector<Link> &links = proxies[p_from].links;
	for (uint32_t i = 0; i < links.size(); i++) {
		if (links[i].other == p_to) {
			links.remove_at_unordered(i);
			return;
		}
	}
}

void OrblitBroadPhase3DTree::_report_unpair(uint32_t p_index, const Link &p_link) const {
	if (!unpair_callback) {
		return;
	}
	const Proxy &a = proxies[MIN(p_index, p_link.other)];
	const Proxy &b = proxies[MAX(p_index, p_link.other)];
	unpair_callback(a.object, a.subindex, b.object, b.subindex, p_link.data, unpair_userdata);
}

OrblitBroadPhase3D *OrblitBroadPhase3DTree::_create() {
	return memnew(OrblitBroadPhase3DTree);
}
