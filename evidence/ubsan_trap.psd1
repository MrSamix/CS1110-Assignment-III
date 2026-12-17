# UBSan trap mode (clang++ -fsanitize=signed-integer-overflow -fsanitize-trap=...):
# run "bulk" without breakpoints, stop on the trap and inspect the first project frame.
# The bytes at @rip show the trapping instruction: clang emits ud1 (67 0F B9 40 <check>),
# where check 0x0C is the multiplication overflow (ud1l 12(%eax), %eax).
@{
    Description = 'bulk built with -fsanitize-trap=signed-integer-overflow: stop on the trap'
    Breakpoints = @()
    OnException = @('job.id', 'job.sheets', 'price_per_sheet_micros',
        '(long long)job.sheets * price_per_sheet_micros', 'report.total_cost_micros',
        '(int)*((unsigned char*)@rip + 0),x', '(int)*((unsigned char*)@rip + 1),x',
        '(int)*((unsigned char*)@rip + 2),x', '(int)*((unsigned char*)@rip + 3),x',
        '(int)*((unsigned char*)@rip + 4),x')
}
