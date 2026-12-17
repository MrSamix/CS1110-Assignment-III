#include "planner.hpp"
#include "report.hpp"

#include <cstdint>
#include <iostream>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace {

int failures = 0;

void expect(bool condition, std::string_view name) {
    if (!condition) {
        std::cerr << "FAIL: " << name << '\n';
        ++failures;
    }
}

// Порівнює повний текст звіту; у разі розбіжності друкує обидві версії.
void expect_text(const std::string& actual, const std::string& expected,
                 std::string_view name) {
    expect(actual == expected, name);
    if (actual != expected) {
        std::cerr << "--- expected\n" << expected << "--- actual\n" << actual;
    }
}

std::vector<int> scheduled_ids(const Plan& plan) {
    std::vector<int> ids;
    for (const auto& job : plan.scheduled) {
        ids.push_back(job.id);
    }
    return ids;
}

// Повний шлях: план -> підсумки -> текст звіту.
std::string plan_to_report(const std::vector<Job>& jobs, int sheet_budget,
                           int price_per_sheet_micros, Diagnostics diagnostics = {}) {
    const auto plan = make_plan(jobs, sheet_budget, diagnostics);
    return render_report(plan, summarize(plan, price_per_sheet_micros));
}

// Вартість одного запланованого рядка із заданою кількістю аркушів.
std::int64_t line_cost(int sheets, int price_per_sheet_micros) {
    const Plan plan{{{1, sheets}}, {}, {}, 0};
    return summarize(plan, price_per_sheet_micros).lines.at(0).cost_micros;
}

