# Symptom: in "busy" the urgent job 202 is deferred and the totals are wrong.
# Trace main.cpp -> planner.cpp -> job.cpp -> planner.cpp -> main.cpp.
# Line numbers refer to commit 246d1d3 (before the fixes).
@{
    Description = 'busy: urgent job 202 is deferred; data flow main -> planner -> job -> planner -> main'
    Breakpoints = @(
        @{ File = 'main.cpp';    Line = 76; Watch = @('scenario.sheet_budget', 'scenario.jobs', 'scenario.jobs[1].priority') }
        @{ File = 'job.cpp';     Line = 6;  Watch = @('job.id', 'job.copies', 'valid_pages', 'valid_copies') }
        @{ File = 'planner.cpp'; Line = 55; Watch = @('valid', 'plan.invalid') }
        @{ File = 'planner.cpp'; Line = 25; StackOnce = $true; Watch = @('left.id', 'left.priority', 'right.id', 'right.priority', 'left.priority < right.priority') }
        @{ File = 'planner.cpp'; Line = 56; Once = $true; Watch = @('valid', 'valid[0].priority', 'valid[1].priority', 'valid[2].priority') }
        @{ File = 'job.cpp';     Line = 11; StackOnce = $true; Watch = @('job.id', 'job.pages', 'job.copies', 'job.duplex', 'total_pages') }
        @{ File = 'planner.cpp'; Line = 38; StackOnce = $true; Watch = @('job.id', 'job.priority', 'sheets', 'plan.remaining_sheets') }
        @{ File = 'main.cpp';    Line = 77; Watch = @('plan.scheduled', 'plan.deferred', 'plan.invalid', 'plan.remaining_sheets') }
    )
    StopAfter = 'main.cpp:77'
}
