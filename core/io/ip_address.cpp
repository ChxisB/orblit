/**************************************************************************/
/*  ip_address.cpp                                                        */

#include "ip_address.h"
/*
IPAddress::operator Variant() const {
	return operator String();
}*/

IPAddress::operator String() const {
	if (wildcard) {
		return "*";
	}

	if (!valid) {
		return "";
	}

	if (is_ipv4()) {
		// IPv4 address mapped to IPv6.
		return itos(field8[12]) + "." + itos(field8[13]) + "." + itos(field8[14]) + "." + itos(field8[15]);
	}
	String ret;
	for (int i = 0; i < 8; i++) {
		if (i > 0) {
			ret = ret + ":";
		}
		uint16_t num = (field8[i * 2] << 8) + field8[i * 2 + 1];
		ret = ret + String::num_int64(num, 16);
	}

	return ret;
}

bool IPAddress::_parse_ipv6(const String &in_string_arg, IPAddress &out_ip) {
	int len = in_string_arg.length();
	const char32_t *buf = in_string_arg.ptr();

	int cur = 0;
	int shift = -1;
	for (int i = 0; i < len; i++) {
		for (int j = i; j < len; j++) {
			char32_t c = buf[j];
			if (c == ':') {
				if (j + 1 == len) {
					return false; // Can't end with a column (unless part of shortening).
				}
				if (buf[j + 1] == ':') {
					if (shift > -1) {
						return false; // Only one shortening allowed.
					} else if (j == 0) {
						shift = cur;
					} else {
						shift = cur + 1;
					}
					j++;
				} else if (i == j) {
					return false; // Stray column.
				}
				i = j;
				break;
			}
			if (j - i > 3) {
				return false;
			}
			if (c >= '0' && c <= '9') {
				out_ip.field16[cur] = out_ip.field16[cur] << 4;
				out_ip.field16[cur] |= c - '0';
			} else if (c >= 'a' && c <= 'f') {
				out_ip.field16[cur] = out_ip.field16[cur] << 4;
				out_ip.field16[cur] |= 10 + (c - 'a');
			} else if (c >= 'A' && c <= 'F') {
				out_ip.field16[cur] = out_ip.field16[cur] << 4;
				out_ip.field16[cur] |= 10 + (c - 'A');
			} else if (c == '.') {
				// IPv4 mapped IPv6 (e.g. "::FFFF:127.0.0.1").
				if (cur < 1 || out_ip.field16[cur - 1] != 0xFFFF) {
					return false; // IPv6 part must end with FFFF.
				}
				if (shift < 0 && cur != 6) {
					return false; // Needs 5 zeros, and FFFF "0:0:0:0:0:FFFF:127.0.0.1".
				}
				// Only empty bytes allowed before FFFF.
				out_ip.field16[cur] = 0;
				out_ip.field16[cur - 1] = 0;
				while (cur > 0) {
					cur--;
					if (out_ip.field16[cur] != 0) {
						return false;
					}
				}
				out_ip.field16[5] = 0xFFFF;
				return _parse_ipv4(in_string_arg, i, &out_ip.field8[12]);
			} else {
				return false;
			}
			if (j + 1 == len) {
				i = j;
			}
		}
		out_ip.field16[cur] = BSWAP16(out_ip.field16[cur]);
		cur += 1;
		if (cur > 8 || (cur == 8 && i + 1 != len)) {
			return false;
		}
	}
	if (shift < 0) {
		return cur == 8; // Should have parsed 8 16-bits ints.
	} else if (shift > 7) {
		return false; // Can't shorten more than this.
	} else if (shift == cur || cur == 8) {
		return true; // Nothing to do (fields are assumed zeroized).
	}
	// Shift bytes.
	int pad = 8 - cur;
	int blank_end = shift + pad;
	for (int i = 7; i > shift; i--) {
		if (i < blank_end) {
			out_ip.field16[i] = 0;
		} else {
			out_ip.field16[i] = out_ip.field16[i - pad];
			out_ip.field16[i - pad] = 0;
		}
	}
	return true;
}

