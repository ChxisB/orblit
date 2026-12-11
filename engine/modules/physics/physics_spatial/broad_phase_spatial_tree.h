/**************************************************************************/
/*  broad_phase_spatial_tree.h                                            */

#pragma once

#include "box_tree_spatial.h"
#include "broad_phase_spatial.h"

// Pairs objects whose fat boxes overlap. Static and moving objects sit in separate trees, so a moved object asks only
// the trees it can pair with. Each object keeps its own list of pairs, so update checks only the pairs of objects
// that moved. Queries only read, so several threads may run them at once, but never while objects move.
class OrblitBroadPhase3DTree final : public OrblitBroadPhase3D {
	struct Link {
		uint32_t other;
		void *data;
	};

	struct Proxy {
		OrblitCollisionObject3D *object = nullptr;
		OrblitBoxTree3D::Box box;
		int32_t leaf = OrblitBoxTree3D::NONE;
		int subindex = 0;
		// The update that last processed this proxy as moved.
		uint32_t moved_in = 0;
		bool is_static = false;
		bool queued = false;
		// set_static can change what this object pairs with, so each of its pairs is tested again.
		bool recheck = false;
		LocalVector<Link> links;
	};

	// A pair a moved proxy found that is not linked yet.
	struct Enterer {
		uint32_t index;
		uint32_t other;
	};

	static constexpr int STATIC = 0;
	static constexpr int MOVING = 1;
	// Moved proxies one thread searches the trees for. Fewer than this search on the calling thread.
	static constexpr uint32_t FIND_CHUNK = 64;

	OrblitBoxTree3D trees[2];
	LocalVector<Proxy> proxies;
	LocalVector<uint32_t> free_proxies;
	LocalVector<uint32_t> moved;
	// What each chunk of moved proxies found. Kept between updates so the memory is reused.
	LocalVector<LocalVector<Enterer>> enterers;
	uint32_t update_count = 0;

	PairCallback pair_callback = nullptr;
	void *pair_userdata = nullptr;
	UnpairCallback unpair_callback = nullptr;
	void *unpair_userdata = nullptr;

	[[nodiscard]] static OrblitBoxTree3D::Box _box_of(const AABB &p_aabb) { return { p_aabb.position, p_aabb.position + p_aabb.size }; }
	[[nodiscard]] OrblitBoxTree3D &_tree_of(const Proxy &p_proxy) { return trees[p_proxy.is_static ? STATIC : MOVING]; }
	[[nodiscard]] bool _is_live(ID p_id) const { return p_id != 0 && p_id <= proxies.size() && proxies[p_id - 1].object; }
	[[nodiscard]] bool _may_pair(const Proxy &p_a, const Proxy &p_b) const;
	[[nodiscard]] bool _keeps_pair(const Proxy &p_a, const Proxy &p_b) const;
	[[nodiscard]] bool _has_pair(uint32_t p_a, uint32_t p_b) const;
	[[nodiscard]] bool _is_enterer(uint32_t p_index, uint32_t p_other) const;

	void _queue(uint32_t p_index);
	void _take_moved();
	void _drop_leavers(uint32_t p_index);
	// Only reads the trees and the links, so the chunks run on several threads at once.
	void _find_enterers(uint32_t p_chunk);
	void _add_pair(uint32_t p_index, uint32_t p_other);
	void _unlink(uint32_t p_from, uint32_t p_to);
	void _report_unpair(uint32_t p_index, const Link &p_link) const;

	template <typename TEST>
	int _cull(const TEST &p_test, OrblitCollisionObject3D **p_results, int p_max_results, int *p_result_indices) const;

public:
	ID create(OrblitCollisionObject3D *p_object, int p_subindex = 0, const AABB &p_aabb = AABB(), bool p_static = false) override;
	void move(ID p_id, const AABB &p_aabb) override;
	void set_static(ID p_id, bool p_static) override;
	void remove(ID p_id) override;

	OrblitCollisionObject3D *get_object(ID p_id) const override;
	bool is_static(ID p_id) const override;
	int get_subindex(ID p_id) const override;

	int cull_point(const Vector3 &p_point, OrblitCollisionObject3D **p_results, int p_max_results, int *p_result_indices = nullptr) override;
	int cull_segment(const Vector3 &p_from, const Vector3 &p_to, OrblitCollisionObject3D **p_results, int p_max_results, int *p_result_indices = nullptr) override;
	int cull_aabb(const AABB &p_aabb, OrblitCollisionObject3D **p_results, int p_max_results, int *p_result_indices = nullptr) override;
	void ray_nearest(const Vector3 &p_from, const Vector3 &p_to, RayVisitor p_visitor, void *p_userdata) override;

	void set_pair_callback(PairCallback p_pair_callback, void *p_userdata) override;
	void set_unpair_callback(UnpairCallback p_unpair_callback, void *p_userdata) override;

	void update(OrblitCrew3D &p_crew) override;

	static OrblitBroadPhase3D *_create();
};
