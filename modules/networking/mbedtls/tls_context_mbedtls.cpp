/**************************************************************************/
/*  tls_context_mbedtls.cpp                                               */

#include "tls_context_mbedtls.h"

#include "core/config/project_settings.h"

#ifdef TOOLS_ENABLED
#include "editor/settings/editor_settings.h"
#endif // TOOLS_ENABLED

static void my_debug(void *ctx, int level,
		const char *file, int line,
		const char *str) {
	printf("%s:%04d: %s", file, line, str);
	fflush(stdout);
}

void TLSContextMbedTLS::print_mbedtls_error(int in_ret) {
	printf("mbedtls error: returned -0x%x\n\n", -in_ret);
	fflush(stdout);
}

/// CookieContextMbedTLS

Error CookieContextMbedTLS::setup() {
	RETURN_VALUE_IF_MSG(inited, ERR_ALREADY_IN_USE, "This cookie context is already in use");

	mbedtls_ssl_cookie_init(&cookie_ctx);
	inited = true;

	int ret = mbedtls_ssl_cookie_setup(ORBLIT_MBEDTLS_COMPAT_ARGS(&cookie_ctx));
	if (ret != 0) {
		clear();
		RETURN_VALUE_AFTER_ERROR_MSG(FAILED, "mbedtls_ssl_cookie_setup returned an error " + itos(ret));
	}
	return OK;
}

void CookieContextMbedTLS::clear() {
	if (!inited) {
		return;
	}
	mbedtls_ssl_cookie_free(&cookie_ctx);
	inited = false;
}

CookieContextMbedTLS::CookieContextMbedTLS() {
}

CookieContextMbedTLS::~CookieContextMbedTLS() {
	clear();
}

/// TLSContextMbedTLS

Error TLSContextMbedTLS::_setup(int in_endpoint_arg, int in_transport, int in_authmode) {
	RETURN_VALUE_IF_MSG(inited, ERR_ALREADY_IN_USE, "This SSL context is already active");

	mbedtls_ssl_init(&tls);
	mbedtls_ssl_config_init(&conf);
	mbedtls_pk_init(&pk);
	inited = true;

	int ret = mbedtls_ssl_config_defaults(&conf, in_endpoint_arg, in_transport, MBEDTLS_SSL_PRESET_DEFAULT);
	if (ret != 0) {
		clear();
		RETURN_VALUE_AFTER_ERROR_MSG(FAILED, "mbedtls_ssl_config_defaults returned an error" + itos(ret));
	}
	mbedtls_ssl_conf_authmode(&conf, in_authmode);
	ORBLIT_MBEDTLS_COMPAT_SSL_CONF;
	mbedtls_ssl_conf_dbg(&conf, my_debug, stdout);
	return OK;
}

Error TLSContextMbedTLS::init_server(int in_transport, Ref<TLSOptions> in_options, Ref<CookieContextMbedTLS> in_cookies) {
	RETURN_VALUE_IF(in_options.is_null() || !in_options->is_server(), ERR_INVALID_PARAMETER);

	// Check key and certificate(s)
	Ref<CryptoKeyMbedTLS> pkey = in_options->get_private_key();
	certs = in_options->get_own_certificate();
	RETURN_VALUE_IF(pkey.is_null() || certs.is_null(), ERR_INVALID_PARAMETER);

	Error err = _setup(MBEDTLS_SSL_IS_SERVER, in_transport, MBEDTLS_SSL_VERIFY_NONE); // TODO client auth.
	RETURN_VALUE_IF(err != OK, err);

	// Locking key and certificate(s)
	certs->lock();

	// Adding key and certificate
	int ret = mbedtls_pk_copy_from_psa(pkey->get_key_id(), &pk);
	if (ret != 0) {
		clear();
		RETURN_VALUE_AFTER_ERROR_MSG(ERR_INVALID_PARAMETER, "Failed to import key " + itos(ret));
	}
	ret = mbedtls_ssl_conf_own_cert(&conf, certs->get_context(), &pk);
	if (ret != 0) {
		clear();
		RETURN_VALUE_AFTER_ERROR_MSG(ERR_INVALID_PARAMETER, "Invalid cert/key combination " + itos(ret));
	}
	// Adding CA chain if available.
	if (certs->get_context()->next) {
		mbedtls_ssl_conf_ca_chain(&conf, certs->get_context()->next, nullptr);
	}
	// DTLS Cookies
	if (in_transport == MBEDTLS_SSL_TRANSPORT_DATAGRAM) {
		if (in_cookies.is_null() || !in_cookies->inited) {
			clear();
			RETURN_VALUE_AFTER_ERROR(ERR_BUG);
		}
		cookies = in_cookies;
		mbedtls_ssl_conf_dtls_cookies(&conf, mbedtls_ssl_cookie_write, mbedtls_ssl_cookie_check, &(cookies->cookie_ctx));
	}

#ifdef TOOLS_ENABLED
	if (EditorSettings::get_singleton()) {
		if (!EditorSettings::get_singleton()->get_setting("network/tls/enable_tls_v1.3").operator bool()) {
			mbedtls_ssl_conf_max_tls_version(&conf, MBEDTLS_SSL_VERSION_TLS1_2);
		}
	} else
#endif
	{
		if (!GET_PROJECT_SETTING("network/tls/enable_tls_v1.3").operator bool()) {
			mbedtls_ssl_conf_max_tls_version(&conf, MBEDTLS_SSL_VERSION_TLS1_2);
		}
	}

	mbedtls_ssl_setup(&tls, &conf);
	return OK;
}

