#!/usr/bin/env python3
"""Exercise the Toolbox's dual-source replies and source-pinned download receipts."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
src = root / "ui/src"
with tempfile.TemporaryDirectory() as folder:
    binary = Path(folder) / "updates-ui"
    subprocess.run(
        ["c++", "-std=c++20", "-Wall", "-Wextra", "-Werror", "-ffunction-sections",
         "-fdata-sections", "-I", str(src), "-x", "c++", "-",
         str(src / "task_pages_updates.cpp"), "-Wl,--gc-sections", "-o", str(binary)],
        input=r'''
#include "update_screen.hpp"
#include <cassert>
#include <string>
using namespace ghostcontrol;

namespace {
ServiceSnapshot::View service_view;
ServiceSnapshot::Fetch fetch;
std::string requested_command;
std::string requested_argument;
unsigned long long request_id = 0;

void reply(std::string_view body) {
    fetch = {std::string(body), true, request_id, true, ServiceSnapshot::ResultState::acknowledged, {}};
}
}

namespace ghostcontrol {
ServiceSnapshot::~ServiceSnapshot() = default;
ServiceSnapshot::View ServiceSnapshot::read() const { return service_view; }
ServiceSnapshot::Fetch ServiceSnapshot::last_reply(std::string_view command) const {
    assert(command == "STATUS");
    return {service_view.status_json, true, 1, true, ResultState::acknowledged, {}};
}
ServiceSnapshot::Fetch ServiceSnapshot::fetch_request(unsigned long long id) const {
    assert(id == request_id);
    return fetch;
}
unsigned long long ServiceSnapshot::queue_fetch_request(const char *cmd, const char *arg, unsigned timeout) {
    assert(timeout >= 40000);
    requested_command = cmd;
    requested_argument = arg ? arg : "";
    fetch = {{}, false, 0, false, ResultState::queued, {}};
    return ++request_id;
}
}

int main() {
    const std::string both = R"({"ok":true,"installed":"2.2.7","recommendation":"sdlemos","channels":{
        "sdlemos":{"state":"ok","tag":"v2.2.9","available":true,"size":123},
        "stonedmodder":{"state":"ok","tag":"v2.2.8","available":true,"size":123}
    }})";
    const auto found = parse_update_check(both);
    assert(found.valid);
    assert(found.installed == "2.2.7");
    assert(found.recommendation == "sdlemos");
    assert(found.channels[0].selection() == "sdlemos/v2.2.9");
    assert(found.channels[1].selection() == "stonedmodder/v2.2.8");
    assert(!found.has_failures());
    auto tied = both;
    tied.insert(tied.find("\"channels\""), "\"newest_is_tied\":true,");
    tied.replace(tied.find("v2.2.9"), 6, "v2.2.8");
    assert(parse_update_check(tied).newest_is_tied);

    const auto partial = parse_update_check(R"({"ok":true,"installed":"2.2.8","recommendation":"","channels":{
        "sdlemos":{"state":"error","tag":"","available":false,"detail":"HTTP 403","size":0},
        "stonedmodder":{"state":"ok","tag":"v2.2.5-beta","available":false,"size":123}
    }})");
    assert(partial.valid && partial.has_failures());
    assert(partial.channels[0].detail == "HTTP 403");
    assert(partial.channels[0].selection().empty());
    assert(partial.channels[1].selection().empty());
    assert(partial.channels[1].tag == "v2.2.5-beta");

    auto changed = both;
    changed.replace(changed.find("v2.2.8"), 6, "x/v2.2");
    assert(!parse_update_check(changed).valid);
    assert(!parse_update_check(R"({"ok":true,"available":true,"tag":"v2.2.8"})").valid);
    assert(!parse_update_check(R"({"ok":true,"installed":"2.2.8","recommendation":"sdlemos","channels":{
        "sdlemos":{"state":"ok","tag":"v2.2.8","available":false},
        "stonedmodder":{"state":"empty","tag":"","available":false}
    }})").valid);

    const auto receipt = R"({"ok":true,"staged":true,"source":"stonedmodder","tag":"v2.2.8"})";
    assert(update_stage_matches(receipt, "stonedmodder/v2.2.8"));
    assert(!update_stage_matches(receipt, "sdlemos/v2.2.8"));
    assert(!update_stage_matches(receipt, "stonedmodder/v2.2.9"));
    assert(!update_stage_matches(R"({"ok":true,"staged":false,"source":"stonedmodder","tag":"v2.2.8"})",
                                 "stonedmodder/v2.2.8"));

    ServiceSnapshot service;
    UpdateScreen screen;
    service_view.link = ServiceSnapshot::Link::up;
    service_view.status_json = R"({"ok":true,"boot":4,"capabilities":{"update_sources":true}})";
    service_view.runtime_json = R"({"ok":true,"include_prereleases":false})";
    Row check{}, download{}, install{}, rollback{};
    check.command = "UPDATE_CHECK";
    download.command = "UPDATE_DOWNLOAD";
    install.command = "UPDATE_INSTALL";
    rollback.command = "UPDATE_ROLLBACK";
    check.command_timeout_ms = download.command_timeout_ms = install.command_timeout_ms =
        rollback.command_timeout_ms = 100000;

    assert(!screen.request(download, "", service));
    assert(!screen.request(install, "", service));
    assert(request_id == 0);
    assert(screen.request(check, "", service));
    assert(requested_command == "UPDATE_CHECK" && requested_argument.empty());
    assert(!screen.request(download, "stonedmodder/v2.2.8", service)); // no answer yet
    reply(both);
    assert(screen.complete(service));
    assert(!screen.request(download, "", service)); // home/Cancel opens no network request
    assert(!screen.request(download, "stonedmodder/v2.2.9", service)); // other repo's tag
    assert(screen.request(download, "stonedmodder/v2.2.8", service)); // chosen over recommendation
    assert(requested_command == "UPDATE_DOWNLOAD" && requested_argument == "stonedmodder/v2.2.8");
    reply(R"({"ok":true,"staged":true,"source":"sdlemos","tag":"v2.2.8"})");
    assert(screen.complete(service) && screen.staged().empty());
    assert(!screen.request(install, "", service));
    assert(screen.request(download, "stonedmodder/v2.2.8", service));
    reply(receipt);
    assert(screen.complete(service) && screen.staged() == "stonedmodder/v2.2.8");
    assert(screen.request(install, "", service));
    assert(requested_command == "UPDATE_INSTALL" && requested_argument == "stonedmodder/v2.2.8");
    reply(R"({"ok":true,"staged":true,"apply_pending":true,"source":"stonedmodder","tag":"v2.2.8"})");
    assert(screen.complete(service) && screen.staged().empty());
    assert(screen.feedback().find("Close the Toolbox") != std::string::npos);

    assert(screen.request(download, "sdlemos/v2.2.9", service));
    reply(R"({"ok":true,"staged":true,"source":"sdlemos","tag":"v2.2.9"})");
    assert(screen.complete(service) && !screen.staged().empty());
    assert(screen.request(rollback, "", service));
    reply(R"({"ok":true,"rolled_back":true})");
    assert(screen.complete(service) && screen.staged().empty());
    assert(!screen.request(install, "", service));

    assert(screen.request(check, "", service));
    service_view.runtime_json = R"({"ok":true,"include_prereleases":true})";
    screen.observe(service_view);
    reply(both);
    assert(screen.complete(service) && !screen.check().valid);
    assert(!screen.request(download, "sdlemos/v2.2.9", service));
}
''',
        text=True,
        check=True,
    )
    subprocess.run([str(binary)], check=True)
print("PASS: both update sources, partial GitHub failure, ineligible versions and pinned receipts")
