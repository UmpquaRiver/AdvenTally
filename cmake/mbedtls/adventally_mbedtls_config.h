/* Mbed TLS options for libdatachannel (WebRTC DTLS-SRTP), applied on top of
 * the default mbedtls_config.h (cmake/AudioDeps.cmake). */
#define MBEDTLS_SSL_DTLS_SRTP
#define MBEDTLS_THREADING_C
#if defined(_WIN32)
/* No pthreads: the app installs std::mutex-based functions at startup
 * (src/core/talk/rtcpeers.cpp). */
#define MBEDTLS_THREADING_ALT
#else
#define MBEDTLS_THREADING_PTHREAD
#endif
