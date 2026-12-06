/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#include "task_screen.hpp"

#include <array>
#include <string>
#include <string_view>

namespace ghostcontrol {

struct UpdateChannel {
    enum class State { unchecked, available, current, empty, failed };
    const char *source;
    const char *label;
    State state = State::unchecked;
    std::string tag;
    std::string detail;

    UpdateChannel(const char *id, const char *title) : source(id), label(title) {}
    std::string selection() const;
};

struct UpdateCheck {
    std::array<UpdateChannel, 2> channels{{{"sdlemos", "sdlemos"}, {"stonedmodder", "StonedModder"}}};
    std::string installed;
    std::string recommendation;
    bool valid = false;
    bool newest_is_tied = false;

    bool has_failures() const;
};

UpdateCheck parse_update_check(std::string_view json);
bool update_stage_matches(std::string_view json, std::string_view selection);

class UpdateScreen {
public:
    static bool supports(const ServiceSnapshot::View &view);
    static bool handles(std::string_view command);

    bool request(const Row &row, std::string_view selection, ServiceSnapshot &service);
    void observe(const ServiceSnapshot::View &view);
    bool complete(ServiceSnapshot &service);
    void invalidate();
    void decorate(TaskPage &page, const ServiceSnapshot::View &view) const;

    const UpdateCheck &check() const { return check_; }
    const std::string &staged() const { return staged_; }
    const std::string &feedback() const { return feedback_; }
    bool pending() const { return request_ != 0; }

private:
    enum class Operation { check, download, install, rollback };
    UpdateCheck check_;
    std::string staged_;
    std::string feedback_;
    std::string status_detail_;
    std::string instance_;
    std::string prereleases_;
    std::string selection_;
    unsigned long long request_ = 0;
    Operation operation_ = Operation::check;
    bool request_invalidated_ = false;
    bool failed_ = false;
    bool completed_ = false;
};

} // namespace ghostcontrol
