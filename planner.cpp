#include "planner.hpp"

#include <algorithm>
#include <string>

namespace {

std::vector<Job> collect_valid(const std::vector<Job>& jobs,
                               Plan& plan, Diagnostics diagnostics) {
    std::vector<Job> valid;
    valid.reserve(jobs.size());
    for (const auto& job : jobs) {
        if (valid_job(job)) {
            valid.push_back(job);
        } else {
            plan.invalid.push_back(job.id);
            log_event(diagnostics, "WARN", "invalid_job", job.id, "reason=limits");
        }
    }
    return valid;
}

void prioritize(std::vector<Job>& jobs) {
    std::stable_sort(jobs.begin(), jobs.end(), [](const Job& left, const Job& right) {
        return left.priority == Priority::urgent && right.priority != Priority::urgent;
    });
}

void consider_job(const Job& job, Plan& plan, Diagnostics diagnostics) {
    const int sheets = required_sheets(job);
    log_event(diagnostics, "DEBUG", "job_considered", job.id,
              std::string("priority=") + (job.priority == Priority::urgent ? "urgent" : "normal") +
                  " pages=" + std::to_string(job.pages) +
                  " copies=" + std::to_string(job.copies) +
                  " duplex=" + (job.duplex ? "1" : "0") +
                  " sheets=" + std::to_string(sheets) +
                  " remaining=" + std::to_string(plan.remaining_sheets));
    if (sheets > plan.remaining_sheets) {
        plan.deferred.push_back(job.id);
        log_event(diagnostics, "INFO", "job_deferred", job.id, "reason=budget");
        return;
    }

    plan.remaining_sheets -= sheets;
    plan.scheduled.push_back({job.id, sheets});
    log_event(diagnostics, "INFO", "job_scheduled", job.id,
              "sheets=" + std::to_string(sheets));
}

}

Plan make_plan(const std::vector<Job>& jobs, int sheet_budget, Diagnostics diagnostics) {
    Plan plan{{}, {}, {}, sheet_budget};
    auto valid = collect_valid(jobs, plan, diagnostics);
    prioritize(valid);
    for (const auto& job : valid) {
        consider_job(job, plan, diagnostics);
    }
    return plan;
}
