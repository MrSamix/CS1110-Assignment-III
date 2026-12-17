#include "report.hpp"

#include <sstream>
#include <string_view>

namespace {

void render_ids(std::ostringstream& out, std::string_view label,
                const std::vector<int>& ids) {
    out << label << ':';
    for (int id : ids) {
        out << ' ' << id;
    }
    out << '\n';
}

}

PrintReport summarize(const Plan& plan, int price_per_sheet_micros) {
    PrintReport report;
    report.lines.reserve(plan.scheduled.size());
    for (const auto& job : plan.scheduled) {
        const std::int64_t cost = static_cast<std::int64_t>(job.sheets) * price_per_sheet_micros;
        report.lines.push_back({job.id, job.sheets, cost});
        report.total_sheets += job.sheets;
        report.total_cost_micros += cost;
    }
    return report;
}

std::string render_report(const Plan& plan, const PrintReport& report) {
    std::ostringstream out;
    for (const auto& line : report.lines) {
        out << "Job " << line.id << " | sheets=" << line.sheets
            << " | cost_micros=" << line.cost_micros << '\n';
    }
    render_ids(out, "Deferred", plan.deferred);
    render_ids(out, "Invalid", plan.invalid);
    out << "Total sheets: " << report.total_sheets << '\n'
        << "Remaining sheets: " << plan.remaining_sheets << '\n'
        << "Total cost (micro-UAH): " << report.total_cost_micros << '\n';
    return out.str();
}
