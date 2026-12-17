#include "planner.hpp"
#include "report.hpp"

#include <iostream>
#include <string_view>
#include <vector>

namespace {

struct Scenario {
    std::vector<Job> jobs;
    int sheet_budget;
    int price_per_sheet_micros;
};

Scenario demo() {
    return {{
                {101, 4, 1, false, Priority::normal},
                {102, 4, 2, true, Priority::normal},
                {103, 0, 1, false, Priority::urgent},
            }, 10, 200'000};
}

Scenario busy() {
    return {{
                {201, 6, 1, false, Priority::normal},
                {202, 3, 2, true, Priority::urgent},
                {203, 1, 50, false, Priority::normal},
                {204, 1, 1, false, Priority::normal},
            }, 8, 200'000};
}

Scenario bulk() {
    return {{
                {301, 80, 40, false, Priority::normal},
                {302, 4, 2, true, Priority::normal},
            }, 4'000, 1'000'000};
}

bool select_scenario(std::string_view name, Scenario& scenario) {
    if (name == "demo") {
        scenario = demo();
    } else if (name == "busy") {
        scenario = busy();
    } else if (name == "bulk") {
        scenario = bulk();
    } else {
        return false;
    }
    return true;
}

}

int main(int argc, char* argv[]) {
    std::string_view name = "demo";
    auto level = LogLevel::off;
    if (argc > 1) {
        name = argv[1];
    }
    if (argc == 3 && std::string_view(argv[2]) == "--debug") {
        level = LogLevel::debug;
    } else if (argc == 3 && std::string_view(argv[2]) == "--info") {
        level = LogLevel::info;
    } else if (argc > 2) {
        std::cerr << "Usage: print_queue [demo|busy|bulk] [--info|--debug]\n";
        return 2;
    }

    Scenario scenario{};
    if (!select_scenario(name, scenario)) {
        std::cerr << "Unknown scenario: " << name << '\n';
        return 2;
    }

    const auto plan = make_plan(scenario.jobs, scenario.sheet_budget, {level, &std::cerr});
    const auto report = summarize(plan, scenario.price_per_sheet_micros);
    std::cout << render_report(plan, report);
}
