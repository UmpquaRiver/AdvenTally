/* Mutex type for MBEDTLS_THREADING_ALT (Windows). The functions are
 * installed with mbedtls_threading_set_alt() before WebRTC starts. */
#pragma once
typedef struct mbedtls_threading_mutex_t {
    void *handle;
} mbedtls_threading_mutex_t;
