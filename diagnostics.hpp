#pragma once

#include <iosfwd>
#include <string_view>

enum class LogLevel { off, info, debug };

struct Diagnostics {
    LogLevel level = LogLevel::off;
    std::ostream* stream = nullptr;
};

void log_event(Diagnostics diagnostics, std::string_view level,
               std::string_view event, int job_id, std::string_view details);