Error TLSContextMbedTLS::init_client(int in_transport, const String &in_hostname, Ref<TLSOptions> in_options) {
	RETURN_VALUE_IF(in_options.is_null() || in_options->is_server(), ERR_INVALID_PARAMETER);

	int authmode = MBEDTLS_SSL_VERIFY_REQUIRED;
	bool unsafe = in_options->is_unsafe_client();
	if (unsafe && in_options->get_trusted_ca_chain().is_null()) {
		authmode = MBEDTLS_SSL_VERIFY_NONE;
	}

	Error err = _setup(MBEDTLS_SSL_IS_CLIENT, in_transport, authmode);
	RETURN_VALUE_IF(err != OK, err);

	if (unsafe) {
		// No hostname verification for unsafe clients.
		mbedtls_ssl_set_hostname(&tls, nullptr);
	} else {
		String cn = in_options->get_common_name_override();
		if (cn.is_empty()) {
			cn = in_hostname;
		}
		mbedtls_ssl_set_hostname(&tls, cn.utf8().get_data());
	}

	Ref<X509CertificateMbedTLS> cas;

	if (in_options->get_trusted_ca_chain().is_valid()) {
		// Locking CA certificates
		certs = in_options->get_trusted_ca_chain();
		certs->lock();
		cas = certs;
	} else if (authmode != MBEDTLS_SSL_VERIFY_NONE) {
		// Fall back to default certificates (no need to lock those).
		cas = CryptoMbedTLS::get_default_certificates();
		if (cas.is_null()) {
			clear();
			RETURN_VALUE_AFTER_ERROR_MSG(ERR_UNCONFIGURED, "SSL module failed to initialize!");
		}
	}

#ifdef TOOLS_ENABLED
	if (EditorSettings::get_singleton()) {
		if (!EditorSettings::get_singleton()->get_setting("network/tls/enable_tls_v1.3").operator bool()) {
			mbedtls_ssl_conf_max_tls_version(&conf, MBEDTLS_SSL_VERSION_TLS1_2);
		}
	} else
#endif
	{
		if (!GET_PROJECT_SETTING("network/tls/enable_tls_v1.3").operator bool()) {
			mbedtls_ssl_conf_max_tls_version(&conf, MBEDTLS_SSL_VERSION_TLS1_2);
		}
	}

	// Set valid CAs
	if (cas.is_valid()) {
		mbedtls_ssl_conf_ca_chain(&conf, cas->get_context(), nullptr);
	}
	mbedtls_ssl_setup(&tls, &conf);
	return OK;
}

void TLSContextMbedTLS::clear() {
	if (!inited) {
		return;
	}
	mbedtls_ssl_free(&tls);
	mbedtls_ssl_config_free(&conf);
	mbedtls_pk_free(&pk);
	// Unlock certificates
	if (certs.is_valid()) {
		certs->unlock();
	}
	certs = Ref<X509Certificate>();
	cookies = Ref<CookieContextMbedTLS>();
	inited = false;
}

mbedtls_ssl_context *TLSContextMbedTLS::get_context() {
	RETURN_VALUE_IF(!inited, nullptr);
	return &tls;
}

TLSContextMbedTLS::TLSContextMbedTLS() {
}

TLSContextMbedTLS::~TLSContextMbedTLS() {
	clear();
}
