/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  What src/radio_controls.cpp calls for its other knobs (tools/iambic_default), none of which the test turns: the
 *  names for the link, so no headers here. A link error names the next one.
 */

#include <stdlib.h>

#define NOT_TURNED(fn)  void fn(void) { abort(); }

NOT_TURNED(backlight_normal_text)
NOT_TURNED(backlight_set_normal)
NOT_TURNED(cluster_column_move)
NOT_TURNED(cluster_filter)
NOT_TURNED(cluster_filter_save)
NOT_TURNED(msg_update_text_fmt)
NOT_TURNED(params_comp_str_get)
NOT_TURNED(params_key_mode_str_get)
NOT_TURNED(radio_change_vol)
NOT_TURNED(rtty_change_center)
NOT_TURNED(rtty_change_rate)
NOT_TURNED(rtty_change_reverse)
NOT_TURNED(rtty_change_shift)
NOT_TURNED(screen_bright_turn)
