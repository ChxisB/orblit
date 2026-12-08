/**************************************************************************/
/*  test_entity_list.cpp                                                  */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_entity_list)

#include "core/containers/hash_map.h"
#include "core/containers/hash_set.h"
#include "core/containers/local_vector.h"
#include "core/math/random_pcg.h"
#include "scene/stage/entity.h"
#include "scene/stage/entity_list.h"

namespace TestEntityList {

// The rank of each entity, so a test picks the order without a tree.
static HashMap<const Entity *, int> ranks;

struct ByRank {
	bool operator()(const Entity *in_a_arg, const Entity *in_b_arg) const { return ranks[in_a_arg] < ranks[in_b_arg]; }
};

// Entities with rank equal to their index, which are freed with the pool.
struct Pool {
	LocalVector<Entity *> entities;

	explicit Pool(int in_count) {
		for (int i = 0; i < in_count; i++) {
			Entity *entity = heap_new(Entity);
			ranks[entity] = i;
			entities.push_back(entity);
		}
	}

	~Pool() {
		for (Entity *entity : entities) {
			heap_delete(entity);
		}
		ranks.clear();
	}

	void set_rank(int in_index, int in_rank) { ranks[entities[in_index]] = in_rank; }
};

static bool is_in_rank_order(const Vector<Entity *> &in_slots) {
	int last = -1;
	for (Entity *entity : in_slots) {
		if (entity == nullptr) {
			continue;
		}
		if (ranks[entity] <= last) {
			return false;
		}
		last = ranks[entity];
	}
	return true;
}

static int count_holes(const Vector<Entity *> &in_slots) {
	int holes = 0;
	for (Entity *entity : in_slots) {
		holes += entity == nullptr ? 1 : 0;
	}
	return holes;
}

TEST_CASE("[Stage][EntityList] A member joins once and leaves once") {
	Pool pool(3);
	EntityList list;
	CHECK(list.is_empty());
	CHECK(list.add(pool.entities[0]));
	CHECK_FALSE(list.add(pool.entities[0]));
	CHECK_EQ(list.size(), 1);
	CHECK(list.has(pool.entities[0]));
	CHECK_FALSE(list.has(pool.entities[1]));
	CHECK(list.remove(pool.entities[0]));
	CHECK_FALSE(list.remove(pool.entities[0]));
	CHECK(list.is_empty());
}

TEST_CASE("[Stage][EntityList] Sorting puts members in the order of the comparator") {
	Pool pool(200);
	RandomPCG random(5);
	for (int i = 0; i < 200; i++) {
		pool.set_rank(i, i);
	}
	for (int i = 199; i > 0; i--) {
		const int j = int(random.rand() % uint32_t(i + 1));
		const int rank = ranks[pool.entities[i]];
		pool.set_rank(i, ranks[pool.entities[j]]);
		pool.set_rank(j, rank);
	}
	EntityList list;
	for (Entity *entity : pool.entities) {
		list.add(entity);
	}
	list.sort<ByRank>();
	CHECK_EQ(list.get_slots().size(), 200);
	CHECK(is_in_rank_order(list.get_slots()));
}

TEST_CASE("[Stage][EntityList] A removal leaves a hole until the slots are packed") {
	Pool pool(5);
	EntityList list;
	for (Entity *entity : pool.entities) {
		list.add(entity);
	}
	list.sort<ByRank>();
	list.remove(pool.entities[2]);
	CHECK_EQ(list.size(), 4);
	CHECK_EQ(list.get_slots().size(), 5);
	CHECK_EQ(count_holes(list.get_slots()), 1);

	const Vector<Entity *> &ordered = list.get_ordered<ByRank>();
	CHECK_EQ(ordered.size(), 4);
	CHECK_EQ(count_holes(ordered), 0);
	CHECK(is_in_rank_order(ordered));
}

TEST_CASE("[Stage][EntityList] Removing the last slot leaves no hole") {
	Pool pool(3);
	EntityList list;
	for (Entity *entity : pool.entities) {
		list.add(entity);
	}
	list.remove(pool.entities[2]);
	CHECK_EQ(list.get_slots().size(), 2);
}

TEST_CASE("[Stage][EntityList] Holes are packed out once they outnumber the members") {
	Pool pool(100);
	EntityList list;
	for (Entity *entity : pool.entities) {
		list.add(entity);
	}
	list.sort<ByRank>();
	for (int i = 0; i < 90; i++) {
		CHECK(list.remove(pool.entities[i]));
	}
	CHECK_EQ(list.size(), 10);
	CHECK_LE(list.get_slots().size(), 2 * 10 + 16);
	for (int i = 90; i < 100; i++) {
		CHECK(list.has(pool.entities[i]));
	}
	CHECK(is_in_rank_order(list.get_ordered<ByRank>()));
}

TEST_CASE("[Stage][EntityList] Members that join later merge into the sorted head") {
	Pool pool(200);
	for (int i = 0; i < 100; i++) {
		pool.set_rank(i, 2 * i);
		pool.set_rank(100 + i, 2 * i + 1);
	}
	EntityList list;
	for (int i = 0; i < 100; i++) {
		list.add(pool.entities[i]);
	}
	list.sort<ByRank>();
	for (int i = 100; i < 200; i++) {
		list.add(pool.entities[i]);
	}
	list.sort<ByRank>();
	CHECK_EQ(list.get_slots().size(), 200);
	CHECK(is_in_rank_order(list.get_slots()));
	for (Entity *entity : pool.entities) {
		CHECK(list.remove(entity));
	}
	CHECK(list.is_empty());
}

TEST_CASE("[Stage][EntityList] One spawn between sorts keeps the order") {
	Pool pool(300);
	EntityList list;
	RandomPCG random(11);
	LocalVector<int> order;
	for (int i = 0; i < 300; i++) {
		order.push_back(i);
	}
	for (int i = 299; i > 0; i--) {
		const int j = int(random.rand() % uint32_t(i + 1));
		SWAP(order[i], order[j]);
	}
	for (int i = 0; i < 300; i++) {
		pool.set_rank(i, order[i]);
		list.add(pool.entities[i]);
		list.sort<ByRank>();
		CHECK_EQ(list.get_slots().size(), i + 1);
		CHECK(is_in_rank_order(list.get_slots()));
	}
}

TEST_CASE("[Stage][EntityList] Marking the list unsorted sorts it all again") {
	Pool pool(50);
	EntityList list;
	for (Entity *entity : pool.entities) {
		list.add(entity);
	}
	list.sort<ByRank>();
	for (int i = 0; i < 50; i++) {
		pool.set_rank(i, 49 - i);
	}
	list.set_unsorted();
	list.sort<ByRank>();
	CHECK(is_in_rank_order(list.get_slots()));
	CHECK_EQ(list.get_slots()[0], pool.entities[49]);
}

TEST_CASE("[Stage][EntityList] A snapshot is not disturbed by later changes") {
	Pool pool(4);
	EntityList list;
	for (int i = 0; i < 3; i++) {
		list.add(pool.entities[i]);
	}
	list.sort<ByRank>();
	const Vector<Entity *> snapshot = list.get_slots();
	list.remove(pool.entities[0]);
	list.add(pool.entities[3]);
	list.sort<ByRank>();
	CHECK_EQ(snapshot.size(), 3);
	CHECK_EQ(snapshot[0], pool.entities[0]);
	CHECK_EQ(snapshot[2], pool.entities[2]);
}

TEST_CASE("[Stage][EntityList] A member that left can join again") {
	Pool pool(3);
	EntityList list;
	for (Entity *entity : pool.entities) {
		list.add(entity);
	}
	list.sort<ByRank>();
	list.remove(pool.entities[0]);
	CHECK(list.add(pool.entities[0]));
	const Vector<Entity *> &ordered = list.get_ordered<ByRank>();
	CHECK_EQ(ordered.size(), 3);
	CHECK(is_in_rank_order(ordered));
}

TEST_CASE("[Stage][EntityList] Random joins, leaves and sorts match a plain model") {
	constexpr int COUNT = 64;
	Pool pool(COUNT);
	EntityList list;
	HashSet<int> model;
	RandomPCG random(3);
	for (int step = 0; step < 4000; step++) {
		const int index = int(random.rand() % COUNT);
		const uint32_t action = random.rand() % 10;
		if (action < 4) {
			CHECK_EQ(list.add(pool.entities[index]), !model.has(index));
			model.insert(index);
		} else if (action < 8) {
			CHECK_EQ(list.remove(pool.entities[index]), model.has(index));
			model.erase(index);
		} else if (action == 8) {
			list.sort<ByRank>();
		} else {
			list.set_unsorted();
		}
		CHECK_EQ(list.size(), int(model.size()));
		CHECK_EQ(list.has(pool.entities[index]), model.has(index));
		if (step % 25 == 0) {
			const Vector<Entity *> &ordered = list.get_ordered<ByRank>();
			REQUIRE_EQ(ordered.size(), int(model.size()));
			int at = 0;
			for (int i = 0; i < COUNT; i++) {
				if (model.has(i)) {
					CHECK_EQ(ordered[at++], pool.entities[i]);
				}
			}
		}
	}
}

} // namespace TestEntityList