void test_small_job() {
    const std::vector<Job> jobs{{1, 4, 2, true, Priority::normal}};
    const auto plan = make_plan(jobs, 10);
    expect(plan.scheduled.size() == 1, "one job scheduled");
    expect(plan.remaining_sheets == 6, "four sheets used");
    const auto report = summarize(plan, 200'000);
    expect(report.total_sheets == 4, "report sheet total");
    expect(report.total_cost_micros == 800'000, "report cost total");
}

void test_bad_job_and_exact_budget() {
    const std::vector<Job> jobs{
        {11, 0, 1, false, Priority::urgent},
        {12, 2, 1, false, Priority::normal},
    };
    std::ostringstream log;
    const auto plan = make_plan(jobs, 2, {LogLevel::info, &log});
    expect(plan.invalid == std::vector<int>{11}, "zero pages is invalid");
    expect(plan.scheduled.size() == 1, "exact budget fits");
    expect(plan.remaining_sheets == 0, "no sheets left");
    expect(log.str().find("WARN event=invalid_job job_id=11") != std::string::npos,
           "invalid-job diagnostic includes ID");
}

// --- Дефект 1: межі валідації (1-100 сторінок і 1-50 копій включно) ---

void test_job_limits_are_inclusive() {
    expect(valid_job({1, 1, 50, false, Priority::normal}), "[D1] 50 copies is valid");
    expect(!valid_job({2, 1, 51, false, Priority::normal}), "[D1] 51 copies is invalid");
    expect(valid_job({3, 1, 1, false, Priority::normal}), "[D1] 1 copy is valid");
    expect(!valid_job({4, 1, 0, false, Priority::normal}), "[D1] 0 copies is invalid");
    expect(valid_job({5, 100, 1, false, Priority::normal}), "[D1] 100 pages is valid");
    expect(!valid_job({6, 101, 1, false, Priority::normal}), "[D1] 101 pages is invalid");
    expect(!valid_job({7, -3, 1, false, Priority::normal}), "[D1] negative pages is invalid");
    expect(valid_job({8, 100, 50, true, Priority::urgent}),
           "[D1] max pages with max copies is valid");
}

void test_fifty_copies_from_plan_to_report() {
    const std::vector<Job> jobs{
        {21, 1, 51, false, Priority::normal},
        {22, 1, 50, false, Priority::normal},
        {23, 101, 1, false, Priority::urgent},
        {24, 1, 0, false, Priority::normal},
    };
    const auto plan = make_plan(jobs, 50);
    expect(scheduled_ids(plan) == std::vector<int>{22}, "[D1] 50-copy job is scheduled");
    expect(plan.invalid == std::vector<int>{21, 23, 24}, "[D1] invalid IDs keep arrival order");
    expect(plan.remaining_sheets == 0, "[D1] invalid jobs use no paper");
    const auto report = summarize(plan, 1'000);
    expect(report.total_sheets == 50 && report.total_cost_micros == 50'000,
           "[D1] report totals include the 50-copy job");
}

// --- Дефект 2: двосторонній друк округлюється для однієї копії ---

void test_duplex_rounds_each_copy() {
    expect(required_sheets({31, 5, 2, true, Priority::normal}) == 6,
           "[D2] duplex 5 pages x 2 copies = 6 sheets");
    expect(required_sheets({32, 3, 2, true, Priority::normal}) == 4,
           "[D2] duplex 3 pages x 2 copies = 4 sheets");
    expect(required_sheets({33, 1, 50, true, Priority::normal}) == 50,
           "[D2] duplex 1 page x 50 copies = 50 sheets");
    expect(required_sheets({34, 99, 50, true, Priority::normal}) == 2'500,
           "[D2] duplex 99 pages x 50 copies = 2500 sheets");
    expect(required_sheets({35, 1, 1, true, Priority::normal}) == 1,
           "[D2] duplex 1 page x 1 copy = 1 sheet");
    expect(required_sheets({36, 4, 2, true, Priority::normal}) == 4,
           "[D2] duplex even pages need no rounding");
    expect(required_sheets({37, 100, 50, false, Priority::normal}) == 5'000,
           "[D2] simplex 100 pages x 50 copies = 5000 sheets");
}

void test_duplex_from_plan_to_report() {
    const std::vector<Job> jobs{{38, 5, 2, true, Priority::normal}};
    const auto short_budget = make_plan(jobs, 5);
    expect(short_budget.scheduled.empty() && short_budget.deferred == std::vector<int>{38},
           "[D2] 6-sheet duplex job is deferred with 5 sheets left");
    expect(short_budget.remaining_sheets == 5, "[D2] deferred duplex job uses no paper");
    const auto plan = make_plan(jobs, 6);
    expect(plan.remaining_sheets == 0, "[D2] duplex job uses exactly 6 sheets");
    const auto report = summarize(plan, 100);
    expect(report.total_sheets == 6 && report.total_cost_micros == 600,
           "[D2] report counts 6 duplex sheets");
}

// --- Дефект 3: спершу термінові, у межах пріоритету - порядок надходження ---

void test_urgent_first_and_stable() {
    const std::vector<Job> jobs{
        {41, 1, 1, false, Priority::normal},
        {42, 1, 1, false, Priority::urgent},
        {43, 1, 1, false, Priority::normal},
        {44, 1, 1, false, Priority::urgent},
    };
    const auto plan = make_plan(jobs, 10);
    expect(scheduled_ids(plan) == std::vector<int>{42, 44, 41, 43},
           "[D3] urgent jobs first, arrival order kept within priority");
}

void test_urgent_from_plan_to_report() {
    const std::vector<Job> jobs{
        {45, 4, 1, false, Priority::normal},
        {46, 4, 1, false, Priority::urgent},
        {47, 1, 1, false, Priority::normal},
    };
    const std::string expected =
        "Job 46 | sheets=4 | cost_micros=400\n"
        "Job 47 | sheets=1 | cost_micros=100\n"
        "Deferred: 45\n"
        "Invalid:\n"
        "Total sheets: 5\n"
        "Remaining sheets: 0\n"
        "Total cost (micro-UAH): 500\n";
    expect_text(plan_to_report(jobs, 5, 100), expected,
                "[D3] urgent job gets the paper first in the report");
}

// --- Бюджет: граничні випадки (дефекту тут немає, тести фіксують контракт) ---

void test_budget_edges() {
    const std::vector<Job> jobs{
        {61, 3, 1, false, Priority::normal},
        {62, 2, 1, false, Priority::normal},
        {63, 1, 1, false, Priority::normal},
    };
    const auto plan = make_plan(jobs, 2);
    expect(scheduled_ids(plan) == std::vector<int>{62}, "planning continues after a deferred job");
    expect(plan.deferred == std::vector<int>{61, 63}, "deferred IDs follow consideration order");
    expect(plan.remaining_sheets == 0, "exact fit leaves zero sheets");

    const auto empty = make_plan(jobs, 0);
    expect(empty.scheduled.empty() && empty.deferred == std::vector<int>{61, 62, 63},
           "zero budget defers every valid job");
    const auto report = summarize(empty, 1'000'000);
    expect(report.lines.empty() && report.total_sheets == 0 && report.total_cost_micros == 0,
           "deferred jobs are not counted in totals");
}

// --- Дефект 4: вартість у мікрогривнях рахується в 64 бітах ---

void test_cost_uses_64_bits() {
    expect(line_cost(2'147, 1'000'000) == 2'147'000'000LL,
           "[D4] 2147 sheets x 1000000 (still fits in int)");
    expect(line_cost(2'148, 1'000'000) == 2'148'000'000LL,
           "[D4] 2148 sheets x 1000000 (exceeds INT_MAX)");
    expect(line_cost(5'000, 1'000'000) == 5'000'000'000LL,
           "[D4] max budget x max price = 5000000000");
    expect(line_cost(5'000, 0) == 0, "[D4] zero price costs nothing");
}

void test_bulk_from_plan_to_report() {
    const std::vector<Job> jobs{
        {301, 80, 40, false, Priority::normal},
        {302, 4, 2, true, Priority::normal},
    };
    const std::string expected =
        "Job 301 | sheets=3200 | cost_micros=3200000000\n"
        "Job 302 | sheets=4 | cost_micros=4000000\n"
        "Deferred:\n"
        "Invalid:\n"
        "Total sheets: 3204\n"
        "Remaining sheets: 796\n"
        "Total cost (micro-UAH): 3204000000\n";
    expect_text(plan_to_report(jobs, 4'000, 1'000'000), expected,
                "[D4] bulk scenario: 64-bit costs from plan to report");
}

// --- Цільовий DEBUG-запис job_considered: є в debug, немає в info, off - тиша ---

void test_debug_record_by_level() {
    const std::vector<Job> jobs{
        {81, 4, 1, false, Priority::normal},
        {82, 0, 1, false, Priority::normal},
        {83, 3, 1, false, Priority::normal},
    };
    std::ostringstream debug_log;
    std::ostringstream info_log;
    std::ostringstream off_log;
    const auto debug_report = plan_to_report(jobs, 5, 100, {LogLevel::debug, &debug_log});
    const auto info_report = plan_to_report(jobs, 5, 100, {LogLevel::info, &info_log});
    const auto off_report = plan_to_report(jobs, 5, 100, {LogLevel::off, &off_log});

    const std::string first =
        "DEBUG event=job_considered job_id=81 priority=normal pages=4 copies=1 duplex=0"
        " sheets=4 remaining=5\n";
    const std::string second =
        "DEBUG event=job_considered job_id=83 priority=normal pages=3 copies=1 duplex=0"
        " sheets=3 remaining=1\n";
    expect_text(debug_log.str(),
                "WARN event=invalid_job job_id=82 reason=limits\n" + first +
                    "INFO event=job_scheduled job_id=81 sheets=4\n" + second +
                    "INFO event=job_deferred job_id=83 reason=budget\n",
                "[LOG] debug level writes job_considered with ID and data");
    expect(info_log.str().find("job_considered") == std::string::npos,
           "[LOG] info level has no job_considered record");
    expect(info_log.str().find("INFO event=job_scheduled job_id=81 sheets=4") != std::string::npos,
           "[LOG] info level keeps INFO records");
    expect(off_log.str().empty(), "[LOG] off level stays silent");
    expect(debug_report == off_report && info_report == off_report,
           "[LOG] log level does not change plan or report");
}

// --- Сценарії з main.cpp: план -> підсумки -> звіт ---

void test_demo_from_plan_to_report() {
    const std::vector<Job> jobs{
        {101, 4, 1, false, Priority::normal},
        {102, 4, 2, true, Priority::normal},
        {103, 0, 1, false, Priority::urgent},
    };
    const std::string expected =
        "Job 101 | sheets=4 | cost_micros=800000\n"
        "Job 102 | sheets=4 | cost_micros=800000\n"
        "Deferred:\n"
        "Invalid: 103\n"
        "Total sheets: 8\n"
        "Remaining sheets: 2\n"
        "Total cost (micro-UAH): 1600000\n";
    expect_text(plan_to_report(jobs, 10, 200'000), expected,
                "demo scenario from plan to report");
}

void test_busy_from_plan_to_report() {
    const std::vector<Job> jobs{
        {201, 6, 1, false, Priority::normal},
        {202, 3, 2, true, Priority::urgent},
        {203, 1, 50, false, Priority::normal},
        {204, 1, 1, false, Priority::normal},
    };
    const std::string expected =
        "Job 202 | sheets=4 | cost_micros=800000\n"
        "Job 204 | sheets=1 | cost_micros=200000\n"
        "Deferred: 201 203\n"
        "Invalid:\n"
        "Total sheets: 5\n"
        "Remaining sheets: 3\n"
        "Total cost (micro-UAH): 1000000\n";
    expect_text(plan_to_report(jobs, 8, 200'000), expected,
                "[D1][D2][D3] busy scenario from plan to report");
}

}

int main() {
    test_small_job();
    test_bad_job_and_exact_budget();

    test_job_limits_are_inclusive();
    test_fifty_copies_from_plan_to_report();
    test_duplex_rounds_each_copy();
    test_duplex_from_plan_to_report();
    test_urgent_first_and_stable();
    test_urgent_from_plan_to_report();
    test_budget_edges();
    test_cost_uses_64_bits();
    test_bulk_from_plan_to_report();
    test_debug_record_by_level();
    test_demo_from_plan_to_report();
    test_busy_from_plan_to_report();

    if (failures != 0) {
        std::cerr << failures << " check(s) failed\n";
        return 1;
    }
    std::cout << "All checks passed\n";
    return 0;
}
