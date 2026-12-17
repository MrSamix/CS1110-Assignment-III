#pragma once

#include "diagnostics.hpp"
#include "job.hpp"

#include <vector>

struct ScheduledJob {
    int id;
    int sheets;
};

struct Plan {
    std::vector<ScheduledJob> scheduled;
    std::vector<int> deferred;
    std::vector<int> invalid;
    int remaining_sheets;
};

Plan make_plan(const std::vector<Job>& jobs, int sheet_budget,
               Diagnostics diagnostics = {});
