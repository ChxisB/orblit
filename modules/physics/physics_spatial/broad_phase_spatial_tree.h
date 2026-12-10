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

	[[nodiscard]] static OrblitBoxTree3D::Box _box_of(const AABB &in_aabb_arg) { return { in_aabb_arg.position, in_aabb_arg.position + in_aabb_arg.size }; }
	[[nodiscard]] OrblitBoxTree3D &_tree_of(const Proxy &in_proxy) { return trees[in_proxy.is_static ? STATIC : MOVING]; }
	[[nodiscard]] bool _is_live(ID in_id_arg) const { return in_id_arg != 0 && in_id_arg <= proxies.size() && proxies[in_id_arg - 1].object; }
	[[nodiscard]] bool _may_pair(const Proxy &in_a_arg, const Proxy &in_b_arg) const;
	[[nodiscard]] bool _keeps_pair(const Proxy &in_a_arg, const Proxy &in_b_arg) const;
	[[nodiscard]] bool _has_pair(uint32_t in_a_arg, uint32_t in_b_arg) const;
	[[nodiscard]] bool _is_enterer(uint32_t in_index, uint32_t in_other) const;

	void _queue(uint32_t in_index);
	void _take_moved();
	void _drop_leavers(uint32_t in_index);
	// Only reads the trees and the links, so the chunks run on several threads at once.
	void _find_enterers(uint32_t in_chunk);
	void _add_pair(uint32_t in_index, uint32_t in_other);
	void _unlink(uint32_t in_from, uint32_t in_to);
	void _report_unpair(uint32_t in_index, const Link &in_link) const;

	template <typename TEST>
	int _cull(const TEST &in_test, OrblitCollisionObject3D **in_results, int in_max_results, int *in_result_indices) const;

public:
	ID create(OrblitCollisionObject3D *in_object, int in_subindex = 0, const AABB &in_aabb_arg = AABB(), bool in_static = false) override;
	void move(ID in_id_arg, const AABB &in_aabb_arg) override;
	void set_static(ID in_id_arg, bool in_static) override;
	void remove(ID in_id_arg) override;

	OrblitCollisionObject3D *get_object(ID in_id_arg) const override;
	bool is_static(ID in_id_arg) const override;
	int get_subindex(ID in_id_arg) const override;

	int cull_point(const Vector3 &in_point, OrblitCollisionObject3D **in_results, int in_max_results, int *in_result_indices = nullptr) override;
	int cull_segment(const Vector3 &in_from, const Vector3 &in_to, OrblitCollisionObject3D **in_results, int in_max_results, int *in_result_indices = nullptr) override;
	int cull_aabb(const AABB &in_aabb_arg, OrblitCollisionObject3D **in_results, int in_max_results, int *in_result_indices = nullptr) override;
	void ray_nearest(const Vector3 &in_from, const Vector3 &in_to, RayVisitor in_visitor, void *in_userdata) override;

	void set_pair_callback(PairCallback in_pair_callback, void *in_userdata) override;
	void set_unpair_callback(UnpairCallback in_unpair_callback, void *in_userdata) override;

	void update(OrblitCrew3D &in_crew) override;

	static OrblitBroadPhase3D *_create();
};
