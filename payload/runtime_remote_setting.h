/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef RUNTIME_REMOTE_SETTING_H
#define RUNTIME_REMOTE_SETTING_H

#include <stddef.h>
#include <stdint.h>

typedef int32_t (*runtime_remote_setting_fn)(int32_t handle, void *setting);
typedef int (*runtime_remote_lookup_fn)(const char *name, void **address,
                                        void *context);
typedef int (*runtime_remote_parse_fn)(const uint8_t *setting, size_t length,
                                      uint16_t *left, uint16_t *right);
typedef void (*runtime_remote_rumble_fn)(uint16_t left, uint16_t right);

typedef enum {
    RUNTIME_REMOTE_OK,
    RUNTIME_REMOTE_IDLE,
    RUNTIME_REMOTE_OPTIONAL_UNAVAILABLE,
    RUNTIME_REMOTE_READ_FAILED,
    RUNTIME_REMOTE_DATA_INVALID
} runtime_remote_result_t;

int runtime_remote_setting_resolve(runtime_remote_lookup_fn lookup,
                                   void *context,
                                   runtime_remote_setting_fn *function);
runtime_remote_result_t runtime_remote_setting_poll(
    runtime_remote_setting_fn function, int32_t handle, int *rumble_active,
    runtime_remote_parse_fn parse, runtime_remote_rumble_fn set_rumble,
    int32_t *api_result);
void runtime_remote_setting_stop(int *rumble_active,
                                 runtime_remote_rumble_fn set_rumble);
void runtime_remote_setting_stop_if_inactive(
    int polling_allowed, int *rumble_active,
    runtime_remote_rumble_fn set_rumble);

#endif
