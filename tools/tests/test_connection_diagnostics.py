#!/usr/bin/env python3
"""Check the Toolbox's readout against STATUS snapshots."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
with tempfile.TemporaryDirectory() as folder:
    binary = Path(folder) / "connection-diagnostics"
    subprocess.run(
        ["c++", "-std=c++17", "-Wall", "-Wextra", "-Werror",
         "-I", str(root / "ui/src"), "-x", "c++", "-", "-o", str(binary)],
        input=r'''
#include "connection_diagnostics.hpp"
#include <cassert>
using namespace ghostcontrol;

int main() {
    assert(!parse_connection_checks(R"({"ok":true,"slots":[]})").available);
    assert(!parse_connection_checks(R"({"ok":false,"connection_checks":{}})").available);
    auto empty = parse_connection_checks(R"({"ok":true,"connection_checks":{}})");
    assert(empty.available && empty.slots.empty());

    auto sample = parse_connection_checks(R"({"ok":true,"connection_checks":{
      "0":{"transport":"usb","generation":12,"decoded":true,"klog":"none","step":"klog_open","reason":"tcp_refused","code":61},
      "1":{"transport":"bluetooth","generation":13,"decoded":false,"klog":"tcp","step":"bound","reason":"","code":0},
      "2":{"transport":"usb","generation":14,"decoded":true,"klog":"tcp","step":"ready","reason":"","code":0,
           "bound_user":512,"first_failure":{"step":"klog_open","reason":"tcp_refused","code":61,"elapsed_ms":12}},
      "3":{"transport":"wifi","generation":15,"decoded":true,"step":"ready","reason":"","code":0}
    }})");
    assert(sample.available && sample.slots.size() == 3);
    assert(sample.slots[0].slot == 0 && sample.slots[0].generation == 12);
    assert(sample.slots[0].alert().find("klogsrv") != std::string::npos);
    assert(sample.slots[0].alert().find("61") != std::string::npos);
    assert(!sample.slots[1].decoded && sample.slots[1].alert().empty());
    assert(sample.slots[2].alert().find("USB") != std::string::npos);
    assert(sample.slots[2].milestones()[6].find("OK") != std::string::npos);
    assert(sample.slots[2].bound_user == "0x200");
    assert(sample.slots[2].milestones()[5].find("0x200") != std::string::npos);
    assert(sample.slots[2].milestones()[8].find("12 ms") != std::string::npos);
    assert(sample.slots[2].milestones()[9].find("61") != std::string::npos);
    assert(sample.slots[0].milestones()[6].find("Aguardando") != std::string::npos);
    ConnectionAlerts alerts;
    assert(!alerts.observe(sample).empty());
    assert(alerts.observe(sample).empty());
    assert(alerts.observe(empty).empty());
    assert(alerts.observe(sample).empty());
    sample.slots[0].reason.clear();
    sample.slots[0].step = "queued";
    assert(alerts.observe(sample).empty());
    sample.slots[0].reason = "tcp_refused";
    assert(alerts.observe(sample).empty());
    sample.slots[0].reason.clear();
    sample.slots[0].step = "ready";
    assert(alerts.observe(sample).find("funcionando") != std::string::npos);

    const auto startup = parse_connection_checks(R"({"ok":true,"boot":99,"connection_checks":{
      "startup_tcp":"failed","startup_tcp_errno":61
    }})");
    assert(startup.slots.empty());
    assert(alerts.observe(startup).find("61") != std::string::npos);
    assert(alerts.observe(startup).empty());

    auto silent = parse_connection_checks(R"({"ok":true,"connection_checks":{
      "0":{"transport":"bluetooth","generation":1,"decoded":true,"klog":"tcp","step":"add","reason":"tcp_silent","code":0}
    }})");
    assert(silent.slots[0].detail().find("sem dados") != std::string::npos);
}
''',
        text=True,
        check=True,
    )
    subprocess.run([str(binary)], check=True)
print("PASS: connection diagnostics STATUS, failure, partial progress and success")
