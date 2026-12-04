/**************************************************************************/
/*  tls_context_mbedtls.h                                                 */

#pragma once

#include "crypto_mbedtls.h"

#include "core/object/ref_counted.h"

#include <mbedtls/debug.h>
#include <mbedtls/ssl.h>
#include <mbedtls/ssl_cookie.h>

class TLSContextMbedTLS;

class CookieContextMbedTLS : public RefCounted {
	ORBLIT_SOFTCLASS(CookieContextMbedTLS, RefCounted);

	friend class TLSContextMbedTLS;

protected:
	bool inited = false;
	mbedtls_ssl_cookie_ctx cookie_ctx;

public:
	Error setup();
	void clear();

	CookieContextMbedTLS();
	~CookieContextMbedTLS() override;
};

class TLSContextMbedTLS : public RefCounted {
	ORBLIT_SOFTCLASS(TLSContextMbedTLS, RefCounted);

private:
	bool inited = false;
	mbedtls_pk_context pk;
	Ref<X509CertificateMbedTLS> certs;
	Ref<CookieContextMbedTLS> cookies;
	mbedtls_ssl_context tls;
	mbedtls_ssl_config conf;

	Error _setup(int in_endpoint_arg, int in_transport, int in_authmode);

public:
	static void print_mbedtls_error(int in_ret);

	Error init_server(int in_transport, Ref<TLSOptions> in_options, Ref<CookieContextMbedTLS> in_cookies = Ref<CookieContextMbedTLS>());
	Error init_client(int in_transport, const String &in_hostname, Ref<TLSOptions> in_options);
	void clear();

	mbedtls_ssl_context *get_context();

	TLSContextMbedTLS();
	~TLSContextMbedTLS() override;
};
