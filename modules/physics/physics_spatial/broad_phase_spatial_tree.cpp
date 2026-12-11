/**************************************************************************/
/*  broad_phase_spatial_tree.cpp                                          */

#include "broad_phase_spatial_tree.h"

#include "collision_object_spatial.h"
#include "crew_spatial.h"

OrblitBroadPhase3D::ID OrblitBroadPhase3DTree::create(OrblitCollisionObject3D *in_object, int in_subindex, const AABB &in_aabb_arg, bool in_static) {
	RETURN_VALUE_IF_NULL(in_object, 0);
	uint32_t index = proxies.size();
	if (free_proxies.is_empty()) {
		proxies.push_back(Proxy());
	} else {
		index = free_proxies[free_proxies.size() - 1];
		free_proxies.remove_at(free_proxies.size() - 1);
	}
	Proxy &proxy = proxies[index];
	proxy.object = in_object;
	proxy.subindex = in_subindex;
	proxy.is_static = in_static;
	proxy.box = _box_of(in_aabb_arg);
	proxy.leaf = _tree_of(proxy).insert(proxy.box, index);
	_queue(index);
	return index + 1;
}

void OrblitBroadPhase3DTree::move(ID in_id_arg, const AABB &in_aabb_arg) {
	RETURN_IF(!_is_live(in_id_arg));
	const uint32_t index = in_id_arg - 1;
	Proxy &proxy = proxies[index];
	const OrblitBoxTree3D::Box box = _box_of(in_aabb_arg);
	if (box == proxy.box) {
		return;
	}
	_tree_of(proxy).enlarge(proxy.leaf, box);
	proxy.box = box;
	_queue(index);
}

void OrblitBroadPhase3DTree::set_static(ID in_id_arg, bool in_static) {
	RETURN_IF(!_is_live(in_id_arg));
	const uint32_t index = in_id_arg - 1;
	Proxy &proxy = proxies[index];
	if (proxy.is_static == in_static) {
		return;
	}
	_tree_of(proxy).remove(proxy.leaf);
	proxy.is_static = in_static;
	proxy.recheck = true;
	proxy.leaf = _tree_of(proxy).insert(proxy.box, index);
	_queue(index);
}

