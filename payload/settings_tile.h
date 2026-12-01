/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef SETTINGS_TILE_H
#define SETTINGS_TILE_H
#include <stddef.h>
#define SETTINGS_TILE_ID "SCPS50001"
#define SETTINGS_TILE_CONFIRM "INSTALL " SETTINGS_TILE_ID
#define SETTINGS_TILE_CONFIRM_GLOBAL SETTINGS_TILE_CONFIRM " ALLOW GLOBAL"
#define SETTINGS_TILE_FILES_FAILED (-1)
#define SETTINGS_TILE_REGISTER_FAILED (-2)
typedef struct {
    const char *stage; /* Fixed internal label, never a path or user value. */
    int error;         /* errno for file steps, platform result otherwise. */
} settings_tile_status_t;
#ifdef SETTINGS_TILE_TEST
int settings_tile_test_fault(const char *stage);
#endif
int settings_tile_install_report(int app_fd, const unsigned char *icon,
                                 size_t icon_size, const unsigned char *param,
                                 size_t param_size,
                                 int (*register_title)(void *), void *context,
                                 settings_tile_status_t *status);
/* app_fd is an already validated /user/app directory (temp directory on host).
 * Never overwrites existing bytes. Failed registration retains owned assets,
 * because the platform may already have partially registered the title. */
int settings_tile_install(int app_fd, const unsigned char *icon, size_t icon_size,
                          const unsigned char *param, size_t param_size,
                          int (*register_title)(void *), void *context);
/* 1 only when a previous registration succeeded (marker) and the embedded
 * assets still match byte-for-byte. Used to skip automatic re-registration
 * without confusing staged files for a registered tile. */
int settings_tile_installed(int app_fd, const unsigned char *icon, size_t icon_size,
                            const unsigned char *param, size_t param_size);
typedef enum {
    SETTINGS_TILE_EXACT_ONLY,
    SETTINGS_TILE_ALLOW_GLOBAL
} settings_tile_scope_t;
#define SETTINGS_TILE_NEEDS_GLOBAL 1
/* Global fallback is reserved for the separately confirmed loopback POST.
 * Exact-only callers get SETTINGS_TILE_NEEDS_GLOBAL when TitleDir is absent. */
int settings_tile_create(settings_tile_scope_t scope, char *message, size_t capacity);
/* Native adapter: 1 = registered and current, 0 = absent/stale,
 * -1 = state cannot be determined; never install on -1. */
int settings_tile_is_registered(void);
#endif
