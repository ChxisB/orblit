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

static uint32_t key_at(uint32_t in_i) {
	uint32_t x = in_i * 2654435761u;
	return x ^ (x >> 15);
}

static void row(const char *in_name_arg, int in_count, uint64_t in_usec) {
	print_line(vformat("%-34s %9d items %9.2f ns per item", in_name_arg, in_count, double(in_usec) * 1000.0 / in_count));
}

template <typename Map>
static void bench_map(const char *in_name_arg, int in_count) {
	Map map;
	uint64_t mark = now();
	for (int i = 0; i < in_count; i++) {
		map.insert(key_at(i), i);
	}
	row(vformat("%s insert", in_name_arg).utf8().get_data(), in_count, now() - mark);

	mark = now();
	uint64_t sum = 0;
	for (int round = 0; round < 4; round++) {
		for (int i = 0; i < in_count; i++) {
			sum += map.find(key_at(i))->value;
		}
	}
	row(vformat("%s find hit", in_name_arg).utf8().get_data(), in_count * 4, now() - mark);

	mark = now();
	for (int round = 0; round < 4; round++) {
		for (int i = 0; i < in_count; i++) {
			sum += map.find(key_at(i + in_count)) == map.end();
		}
	}
	row(vformat("%s find miss", in_name_arg).utf8().get_data(), in_count * 4, now() - mark);

	mark = now();
	for (int round = 0; round < 8; round++) {
		for (const auto &kv : map) {
			sum += kv.value;
		}
	}
	row(vformat("%s iterate", in_name_arg).utf8().get_data(), in_count * 8, now() - mark);

	mark = now();
	for (int i = 0; i < in_count; i += 2) {
		map.erase(key_at(i));
	}
	row(vformat("%s erase half", in_name_arg).utf8().get_data(), in_count / 2, now() - mark);
	CHECK(sum != 1);
}

static void bench_std(int in_count) {
	std::unordered_map<uint32_t, int> map;
	uint64_t mark = now();
	for (int i = 0; i < in_count; i++) {
		map.emplace(key_at(i), i);
	}
	row("std::unordered_map insert", in_count, now() - mark);
	mark = now();
	uint64_t sum = 0;
	for (int round = 0; round < 4; round++) {
		for (int i = 0; i < in_count; i++) {
			sum += map.find(key_at(i))->second;
		}
	}
	row("std::unordered_map find hit", in_count * 4, now() - mark);
	CHECK(sum != 1);
}

static void bench_list_and_vectors(int in_count) {
	uint64_t mark = now();
	List<int> list;
	for (int i = 0; i < in_count; i++) {
		list.push_back(i);
	}
	row("List push_back", in_count, now() - mark);
	mark = now();
	uint64_t sum = 0;
	for (int round = 0; round < 8; round++) {
		for (const int &v : list) {
			sum += v;
		}
	}
	row("List iterate", in_count * 8, now() - mark);
	mark = now();
	while (!list.is_empty()) {
		list.pop_front();
	}
	row("List pop_front", in_count, now() - mark);

	mark = now();
	LocalVector<int> local;
	for (int i = 0; i < in_count; i++) {
		local.push_back(i);
	}
	row("LocalVector push_back", in_count, now() - mark);

	mark = now();
	Vector<int> vec;
	for (int i = 0; i < in_count; i++) {
		vec.push_back(i);
	}
	row("Vector push_back", in_count, now() - mark);
	mark = now();
	for (int round = 0; round < 64; round++) {
		Vector<int> copy = vec;
		copy.write[round] = 1;
		sum += copy.size();
	}
	row("Vector copy then write (COW)", in_count * 64, now() - mark);
	CHECK(sum != 1);
}

static void bench_names(int in_count) {
	LocalVector<String> strings;
	for (int i = 0; i < 1024; i++) {
		strings.push_back(vformat("property_%d", i));
	}
	uint64_t mark = now();
	uint64_t sum = 0;
	for (int i = 0; i < in_count; i++) {
		StringName name(strings[i & 1023]);
		sum += name.hash();
	}
	row("StringName from String", in_count, now() - mark);
	mark = now();
	for (int i = 0; i < in_count; i++) {
		String s = strings[i & 1023] + "_x";
		sum += s.hash();
	}
	row("String concat and hash", in_count, now() - mark);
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
