# Symptom: in "bulk" the cost of job 301 and the total cost are negative.
# The plan from planner.cpp is correct; the value breaks in report.cpp (summarize).
# Line numbers refer to commit 246d1d3 (before the fixes).
@{
    Description = 'bulk: negative cost; plan is correct, the value breaks in summarize (report.cpp)'
    Breakpoints = @(
        @{ File = 'main.cpp';   Line = 77; Watch = @('plan.scheduled', 'plan.remaining_sheets', 'scenario.price_per_sheet_micros') }
        @{ File = 'report.cpp'; Line = 24; StackOnce = $true; Watch = @('job.id', 'job.sheets', 'price_per_sheet_micros', 'cost', '(long long)job.sheets * price_per_sheet_micros') }
        @{ File = 'main.cpp';   Line = 78; Watch = @('report.total_sheets', 'report.total_cost_micros') }
    )
    StopAfter = 'main.cpp:78'
}
