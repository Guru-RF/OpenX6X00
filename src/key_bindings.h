// SPDX-License-Identifier: LGPL-2.1-or-later
// Settings > Keys. Both editors and the input handlers use the same allowlist.
#pragma once

#include "gui_events.h"
#include "params/params.h"

#ifdef __cplusplus
extern "C" {
#endif

enum { KEY_DEFAULT = UINT8_MAX };   /* original key handler or button, distinct from None */
typedef enum { KEYS_SHORT, KEYS_MAIN, KEYS_LONG, KEYS_MIC } key_section_t;

typedef struct {
    const char *label;
    press_action_t action;
    const char *caption;            /* short enough for the button bar */
} key_action_t;

typedef struct {
    const char *name;               /* settings DB and configurator */
    const char *label;
    key_section_t section;
    keypad_key_t key;
    uint8_t initial;
    uint8_t *value;
    bool *dirty;
} key_binding_t;

extern const key_binding_t key_bindings[];
extern const size_t key_binding_count;

const key_action_t *key_actions(key_section_t section, size_t *count);
const key_action_t *key_override(keypad_key_t key);
const key_binding_t *key_by_name(const char *name);
bool key_assign(const key_binding_t *binding, int action);
void key_defaults(bool save);

#ifdef __cplusplus
}
#endif
