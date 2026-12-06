/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "update_screen.hpp"

#include "json_reply.hpp"

#include <algorithm>

namespace ghostcontrol {
namespace {

using ChannelState = UpdateChannel::State;

bool version_token(std::string_view value) {
    return !value.empty() && value.size() < 64 &&
        value.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-+") ==
            std::string_view::npos;
}

std::string channel_reading(const UpdateChannel &channel, const UpdateCheck &check) {
    switch (channel.state) {
    case ChannelState::available:
        return channel.tag + (check.newest_is_tied ? " · Tied for newest" :
            check.recommendation == channel.source ? " · Newest update" : " · Update available");
    case ChannelState::current:
        return channel.tag + " · No newer version";
    case ChannelState::empty:
        return "No eligible release found";
    case ChannelState::failed:
        return channel.detail.empty() ? "GitHub check failed" : channel.detail;
    case ChannelState::unchecked:
        return "Waiting for check";
    }
    return {};
}

} // namespace

std::string UpdateChannel::selection() const {
    return state == State::available ? std::string(source) + "/" + tag : std::string{};
}

bool UpdateCheck::has_failures() const {
    return std::any_of(channels.begin(), channels.end(), [](const UpdateChannel &channel) {
        return channel.state == ChannelState::failed;
    });
}

UpdateCheck parse_update_check(std::string_view json) {
    const JsonReply reply(json);
    const JsonReply channels(reply.raw("channels"));
    UpdateCheck result;
    result.installed = reply.string_field("installed");
    result.recommendation = reply.string_field("recommendation");
    if (!reply.success() || !channels.valid || !version_token(result.installed))
        return {};
    result.newest_is_tied = reply.is_true("newest_is_tied");
    unsigned available = 0;
    bool recommendation_found = false;
    for (auto &channel : result.channels) {
        const JsonReply source(channels.raw(channel.source));
        const auto state = source.string_field("state");
        const auto eligible = source.raw("available");
        channel.tag = source.string_field("tag");
        channel.detail = source.string_field("detail");
        if (!source.valid || (eligible != "true" && eligible != "false"))
            return {};
        if (state == "ok" && version_token(channel.tag)) {
            channel.state = eligible == "true" ? ChannelState::available : ChannelState::current;
            if (channel.state == ChannelState::available) {
                ++available;
                recommendation_found |= result.recommendation == channel.source;
            }
        } else if (channel.tag.empty() && eligible == "false" && state == "empty") {
            channel.state = ChannelState::empty;
        } else if (channel.tag.empty() && eligible == "false" && state == "error") {
            channel.state = ChannelState::failed;
        } else {
            return {};
        }
    }
    result.valid = available ? recommendation_found : result.recommendation.empty();
    if (!result.valid || (result.newest_is_tied && available != result.channels.size())) return {};
    return result;
}

bool update_stage_matches(std::string_view json, std::string_view selection) {
    const JsonReply reply(json);
    const auto tag = reply.string_field("tag");
    const auto source = reply.string_field("source");
    return reply.success() && reply.is_true("staged") && version_token(tag) &&
        (source == "sdlemos" || source == "stonedmodder") && source + "/" + tag == selection;
}

bool UpdateScreen::supports(const ServiceSnapshot::View &view) {
    return view.link == ServiceSnapshot::Link::up &&
        json_raw_value(json_raw_value(view.status_json, "capabilities"), "update_sources") == "true";
}

bool UpdateScreen::handles(std::string_view command) {
    return command == "UPDATE_CHECK" || command == "UPDATE_DOWNLOAD" ||
           command == "UPDATE_INSTALL" || command == "UPDATE_ROLLBACK";
}

void UpdateScreen::invalidate() {
    check_ = {};
    staged_.clear();
    feedback_.clear();
    status_detail_.clear();
    failed_ = false;
    completed_ = false;
    request_invalidated_ = pending();
}

void UpdateScreen::observe(const ServiceSnapshot::View &view) {
    const auto instance = supports(view) ? std::string(json_raw_value(view.status_json, "boot"))
                                         : std::string{};
    const auto prereleases = std::string(json_raw_value(view.runtime_json, "include_prereleases"));
    const bool service_changed = !instance_.empty() && instance_ != instance;
    const bool policy_changed = !prereleases_.empty() && !prereleases.empty() &&
        prereleases_ != prereleases;
    if (service_changed || policy_changed) invalidate();
    instance_ = instance;
    if (!prereleases.empty() || instance.empty()) prereleases_ = prereleases;
}

bool UpdateScreen::request(const Row &row, std::string_view selection, ServiceSnapshot &service) {
    if (pending()) return false;
    const auto view = service.read();
    observe(view);
    if (!supports(view) || !service.last_reply("STATUS").valid) {
        feedback_ = "Start the Ghosttooth API bundled with this Toolbox.";
        return false;
    }

    const std::string_view command = row.command ? row.command : "";
    std::string argument;
    if (command == "UPDATE_CHECK") {
        operation_ = Operation::check;
    } else if (command == "UPDATE_DOWNLOAD") {
        const auto selected = std::find_if(check_.channels.begin(), check_.channels.end(),
            [selection](const UpdateChannel &channel) { return channel.selection() == selection; });
        if (!check_.valid || selection.empty() || selected == check_.channels.end()) {
            feedback_ = "Check both repositories and choose a newer version first.";
            return false;
        }
        operation_ = Operation::download;
        argument = selection;
    } else if (command == "UPDATE_INSTALL") {
        if (staged_.empty()) {
            feedback_ = "Download a verified update before installing.";
            return false;
        }
        operation_ = Operation::install;
        argument = staged_;
    } else if (command == "UPDATE_ROLLBACK") {
        operation_ = Operation::rollback;
    } else {
        return false;
    }

    request_ = service.queue_fetch_request(row.command, argument.empty() ? nullptr : argument.c_str(),
                                          row.command_timeout_ms);
    if (!pending()) {
        feedback_ = "Could not send the update request. Try again.";
        return false;
    }
    request_invalidated_ = false;
    selection_ = std::move(argument);
    failed_ = false;
    completed_ = false;
    if (operation_ == Operation::check) check_ = {};
    if (operation_ != Operation::install) staged_.clear();
    switch (operation_) {
    case Operation::check: feedback_ = "Checking both GitHub repositories…"; break;
    case Operation::download: feedback_ = "Downloading and verifying " + selection_ + "…"; break;
    case Operation::install: feedback_ = "Preparing to install " + selection_ + "…"; break;
    case Operation::rollback: feedback_ = "Restoring the previous staged ZIP…"; break;
    }
    status_detail_ = feedback_;
    return true;
}

bool UpdateScreen::complete(ServiceSnapshot &service) {
    if (!pending()) return false;
    const auto result = service.fetch_request(request_);
    if (result.state == ServiceSnapshot::ResultState::queued) return false;
    request_ = 0;
    completed_ = true;
    if (request_invalidated_) {
        failed_ = true;
        feedback_ = "The service or update settings changed. Check for updates again.";
        status_detail_ = feedback_;
        request_invalidated_ = false;
        return true;
    }
    const bool received = result.valid && result.state == ServiceSnapshot::ResultState::acknowledged;
    if (!received) {
        failed_ = true;
        if (operation_ == Operation::install) staged_.clear();
        feedback_ = !result.detail.empty() ? result.detail :
            !result.reached ? "Ghosttooth API did not return the update result." :
                              "Ghosttooth API rejected the update request.";
        status_detail_ = feedback_;
        return true;
    }
    switch (operation_) {
    case Operation::check:
        check_ = parse_update_check(result.body);
        failed_ = !check_.valid;
        feedback_ = failed_ ? "The service returned an invalid update check." : "GitHub check complete.";
        break;
    case Operation::download:
        failed_ = !update_stage_matches(result.body, selection_);
        if (!failed_) staged_ = selection_;
        feedback_ = failed_ ? "Could not confirm the downloaded source and tag." :
                              "Verified download from " + staged_ + ". Select Install update to continue.";
        break;
    case Operation::install:
        failed_ = !update_stage_matches(result.body, selection_) ||
            !JsonReply(result.body).is_true("apply_pending");
        staged_.clear();
        feedback_ = failed_ ? "Could not confirm installation for the selected package." :
                              "Installation staged for " + selection_ + ". Close the Toolbox to apply it.";
        break;
    case Operation::rollback:
        failed_ = !JsonReply(result.body).is_true("rolled_back");
        feedback_ = failed_ ? "Could not confirm that the previous ZIP was restored." :
            "Previous staged ZIP restored. Check and download before installing an update.";
        break;
    }
    status_detail_ = feedback_;
    return true;
}

void UpdateScreen::decorate(TaskPage &page, const ServiceSnapshot::View &view) const {
    if (!supports(view)) return;
    page.facts.insert(page.facts.begin(), {
        {"sdlemos", channel_reading(check_.channels[0], check_)},
        {"StonedModder (original)", channel_reading(check_.channels[1], check_)}
    });
    if (check_.valid) page.items.push_back({"Installed version", check_.installed});
    if (pending() || failed_ || (completed_ && operation_ != Operation::check)) {
        page.detail = status_detail_;
        page.status = pending() ? "Update in progress" : failed_ ? "Update request failed" :
            !staged_.empty() ? "Download verified" :
            operation_ == Operation::install ? "Installation prepared" : "Update package restored";
        page.tone = pending() ? TaskTone::busy : failed_ ? TaskTone::warning : TaskTone::good;
        return;
    }
    if (!check_.valid) return;
    const bool partial = check_.has_failures();
    const bool newer = !check_.recommendation.empty();
    page.status = newer ? "Update available" : partial ? "Update check incomplete" : "No newer update found";
    page.tone = partial ? TaskTone::warning : newer ? TaskTone::good : TaskTone::quiet;
    page.detail = (partial ? std::string("At least one repository could not be checked. ") : std::string{}) +
        (newer ? "Select Download update to choose the repository." :
         partial ? "See each repository’s result and try checking again." :
                   "Checked both repositories with the current prerelease setting.");
}

TaskPage updates_task(const Section &catalog, const ServiceSnapshot::View &view,
                      const TaskRead &read) {
    TaskPage page;
    page.scene = TaskScene::updates;
    page.eyebrow = "Updates";
    page.title = "App updates";
    page.lead = "Compare releases from sdlemos and StonedModder. Choose the source before downloading.";
    const auto prereleases = task_read(catalog, read, LiveSource::runtime_include_prereleases);
    page.facts.push_back({"Include prereleases",
        prereleases.empty() || prereleases == "-" ? "Not reported" : prereleases});

    task_button(page, catalog, "Check for updates", "Check for updates");
    task_button(page, catalog, "Download verified update", "Download update");
    task_button(page, catalog, "Install update now", "Install update");
    task_button(page, catalog, "Include prereleases", "Include prereleases");
    if (view.link != ServiceSnapshot::Link::up) {
        const bool connecting = view.link == ServiceSnapshot::Link::connecting;
        page.status = connecting ? "Waiting for Ghosttooth API" : "Ghosttooth API unavailable";
        page.tone = connecting ? TaskTone::busy : TaskTone::warning;
        page.detail = "Start Ghosttooth API from its workspace to use app updates.";
        if (!view.detail.empty()) page.items.push_back({"Connection detail", view.detail});
    } else if (!UpdateScreen::supports(view)) {
        page.status = "Ghosttooth API update required";
        page.tone = TaskTone::warning;
        page.detail = "Restart Ghosttooth API with the companion bundled with this Toolbox to check both repositories.";
    } else {
        page.status = "Ready to check for updates";
        page.detail = "Check both repositories, select a verified ZIP, then install. "
                      "The title swap runs after you close the Toolbox.";
    }
    return page;
}

} // namespace ghostcontrol
