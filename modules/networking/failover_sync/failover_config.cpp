/**************************************************************************/
/*  failover_config.cpp                                                   */

#include "failover_config.h"

Error FailoverConfig::validate(const FailoverConfig &in_config) {
	const bool players_ok = in_config.players >= 2 && in_config.players <= MAX_PLAYERS && in_config.local_player >= 0 && in_config.local_player < in_config.players;
	const bool slots_ok = in_config.slots >= 1 && in_config.slots <= MAX_SLOTS;
	const bool tick_ok = in_config.tick_ms >= 1 && in_config.tick_ms <= 100;
	const bool lead_ok = in_config.lead_ticks >= 1 && in_config.lead_ticks <= MAX_RESIM && in_config.slack_ticks >= 0 && in_config.slack_ticks <= in_config.lead_ticks;
	// The host must be able to speak for at least two ticks before it cuts off.
	const bool detect_ok = in_config.cutoff_margin_ms >= 0 && in_config.detect_ms - in_config.cutoff_margin_ms >= 2 * in_config.tick_ms;
	const bool votes_ok = in_config.report_fresh_ms > 0 && in_config.hearing_ms > 0 && in_config.hearing_ms <= in_config.report_fresh_ms;
	const bool waits_ok = in_config.report_early_ms > 0 && in_config.standby_slow_ms > 0 && in_config.standby_extra_ms >= 0;
	const bool timeouts_ok = in_config.shadow_swap_ms > in_config.detect_ms && in_config.player_timeout_ms > in_config.shadow_swap_ms;
	return players_ok && slots_ok && tick_ok && lead_ok && detect_ok && votes_ok && waits_ok && timeouts_ok ? OK : ERR_INVALID_PARAMETER;
}
