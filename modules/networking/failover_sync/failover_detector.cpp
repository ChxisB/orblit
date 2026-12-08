/**************************************************************************/
/*  failover_detector.cpp                                                 */

#include "failover_detector.h"

void FailoverDetector::hear(int p_seat, int64_t p_now_ms) {
	if (p_seat < 0 || p_seat >= config.players) {
		return;
	}
	heard[p_seat] = true;
	heard_ms[p_seat] = p_now_ms;
}

void FailoverDetector::report(int p_voter, int64_t p_now_ms, int p_host_silence_ms, int p_shadow_silence_ms) {
	if (p_voter < 0 || p_voter >= config.players) {
		return;
	}
	Report &slot = reports[p_voter];
	slot.valid = true;
	slot.arrived_ms = p_now_ms;
	slot.host_silence_ms = MAX(0, p_host_silence_ms);
	slot.shadow_silence_ms = MAX(0, p_shadow_silence_ms);
}

int64_t FailoverDetector::get_silence(int p_seat, int64_t p_now_ms) const {
	if (p_seat < 0 || p_seat >= config.players || !heard[p_seat]) {
		return NEVER_HEARD;
	}
	return MAX<int64_t>(0, p_now_ms - heard_ms[p_seat]);
}

int64_t FailoverDetector::get_aged_silence(const Report &p_report, int64_t p_age_ms, Subject p_subject) {
	const int silence = p_subject == Subject::HOST ? p_report.host_silence_ms : MIN(p_report.host_silence_ms, p_report.shadow_silence_ms);
	return silence + p_age_ms;
}

FailoverDetector::Votes FailoverDetector::count_votes(int64_t p_now_ms, int p_threshold_ms, Subject p_subject) const {
	Votes votes;
	int64_t newest_age_ms = INT64_MAX;
	for (int i = 0; i < config.players; i++) {
		const int64_t age_ms = MAX<int64_t>(0, p_now_ms - reports[i].arrived_ms);
		if (!reports[i].valid || age_ms > config.report_fresh_ms) {
			continue;
		}
		votes.voters++;
		newest_age_ms = MIN(newest_age_ms, age_ms);
		// A voter must have been quiet for half the threshold itself, so one stale
		// report cannot out-vote players that just heard the authority.
		if (get_aged_silence(reports[i], age_ms, p_subject) * 2 >= p_threshold_ms) {
			votes.yes++;
		}
	}
	votes.fresh = votes.voters > 0 && newest_age_ms < config.hearing_ms;
	return votes;
}
