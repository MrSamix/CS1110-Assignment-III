# The same "busy" scenario after the fixes (commit 89010d5): the same decision points.
@{
    Description = 'busy after the fixes: 203 is valid, urgent 202 is considered first and needs 4 sheets'
    Breakpoints = @(
        @{ File = 'job.cpp';     Line = 6;  Watch = @('job.id', 'job.copies', 'valid_copies') }
        @{ File = 'planner.cpp'; Line = 25; Watch = @('left.id', 'left.priority', 'right.id', 'right.priority') }
        @{ File = 'planner.cpp'; Line = 56; Once = $true; Watch = @('valid', 'valid[0].priority') }
        @{ File = 'job.cpp';     Line = 11; Watch = @('job.id', 'job.pages', 'job.copies', 'job.duplex', 'sheets_per_copy') }
        @{ File = 'planner.cpp'; Line = 38; Watch = @('job.id', 'job.priority', 'sheets', 'plan.remaining_sheets') }
        @{ File = 'main.cpp';    Line = 77; Watch = @('plan.scheduled', 'plan.deferred', 'plan.invalid', 'plan.remaining_sheets') }
    )
    StopAfter = 'main.cpp:77'
}