bool IPAddress::_parse_ipv4(const String &in_string_arg, int in_start, uint8_t *out_dest) {
	int len = in_string_arg.length();
	const char32_t *buf = in_string_arg.ptr();

	int cur = 0;
	uint16_t next = 0;
	bool parsed = false;
	for (int i = in_start; i < len; i++) {
		char32_t c = buf[i];
		if (c == '.') {
			if (!parsed) {
				return false;
			}
			parsed = false;
			out_dest[cur] = next;
			next = 0;
			cur++;
			if (cur > 3) {
				return false;
			}
		} else if (c >= '0' && c <= '9') {
			parsed = true;
			next *= 10;
			next += c - '0';
			if (next > 255) {
				return false;
			}
		} else {
			return false; // Invalid char.
		}
	}
	if (!parsed) {
		return false;
	}
	out_dest[cur] = next;
	return parsed && cur == 3;
}

void IPAddress::clear() {
	memset(&field8[0], 0, sizeof(field8));
	valid = false;
	wildcard = false;
}

bool IPAddress::is_ipv4() const {
	return (field32[0] == 0 && field32[1] == 0 && field16[4] == 0 && field16[5] == 0xffff);
}

const uint8_t *IPAddress::get_ipv4() const {
	RETURN_VALUE_IF_MSG(!is_ipv4(), &(field8[12]), "IPv4 requested, but current IP is IPv6."); // Not the correct IPv4 (it's an IPv6), but we don't want to return a null pointer risking an engine crash.
	return &(field8[12]);
}

void IPAddress::set_ipv4(const uint8_t *in_ip) {
	clear();
	valid = true;
	field16[5] = 0xffff;
	field32[3] = *((const uint32_t *)in_ip);
}

const uint8_t *IPAddress::get_ipv6() const {
	return field8;
}

void IPAddress::set_ipv6(const uint8_t *in_buf_arg) {
	clear();
	valid = true;
	for (int i = 0; i < 16; i++) {
		field8[i] = in_buf_arg[i];
	}
}

bool IPAddress::is_valid_ip_address(const String &in_string_arg) {
	IPAddress addr;
	if (in_string_arg.length() < IPV6_MAX_STRING_LENGTH && in_string_arg.contains_char(':')) {
		return _parse_ipv6(in_string_arg, addr);
	} else if (in_string_arg.length() < IPV4_MAX_STRING_LENGTH) { // Try IPv4.
		return _parse_ipv4(in_string_arg, 0, &addr.field8[12]);
	}
	return false;
}

IPAddress::IPAddress(const String &in_string_arg) {
	clear();

	if (in_string_arg == "*") {
		// Wildcard (not a valid IP).
		wildcard = true;

	} else if (in_string_arg.length() < IPV6_MAX_STRING_LENGTH && in_string_arg.contains_char(':')) {
		// IPv6.
		valid = _parse_ipv6(in_string_arg, *this);
		RETURN_IF_MSG(!valid, "Invalid IPv6 address: " + in_string_arg);

	} else if (in_string_arg.length() < IPV4_MAX_STRING_LENGTH) {
		// IPv4 (mapped to IPv6 internally).
		field16[5] = 0xffff;
		valid = _parse_ipv4(in_string_arg, 0, &field8[12]);
		RETURN_IF_MSG(!valid, "Invalid IPv4 address: " + in_string_arg);

	} else {
		PRINT_ERROR("Invalid IP address.");
	}
}

_FORCE_INLINE_ static void _32_to_buf(uint8_t *in_dst, uint32_t in_n) {
	in_dst[0] = (in_n >> 24) & 0xff;
	in_dst[1] = (in_n >> 16) & 0xff;
	in_dst[2] = (in_n >> 8) & 0xff;
	in_dst[3] = (in_n >> 0) & 0xff;
}

IPAddress::IPAddress(uint32_t in_a_arg, uint32_t in_b_arg, uint32_t in_c, uint32_t in_d, bool in_is_v6) {
	clear();
	valid = true;
	if (!in_is_v6) {
		// Mapped to IPv6.
		field16[5] = 0xffff;
		field8[12] = in_a_arg;
		field8[13] = in_b_arg;
		field8[14] = in_c;
		field8[15] = in_d;
	} else {
		_32_to_buf(&field8[0], in_a_arg);
		_32_to_buf(&field8[4], in_b_arg);
		_32_to_buf(&field8[8], in_c);
		_32_to_buf(&field8[12], in_d);
	}
}