void OrblitBroadPhase3DTree::remove(ID in_id_arg) {
	RETURN_IF(!_is_live(in_id_arg));
	const uint32_t index = in_id_arg - 1;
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

OrblitCollisionObject3D *OrblitBroadPhase3DTree::get_object(ID in_id_arg) const {
	RETURN_VALUE_IF(!_is_live(in_id_arg), nullptr);
	return proxies[in_id_arg - 1].object;
}

bool OrblitBroadPhase3DTree::is_static(ID in_id_arg) const {
	RETURN_VALUE_IF(!_is_live(in_id_arg), false);
	return proxies[in_id_arg - 1].is_static;
}

int OrblitBroadPhase3DTree::get_subindex(ID in_id_arg) const {
	RETURN_VALUE_IF(!_is_live(in_id_arg), 0);
	return proxies[in_id_arg - 1].subindex;
}

template <typename TEST>
int OrblitBroadPhase3DTree::_cull(const TEST &in_test, OrblitCollisionObject3D **in_results, int in_max_results, int *in_result_indices) const {
	int count = 0;
	const auto record = [&](uint32_t in_index) {
		if (count >= in_max_results) {
			return;
		}
		const Proxy &proxy = proxies[in_index];
		in_results[count] = proxy.object;
		if (in_result_indices) {
			in_result_indices[count] = proxy.subindex;
		}
		count++;
	};
	trees[STATIC].walk(in_test, record);
	trees[MOVING].walk(in_test, record);
	return count;
}

int OrblitBroadPhase3DTree::cull_point(const Vector3 &in_point, OrblitCollisionObject3D **in_results, int in_max_results, int *in_result_indices) {
	const auto test = [&in_point](const OrblitBoxTree3D::Box &in_box_arg) { return in_box_arg.contains(in_point); };
	return _cull(test, in_results, in_max_results, in_result_indices);
}

int OrblitBroadPhase3DTree::cull_segment(const Vector3 &in_from, const Vector3 &in_to, OrblitCollisionObject3D **in_results, int in_max_results, int *in_result_indices) {
	const OrblitBoxTree3D::Ray ray(in_from, in_to);
	const auto test = [&ray](const OrblitBoxTree3D::Box &in_box_arg) {
		real_t entry;
		return ray.enters(in_box_arg, 1, entry);
	};
	return _cull(test, in_results, in_max_results, in_result_indices);
}

int OrblitBroadPhase3DTree::cull_aabb(const AABB &in_aabb_arg, OrblitCollisionObject3D **in_results, int in_max_results, int *in_result_indices) {
	const OrblitBoxTree3D::Box box = _box_of(in_aabb_arg);
	const auto test = [&box](const OrblitBoxTree3D::Box &in_box_arg) { return box.overlaps(in_box_arg); };
	return _cull(test, in_results, in_max_results, in_result_indices);
}

void OrblitBroadPhase3DTree::ray_nearest(const Vector3 &in_from, const Vector3 &in_to, RayVisitor in_visitor, void *in_userdata) {
	const OrblitBoxTree3D::Ray ray(in_from, in_to);
	const auto visit = [&](uint32_t in_index, real_t in_limit) {
		const Proxy &proxy = proxies[in_index];
		return in_visitor(proxy.object, proxy.subindex, in_limit, in_userdata);
	};
	// The limit carries from one tree to the next, so a hit in the first prunes the second.
	real_t limit = 1;
	trees[STATIC].ray_nearest(ray, limit, visit);
	trees[MOVING].ray_nearest(ray, limit, visit);
}

void OrblitBroadPhase3DTree::set_pair_callback(PairCallback in_pair_callback, void *in_userdata) {
	pair_callback = in_pair_callback;
	pair_userdata = in_userdata;
}

void OrblitBroadPhase3DTree::set_unpair_callback(UnpairCallback in_unpair_callback, void *in_userdata) {
	unpair_callback = in_unpair_callback;
	unpair_userdata = in_userdata;
}

void OrblitBroadPhase3DTree::update(OrblitCrew3D &in_crew) {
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
	in_crew.run(OrblitCrew3D::job_of<&OrblitBroadPhase3DTree::_find_enterers>(this), chunk_count, in_crew.get_helper_limit());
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

void OrblitBroadPhase3DTree::_queue(uint32_t in_index) {
	Proxy &proxy = proxies[in_index];
	if (!proxy.queued) {
		proxy.queued = true;
		moved.push_back(in_index);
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

bool OrblitBroadPhase3DTree::_may_pair(const Proxy &in_a_arg, const Proxy &in_b_arg) const {
	return !(in_a_arg.is_static && in_b_arg.is_static) && in_a_arg.object->interacts_with(in_b_arg.object);
}

bool OrblitBroadPhase3DTree::_keeps_pair(const Proxy &in_a_arg, const Proxy &in_b_arg) const {
	if (!in_a_arg.box.overlaps(in_b_arg.box)) {
		return false;
	}
	return !(in_a_arg.recheck || in_b_arg.recheck) || _may_pair(in_a_arg, in_b_arg);
}

bool OrblitBroadPhase3DTree::_has_pair(uint32_t in_a_arg, uint32_t in_b_arg) const {
	const bool a_shorter = proxies[in_a_arg].links.size() <= proxies[in_b_arg].links.size();
	const uint32_t from = a_shorter ? in_a_arg : in_b_arg;
	const uint32_t to = a_shorter ? in_b_arg : in_a_arg;
	for (const Link &link : proxies[from].links) {
		if (link.other == to) {
			return true;
		}
	}
	return false;
}

void OrblitBroadPhase3DTree::_drop_leavers(uint32_t in_index) {
	Proxy &proxy = proxies[in_index];
	// Backwards, because removing a link moves the last one into its place.
	for (int64_t i = int64_t(proxy.links.size()) - 1; i >= 0; i--) {
		const Link link = proxy.links[i];
		if (_keeps_pair(proxy, proxies[link.other])) {
			continue;
		}
		proxy.links.remove_at_unordered(i);
		_unlink(link.other, in_index);
		_report_unpair(in_index, link);
	}
}

void OrblitBroadPhase3DTree::_find_enterers(uint32_t in_chunk) {
	LocalVector<Enterer> &found = enterers[in_chunk];
	found.clear();
	const uint32_t end = MIN(moved.size(), (in_chunk + 1) * FIND_CHUNK);
	for (uint32_t i = in_chunk * FIND_CHUNK; i < end; i++) {
		const uint32_t index = moved[i];
		const OrblitBoxTree3D::Box box = proxies[index].box;
		const auto overlaps = [&box](const OrblitBoxTree3D::Box &in_box_arg) { return box.overlaps(in_box_arg); };
		const auto visit = [this, index, &found](uint32_t in_other) {
			if (_is_enterer(index, in_other)) {
				found.push_back({ index, in_other });
			}
		};
		trees[MOVING].walk(overlaps, visit);
		// Static objects never pair with each other.
		if (!proxies[index].is_static) {
			trees[STATIC].walk(overlaps, visit);
		}
	}
}

bool OrblitBroadPhase3DTree::_is_enterer(uint32_t in_index, uint32_t in_other) const {
	const Proxy &proxy = proxies[in_index];
	const Proxy &other = proxies[in_other];
	// Two objects that both moved find each other twice. The one with the lower index makes the pair, so no pair is
	// found twice in one update.
	if (other.moved_in == update_count && in_other < in_index) {
		return false;
	}
	// The shapes of one object never pair with each other.
	return proxy.object != other.object && !_has_pair(in_index, in_other) && _may_pair(proxy, other);
}

void OrblitBroadPhase3DTree::_add_pair(uint32_t in_index, uint32_t in_other) {
	Proxy &proxy = proxies[in_index];
	Proxy &other = proxies[in_other];
	void *data = nullptr;
	if (pair_callback) {
		// The lower index goes first, so a pair gets the same body order whichever proxy moved.
		const Proxy &a = in_index < in_other ? proxy : other;
		const Proxy &b = in_index < in_other ? other : proxy;
		data = pair_callback(a.object, a.subindex, b.object, b.subindex, pair_userdata);
	}
	proxy.links.push_back({ in_other, data });
	other.links.push_back({ in_index, data });
}

void OrblitBroadPhase3DTree::_unlink(uint32_t in_from, uint32_t in_to) {
	LocalVector<Link> &links = proxies[in_from].links;
	for (uint32_t i = 0; i < links.size(); i++) {
		if (links[i].other == in_to) {
			links.remove_at_unordered(i);
			return;
		}
	}
}

void OrblitBroadPhase3DTree::_report_unpair(uint32_t in_index, const Link &in_link) const {
	if (!unpair_callback) {
		return;
	}
	const Proxy &a = proxies[MIN(in_index, in_link.other)];
	const Proxy &b = proxies[MAX(in_index, in_link.other)];
	unpair_callback(a.object, a.subindex, b.object, b.subindex, in_link.data, unpair_userdata);
}

OrblitBroadPhase3D *OrblitBroadPhase3DTree::_create() {
	return heap_new(OrblitBroadPhase3DTree);
}
