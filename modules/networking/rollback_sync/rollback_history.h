/**************************************************************************/
/*  rollback_history.h                                                    */

#pragma once

#include "core/containers/local_vector.h"
#include "core/typedefs.h"

// What a session keeps of past states so that it can go back to one. The
// session calls `begin` with the state at the start of a tick, runs the tick,
// and calls `end` with the state it left. Ticks come in order. After a
// `restore` the session runs the ticks from there again.
class RollbackHistory {
public:
	virtual ~RollbackHistory() = default;

	virtual void begin(int64_t p_tick, const int64_t *p_state) = 0;
	// False when the history cannot keep this tick, and the session must stop.
	virtual bool end(int64_t p_tick, const int64_t *p_state) = 0;
	// Writes the state at the start of `p_tick`, or gives false and leaves
	// `p_state` as it was when the history no longer holds that tick.
	virtual bool restore(int64_t p_tick, int64_t *p_state) = 0;
	// Declares that no tick before `p_tick` will be asked for again.
	virtual void settle(int64_t p_tick) = 0;
	// The state at the start of `p_tick` if it is the one last settled, else null.
	virtual const int64_t *get_settled(int64_t p_tick) const = 0;

	virtual int64_t get_byte_count() const = 0;
	// The most slots one tick changed, or 0 for a history that does not count.
	virtual int get_peak_changes() const = 0;
};

// A full copy of the state at every tick of the window.
class SnapshotHistory final : public RollbackHistory {
	int slots;
	int window;
	LocalVector<int64_t> copies;
	LocalVector<int64_t> ticks;

	int ring(int64_t p_tick) const { return int(p_tick % window); }

public:
	SnapshotHistory(int p_slots, int p_window);

	virtual void begin(int64_t p_tick, const int64_t *p_state) override;
	virtual bool end(int64_t p_tick, const int64_t *p_state) override;
	virtual bool restore(int64_t p_tick, int64_t *p_state) override;
	virtual void settle(int64_t p_tick) override;
	virtual const int64_t *get_settled(int64_t p_tick) const override;
	virtual int64_t get_byte_count() const override;
	virtual int get_peak_changes() const override { return 0; }
};

// One full state at the oldest tick that is still open, and for each tick
// after it the slots that tick changed and their new values. The memory is
// the window times `limit` entries, 12 bytes each, plus two states. A tick
// that changes more than `limit` slots cannot be kept. Reading an old state
// copies the base and replays the changes. When `limit` reaches about two
// thirds of the slots, full copies take less memory.
class DeltaHistory final : public RollbackHistory {
	int slots;
	int window;
	int limit;
	bool started = false;
	int64_t base_tick = 0;
	int peak = 0;

	LocalVector<int64_t> base;
	// The state a tick left, to find what the next tick changes.
	LocalVector<int64_t> shadow;
	LocalVector<int32_t> entry_slots;
	LocalVector<int64_t> entry_values;
	LocalVector<int32_t> counts;
	LocalVector<int64_t> recorded;

	int ring(int64_t p_tick) const { return int(p_tick % window); }
	bool is_recorded(int64_t p_tick) const { return recorded[ring(p_tick)] == p_tick; }
	void apply(int64_t p_tick, int64_t *p_state) const;

public:
	DeltaHistory(int p_slots, int p_window, int p_limit);

	virtual void begin(int64_t p_tick, const int64_t *p_state) override;
	virtual bool end(int64_t p_tick, const int64_t *p_state) override;
	virtual bool restore(int64_t p_tick, int64_t *p_state) override;
	virtual void settle(int64_t p_tick) override;
	virtual const int64_t *get_settled(int64_t p_tick) const override;
	virtual int64_t get_byte_count() const override;
	virtual int get_peak_changes() const override { return peak; }
};
