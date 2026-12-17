#pragma once

#include "planner.hpp"

#include <cstdint>
#include <string>
#include <vector>

struct PrintLine {
    int id;
    int sheets;
    std::int64_t cost_micros;
};

struct PrintReport {
    std::vector<PrintLine> lines;
    int total_sheets = 0;
    std::int64_t total_cost_micros = 0;
};

PrintReport summarize(const Plan& plan, int price_per_sheet_micros);
std::string render_report(const Plan& plan, const PrintReport& report);
