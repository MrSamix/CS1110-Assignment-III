#include "diagnostics.hpp"

#include <ostream>

void log_event(Diagnostics diagnostics, std::string_view level,
               std::string_view event, int job_id, std::string_view details) {
    if (!diagnostics.stream || diagnostics.level == LogLevel::off) {
        return;
    }
    if (level == "DEBUG" && diagnostics.level != LogLevel::debug) {
        return;
    }

    auto& out = *diagnostics.stream;
    out << level << " event=" << event << " job_id=" << job_id;
    if (!details.empty()) {
        out << ' ' << details;
    }
    out << '\n';
}
