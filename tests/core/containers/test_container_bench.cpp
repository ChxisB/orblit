/**************************************************************************/
/*  test_container_bench.cpp                                              */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_container_bench)

#include "core/containers/a_hash_map.h"
#include "core/containers/hash_map.h"
#include "core/containers/hash_set.h"
#include "core/containers/list.h"
#include "core/containers/local_vector.h"
#include "core/containers/paged_allocator.h"
#include "core/containers/vector.h"
#include "core/os/os.h"
#include "core/string/print_string.h"
#include "core/string/string_name.h"

#include <unordered_map>

namespace TestContainerBench {

static uint64_t now() {
	return OS::get_singleton()->get_ticks_usec();
}

static uint32_t key_at(uint32_t p_i) {
	uint32_t x = p_i * 2654435761u;
	return x ^ (x >> 15);
}

static void row(const char *p_name, int p_count, uint64_t p_usec) {
	print_line(vformat("%-34s %9d items %9.2f ns per item", p_name, p_count, double(p_usec) * 1000.0 / p_count));
}

template <typename Map>
static void bench_map(const char *p_name, int p_count) {
	Map map;
	uint64_t mark = now();
	for (int i = 0; i < p_count; i++) {
		map.insert(key_at(i), i);
	}
	row(vformat("%s insert", p_name).utf8().get_data(), p_count, now() - mark);

	mark = now();
	uint64_t sum = 0;
	for (int round = 0; round < 4; round++) {
		for (int i = 0; i < p_count; i++) {
			sum += map.find(key_at(i))->value;
		}
	}
	row(vformat("%s find hit", p_name).utf8().get_data(), p_count * 4, now() - mark);

	mark = now();
	for (int round = 0; round < 4; round++) {
		for (int i = 0; i < p_count; i++) {
			sum += map.find(key_at(i + p_count)) == map.end();
		}
	}
	row(vformat("%s find miss", p_name).utf8().get_data(), p_count * 4, now() - mark);

	mark = now();
	for (int round = 0; round < 8; round++) {
		for (const auto &kv : map) {
			sum += kv.value;
		}
	}
	row(vformat("%s iterate", p_name).utf8().get_data(), p_count * 8, now() - mark);

	mark = now();
	for (int i = 0; i < p_count; i += 2) {
		map.erase(key_at(i));
	}
	row(vformat("%s erase half", p_name).utf8().get_data(), p_count / 2, now() - mark);
	CHECK(sum != 1);
}

static void bench_std(int p_count) {
	std::unordered_map<uint32_t, int> map;
	uint64_t mark = now();
	for (int i = 0; i < p_count; i++) {
		map.emplace(key_at(i), i);
	}
	row("std::unordered_map insert", p_count, now() - mark);
	mark = now();
	uint64_t sum = 0;
	for (int round = 0; round < 4; round++) {
		for (int i = 0; i < p_count; i++) {
			sum += map.find(key_at(i))->second;
		}
	}
	row("std::unordered_map find hit", p_count * 4, now() - mark);
	CHECK(sum != 1);
}

static void bench_list_and_vectors(int p_count) {
	uint64_t mark = now();
	List<int> list;
	for (int i = 0; i < p_count; i++) {
		list.push_back(i);
	}
	row("List push_back", p_count, now() - mark);
	mark = now();
	uint64_t sum = 0;
	for (int round = 0; round < 8; round++) {
		for (const int &v : list) {
			sum += v;
		}
	}
	row("List iterate", p_count * 8, now() - mark);
	mark = now();
	while (!list.is_empty()) {
		list.pop_front();
	}
	row("List pop_front", p_count, now() - mark);

	mark = now();
	LocalVector<int> local;
	for (int i = 0; i < p_count; i++) {
		local.push_back(i);
	}
	row("LocalVector push_back", p_count, now() - mark);

	mark = now();
	Vector<int> vec;
	for (int i = 0; i < p_count; i++) {
		vec.push_back(i);
	}
	row("Vector push_back", p_count, now() - mark);
	mark = now();
	for (int round = 0; round < 64; round++) {
		Vector<int> copy = vec;
		copy.write[round] = 1;
		sum += copy.size();
	}
	row("Vector copy then write (COW)", p_count * 64, now() - mark);
	CHECK(sum != 1);
}

static void bench_names(int p_count) {
	LocalVector<String> strings;
	for (int i = 0; i < 1024; i++) {
		strings.push_back(vformat("property_%d", i));
	}
	uint64_t mark = now();
	uint64_t sum = 0;
	for (int i = 0; i < p_count; i++) {
		StringName name(strings[i & 1023]);
		sum += name.hash();
	}
	row("StringName from String", p_count, now() - mark);
	mark = now();
	for (int i = 0; i < p_count; i++) {
		String s = strings[i & 1023] + "_x";
		sum += s.hash();
	}
	row("String concat and hash", p_count, now() - mark);
	CHECK(sum != 1);
}

TEST_CASE("[ContainerBench] What the containers cost" * doctest::skip()) {
	const int n = 500000;
	bench_map<HashMap<uint32_t, int>>("HashMap", n);
	bench_map<HashMap<uint32_t, int, HashMapHasherDefault, HashMapComparatorDefault<uint32_t>, PagedAllocator<HashMapElement<uint32_t, int>>>>("HashMap paged", n);
	bench_map<AHashMap<uint32_t, int>>("AHashMap", n);
	bench_std(n);
	bench_list_and_vectors(n);
	bench_names(n);
}

} // namespace TestContainerBench
