/* SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Bluetooth pairing, radio state, and saved controller actions.
 */
#include "screens.hpp"

namespace ghostcontrol
{

Section build_screen_bluetooth()
{
    return {"Bluetooth", "Hold Create and PS until the light bar blinks. Stay near the console.",
            {
                {.label="Pair", .value="", .note="",
                 .state=RowState::action, .command="BLUETOOTH_PAIR"},
                {.label="Status", .value="-", .note="",
                 .state=RowState::live,
                 .live=LiveSource::bluetooth_state, .read_only=true},
                {.label="Forget", .value="", .note="",
                 .state=RowState::action,
                 .overlay=OverlayKind::picker, .overlay_command="BLUETOOTH_FORGET",
                 .overlay_arguments={"{address}"}, .picker_source=PickerSource::bluetooth_paired},
                {.label="Disconnect", .value="", .note="Keep the pairing and preferences.",
                 .state=RowState::action,
                 .overlay=OverlayKind::picker, .overlay_command="BLUETOOTH_DISCONNECT",
                 .overlay_arguments={"{address}"}, .picker_source=PickerSource::bluetooth_paired},
                {.label="Rename", .value="", .note="Clear the text to remove the nickname.",
                 .state=RowState::action,
                 .overlay=OverlayKind::picker, .overlay_command="BLUETOOTH_RENAME",
                 .overlay_arguments={"{parent}|{text}"}, .picker_source=PickerSource::bluetooth_paired,
                 .overlay_next=OverlayKind::text, .overlay_max_length=47, .overlay_hex=true},
                {.label="Preferred user", .value="", .note="Used when the controller reconnects.",
                 .state=RowState::action,
                 .overlay=OverlayKind::picker, .overlay_command="BLUETOOTH_PREFERRED_USER",
                 .overlay_arguments={"{parent}|{address}"}, .picker_source=PickerSource::bluetooth_paired,
                 .overlay_next=OverlayKind::picker, .overlay_next_command="BLUETOOTH_USERS"},
                {.label="Preferred profile", .value="", .note="Used when the controller reconnects.",
                 .state=RowState::action,
                 .overlay=OverlayKind::picker, .overlay_command="BLUETOOTH_PREFERRED_PROFILE",
                 .overlay_arguments={"{parent}|{address}"}, .picker_source=PickerSource::bluetooth_paired,
                 .overlay_next=OverlayKind::picker, .overlay_next_command="PROFILES"},
                {.label="Try again", .value="", .note="",
                 .state=RowState::action, .command="BLUETOOTH_RETRY"},
                {.label="Turn off", .value="", .note="",
                 .state=RowState::action, .command="BLUETOOTH_STOP"},
                {.label="Paired", .value="-", .note="",
                 .state=RowState::live, .live=LiveSource::paired_count, .read_only=true},
                {.label="Connected to Ghostcontrol", .value="-", .note="",
                 .state=RowState::live, .live=LiveSource::connected_count, .read_only=true},
            }};
}

} // namespace ghostcontrol
