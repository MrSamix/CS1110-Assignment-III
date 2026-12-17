# UBSan trap mode (clang++ -fsanitize=signed-integer-overflow -fsanitize-trap=...):
# run "bulk" without breakpoints, stop on the trap and inspect the first project frame.
@{
    Description = 'bulk built with -fsanitize-trap=signed-integer-overflow: stop on the trap'
    Breakpoints = @()
    OnException = @('job.id', 'job.sheets', 'price_per_sheet_micros', '(long long)job.sheets * price_per_sheet_micros', 'report.total_cost_micros')
}
