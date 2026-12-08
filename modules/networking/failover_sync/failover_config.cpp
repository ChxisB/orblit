/**************************************************************************/
/*  failover_config.cpp                                                   */

#include "failover_config.h"

Error FailoverConfig::validate(const FailoverConfig &p_config) {
	const bool players_ok = p_config.players >= 2 && p_config.players <= MAX_PLAYERS && p_config.local_player >= 0 && p_config.local_player < p_config.players;
	const bool slots_ok = p_config.slots >= 1 && p_config.slots <= MAX_SLOTS;
	const bool tick_ok = p_config.tick_ms >= 1 && p_config.tick_ms <= 100;
	// The host must be able to speak for at least two ticks before it cuts off.
	const bool lead_ok = p_config.lead_ticks >= 1 && p_config.lead_ticks <= MAX_RESIM && p_config.slack_ticks >= 0 && p_config.slack_ticks <= p_config.lead_ticks;
	const bool detect_ok = p_config.cutoff_margin_ms >= 0 && p_config.detect_ms - p_config.cutoff_margin_ms >= 2 * p_config.tick_ms;
	const bool votes_ok = p_config.report_fresh_ms > 0 && p_config.hearing_ms > 0 && p_config.hearing_ms <= p_config.report_fresh_ms;
	const bool waits_ok = p_config.report_early_ms > 0 && p_config.standby_slow_ms > 0 && p_config.standby_extra_ms >= 0;
	const bool timeouts_ok = p_config.shadow_swap_ms > p_config.detect_ms && p_config.player_timeout_ms > p_config.shadow_swap_ms;
	return players_ok && slots_ok && tick_ok && lead_ok && detect_ok && votes_ok && waits_ok && timeouts_ok ? OK : ERR_INVALID_PARAMETER;
}
