/**************************************************************************/
/*  test_physics_crew_spatial.cpp                                         */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_physics_crew_spatial)

#include "modules/modules_enabled.gen.h" // For physics 3D.

#ifdef MODULE_PHYSICS_SPATIAL_ENABLED

#include "modules/physics/physics_spatial/crew_spatial.h"

namespace TestPhysicsCrew3D {

constexpr uint32_t ITEMS = 1000;
constexpr uint32_t PARTS = 200;
// Each item waits for the items before its group, as a colour waits for the colors before it.
constexpr uint32_t GROUP = 8;

struct Tally {
	std::atomic<uint32_t> runs[ITEMS];
	std::atomic<uint32_t> done{ 0 };

	Tally() {
		for (std::atomic<uint32_t> &count : runs) {
			count.store(0);
		}
	}

	void count(uint32_t in_item) {
		while (done.load(std::memory_order_acquire) < in_item - in_item % GROUP) {
		}
		runs[in_item].fetch_add(1, std::memory_order_relaxed);
		done.fetch_add(1, std::memory_order_release);
	}
};

TEST_CASE("[PhysicsSystem3D] The crew runs each item of each part once") {
	Tally tally;
	OrblitCrew3D crew;
	for (uint32_t part = 0; part < PARTS; part++) {
		tally.done.store(0);
		// Each part is one item shorter, so an item the last part ran past its count would show.
		crew.run(OrblitCrew3D::job_of<&Tally::count>(&tally), ITEMS - part, crew.get_helper_limit());
		if (part == PARTS / 2) {
			// The helpers go home, and the next part wakes them again.
			crew.finish();
		}
	}
	crew.finish();

	uint32_t wrong = 0;
	for (uint32_t item = 0; item < ITEMS; item++) {
		wrong += tally.runs[item].load() != MIN(PARTS, ITEMS - item);
	}
	CHECK_MESSAGE(wrong == 0, wrong, " items ran a wrong number of times.");
}

} // namespace TestPhysicsCrew3D

#endif // MODULE_PHYSICS_SPATIAL_ENABLED
