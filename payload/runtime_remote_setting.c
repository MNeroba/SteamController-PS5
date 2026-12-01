/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "runtime_remote_setting.h"

#include <errno.h>
#include <string.h>

int runtime_remote_setting_resolve(runtime_remote_lookup_fn lookup,
                                   void *context,
                                   runtime_remote_setting_fn *function) {
    if (!function) {
        errno = EINVAL;
        return -1;
    }
    *function = NULL;
    if (!lookup) {
        errno = ENOSYS;
        return -1;
    }
    void *address = NULL;
    if (lookup("scePadVirtualDeviceGetRemoteSetting", &address, context) != 0 ||
        !address || sizeof(address) != sizeof(*function)) {
        errno = ENOSYS;
        return -1;
    }
    memcpy(function, &address, sizeof(*function));
    return 0;
}

void runtime_remote_setting_stop(int *rumble_active,
                                 runtime_remote_rumble_fn set_rumble) {
    if (!rumble_active || !*rumble_active) return;
    if (set_rumble) set_rumble(0, 0);
    *rumble_active = 0;
}

void runtime_remote_setting_stop_if_inactive(
    int polling_allowed, int *rumble_active,
    runtime_remote_rumble_fn set_rumble) {
    if (!polling_allowed)
        runtime_remote_setting_stop(rumble_active, set_rumble);
}

runtime_remote_result_t runtime_remote_setting_poll(
    runtime_remote_setting_fn function, int32_t handle, int *rumble_active,
    runtime_remote_parse_fn parse, runtime_remote_rumble_fn set_rumble,
    int32_t *api_result) {
    if (!rumble_active) return RUNTIME_REMOTE_DATA_INVALID;
    if (api_result) *api_result = 0;
    if (!function) {
        runtime_remote_setting_stop(rumble_active, set_rumble);
        return RUNTIME_REMOTE_OPTIONAL_UNAVAILABLE;
    }
    uint8_t setting[256];
    memset(setting, 0, sizeof(setting));
    int32_t result = function(handle, setting);
    if (api_result) *api_result = result;
    if (result != 0) {
        runtime_remote_setting_stop(rumble_active, set_rumble);
        return RUNTIME_REMOTE_READ_FAILED;
    }
    uint16_t left = 0, right = 0;
    if (!parse || parse(setting, sizeof(setting), &left, &right) != 0) {
        runtime_remote_setting_stop(rumble_active, set_rumble);
        return RUNTIME_REMOTE_DATA_INVALID;
    }
    if (left || right) {
        if (set_rumble) set_rumble(left, right);
        *rumble_active = 1;
        return RUNTIME_REMOTE_OK;
    }
    runtime_remote_setting_stop(rumble_active, set_rumble);
    return RUNTIME_REMOTE_IDLE;
}
