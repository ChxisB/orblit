/**************************************************************************/
/*  interaction_math.h                                                    */

#pragma once

#include "core/containers/local_vector.h"

// One interactable found near the interactor, measured from the interactor.
struct InteractionCandidate {
	float distance = 0.0f;
	// Cosine of the angle between where the interactor looks and the direction to the candidate.
	float facing = 1.0f;
	int rank = 0;
	// The candidate's own limit on distance. Zero means no limit.
	float max_distance = 0.0f;
	// True for the interactable that has focus now.
	bool is_current = false;
};

// The focused interactable keeps focus against a rival that is not clearly nearer. Without this, two things at
// almost the same distance swap focus on every scan as the player moves.
constexpr float INTERACTION_STICKINESS = 0.25f;

// Returns the index of the best candidate, or -1 if none qualifies. A higher rank wins. Among equals the
// nearer one wins.
[[nodiscard]] inline int pick_interaction(const LocalVector<InteractionCandidate> &in_candidates, float in_min_facing) {
	int best = -1;
	float best_score = 0.0f;
	int index = 0;
	for (const InteractionCandidate &candidate : in_candidates) {
		const bool too_far = candidate.max_distance > 0.0f && candidate.distance > candidate.max_distance;
		if (!too_far && candidate.facing >= in_min_facing) {
			const float score = candidate.distance - (candidate.is_current ? INTERACTION_STICKINESS : 0.0f);
			const bool outranks = best >= 0 && candidate.rank != in_candidates[best].rank;
			const bool wins = best < 0 || (outranks ? candidate.rank > in_candidates[best].rank : score < best_score);
			if (wins) {
				best = index;
				best_score = score;
			}
		}
		index++;
	}
	return best;
}

// Tracks one press of the interact button against the time the target needs. A command sets the outcome, and
// the caller reads it with get_outcome() until the next command.
class HoldTracker {
public:
	enum Outcome {
		NONE,
		PROGRESS,
		FIRED,
		CANCELLED,
	};

private:
	bool active = false;
	float elapsed = 0.0f;
	Outcome outcome = NONE;

public:
	// A required time of zero fires at once.
	void press(float in_required) {
		elapsed = 0.0f;
		active = in_required > 0.0f;
		outcome = active ? PROGRESS : FIRED;
	}

	void step(float in_delta_arg, float in_required) {
		outcome = NONE;
		if (!active) {
			return;
		}
		elapsed += in_delta_arg;
		active = elapsed < in_required;
		outcome = active ? PROGRESS : FIRED;
	}

	// Also the release of the button, and the loss of the target.
	void cancel() {
		outcome = active ? CANCELLED : NONE;
		active = false;
		elapsed = 0.0f;
	}

	bool is_active() const { return active; }
	Outcome get_outcome() const { return outcome; }
	float get_fraction(float in_required) const { return active && in_required > 0.0f ? MIN(elapsed / in_required, 1.0f) : 0.0f; }
};
