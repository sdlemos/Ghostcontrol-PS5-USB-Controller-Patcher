/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "screens.hpp"

namespace ghostcontrol {
Section build_screen_updates() {
    return {"Updates", "Check, download and install app updates", {
        {.label="Include prereleases", .value="-",
         .note="When on, both repositories’ GitHub prereleases are considered.",
         .state=RowState::live, .live=LiveSource::runtime_include_prereleases,
         .command="RUNTIME_SET",
         .command_argument=LiveSource::rt_toggle_include_prereleases},
        {.label="Check for updates", .value="",
         .note="Check releases from sdlemos and the original StonedModder repository.",
         .state=RowState::action,
         .detail={"Reports the newest verified ZIP from each repository.",
                  "Each check respects the Include prereleases setting.",
                  "An available update must be newer than the installed version."},
         .command="UPDATE_CHECK",
         .command_timeout_ms=100000},
        {.label="Download verified update", .value="",
         .note="Choose a repository and download its verified app ZIP.",
         .state=RowState::action,
         .detail={"Run Check for updates, then choose a source and version.",
                  "SHA-256 and the ZIP signature are verified before the download is staged.",
                  "The staged ZIP is saved at /data/ghostcontrol/updates/Ghostcontrol-Toolbox-app.zip."},
         .command="UPDATE_DOWNLOAD",
         .command_timeout_ms=300000},
        {.label="Install update now", .value="",
         .note="Prepare the selected package and close the Toolbox to install.",
         .state=RowState::action,
         .detail={"Install verifies the staged ZIP and checks its title ID and version.",
                  "Close the Toolbox once it reports that installation is prepared."},
         .command="UPDATE_INSTALL",
         .command_timeout_ms=300000},
        {.label="Roll back staged download", .value="",
         .note="Restore the previous staged ZIP if one was kept.",
         .state=RowState::action,
         .detail={"Restores the previous staged ZIP under /data/ghostcontrol/updates/.",
                  "Check for updates and select a fresh download to prepare another installation."},
         .command="UPDATE_ROLLBACK",
         .command_timeout_ms=30000},
    }};
}
} // namespace ghostcontrol
