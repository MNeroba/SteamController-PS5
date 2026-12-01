#include "../payload/runtime_remote_setting.h"

#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>

static int read_result;
static uint8_t sample_left, sample_right;
static int parse_result;
static int read_calls, rumble_calls;
static int32_t last_handle;
static uint16_t last_left, last_right;

static int32_t fake_read(int32_t handle, void *setting) {
    read_calls++;
    last_handle = handle;
    if (read_result) return read_result;
    uint8_t *bytes = setting;
    bytes[3] = sample_left;
    bytes[4] = sample_right;
    return 0;
}

static int fake_parse(const uint8_t *setting, size_t length,
                      uint16_t *left, uint16_t *right) {
    if (parse_result || length < 5) return -1;
    *left = (uint16_t)setting[3] << 8;
    *right = (uint16_t)setting[4] << 8;
    return 0;
}

static void fake_rumble(uint16_t left, uint16_t right) {
    rumble_calls++;
    last_left = left;
    last_right = right;
}

static int fake_lookup(const char *name, void **address, void *context) {
    (void)context;
    assert(strcmp(name, "scePadVirtualDeviceGetRemoteSetting") == 0);
    runtime_remote_setting_fn fn = fake_read;
    assert(sizeof(fn) == sizeof(*address));
    memcpy(address, &fn, sizeof(*address));
    return 0;
}

static int missing_lookup(const char *name, void **address, void *context) {
    (void)context;
    assert(strcmp(name, "scePadVirtualDeviceGetRemoteSetting") == 0);
    *address = NULL;
    return -1;
}

int main(void) {
    runtime_remote_setting_fn function = NULL;
    assert(runtime_remote_setting_resolve(fake_lookup, NULL, &function) == 0);
    assert(function == fake_read);

    int active = 0;
    int32_t result_code = 0;
    sample_left = 7; sample_right = 3;
    assert(runtime_remote_setting_poll(function, 41, &active, fake_parse,
                                       fake_rumble, &result_code) ==
           RUNTIME_REMOTE_OK);
    assert(active && last_handle == 41 && read_calls == 1);
    assert(last_left == 0x0700 && last_right == 0x0300);
    assert(result_code == 0 && rumble_calls == 1);

    /* A transient/unsupported read immediately queues the stop. */
    read_result = -77;
    assert(runtime_remote_setting_poll(function, 41, &active, fake_parse,
                                       fake_rumble, &result_code) ==
           RUNTIME_REMOTE_READ_FAILED);
    assert(!active && result_code == -77);
    assert(rumble_calls == 2 && last_left == 0 && last_right == 0);

    /* A malformed response after active rumble also stops output. */
    read_result = 0; sample_left = 8; sample_right = 0;
    assert(runtime_remote_setting_poll(function, 41, &active, fake_parse,
                                       fake_rumble, &result_code) ==
           RUNTIME_REMOTE_OK);
    assert(active);
    parse_result = 1;
    assert(runtime_remote_setting_poll(function, 41, &active, fake_parse,
                                       fake_rumble, &result_code) ==
           RUNTIME_REMOTE_DATA_INVALID);
    assert(!active && rumble_calls == 4 && last_left == 0 && last_right == 0);
    parse_result = 0;

    /* An unavailable optional API cannot fail resolution of the controller
     * runtime and cannot leave rumble active. */
    function = fake_read;
    active = 1;
    assert(runtime_remote_setting_resolve(missing_lookup, NULL, &function) == -1);
    assert(function == NULL && errno == ENOSYS);
    assert(runtime_remote_setting_poll(function, 41, &active, fake_parse,
                                       fake_rumble, &result_code) ==
           RUNTIME_REMOTE_OPTIONAL_UNAVAILABLE);
    assert(!active && rumble_calls == 5 && last_left == 0 && last_right == 0);

    /* A lost/asleep controller, pause or parked session must stop a motor
     * request even though the poller is no longer called. */
    active = 1;
    runtime_remote_setting_stop_if_inactive(0, &active, fake_rumble);
    assert(!active && rumble_calls == 6 && last_left == 0 && last_right == 0);
    active = 1;
    runtime_remote_setting_stop_if_inactive(1, &active, fake_rumble);
    assert(active && rumble_calls == 6);
    /* Controller teardown uses the same ownership state transition. */
    runtime_remote_setting_stop(&active, fake_rumble);
    assert(!active && rumble_calls == 7 && last_left == 0 && last_right == 0);
    runtime_remote_setting_stop(&active, fake_rumble);
    assert(rumble_calls == 7);

    puts("optional RemoteSetting resolution and rumble fail-safe checks passed (24 assertions)");
    return 0;
}
