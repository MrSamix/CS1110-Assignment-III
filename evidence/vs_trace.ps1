<#
.SYNOPSIS
    Runs a program under the Visual Studio debugger (DTE automation), stops at the
    breakpoints from a session file and records expression values and call stacks.

.DESCRIPTION
    Starts a separate devenv.exe instance with /debugexe, finds its DTE object in the
    Running Object Table by PID, sets breakpoints, runs the program and writes a
    transcript of every stop. On an unhandled exception (for example the UBSan trap
    "Illegal Instruction") it selects the first frame with project code and evaluates
    the OnException expressions there. Only the started devenv instance is closed.

.EXAMPLE
    powershell -NoProfile -ExecutionPolicy Bypass -File evidence\vs_trace.ps1 `
        -Exe .\print_queue.exe -Arguments busy -Session evidence\busy.psd1 `
        -Out evidence\debugger_busy_before.txt
#>
param(
    [Parameter(Mandatory = $true)] [string] $Exe,
    [string] $Arguments = '',
    [Parameter(Mandatory = $true)] [string] $Session,
    [Parameter(Mandatory = $true)] [string] $Out,
    [string] $SourceDir = (Get-Location).Path
)

$ErrorActionPreference = 'Stop'

Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
using System.Runtime.InteropServices.ComTypes;

public static class DteLocator {
    [DllImport("ole32.dll")] static extern int GetRunningObjectTable(int reserved, out IRunningObjectTable rot);
    [DllImport("ole32.dll")] static extern int CreateBindCtx(int reserved, out IBindCtx ctx);

    public static object Find(int pid) {
        IRunningObjectTable rot;
        IEnumMoniker monikers;
        IBindCtx ctx;
        GetRunningObjectTable(0, out rot);
        rot.EnumRunning(out monikers);
        CreateBindCtx(0, out ctx);
        IMoniker[] one = new IMoniker[1];
        while (monikers.Next(1, one, IntPtr.Zero) == 0) {
            string name;
            one[0].GetDisplayName(ctx, null, out name);
            if (name.StartsWith("!VisualStudio.DTE.") && name.EndsWith(":" + pid)) {
                object dte;
                rot.GetObject(one[0], out dte);
                return dte;
            }
        }
        return null;
    }
}

[ComImport, Guid("00000016-0000-0000-C000-000000000046"),
 InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
interface IOleMessageFilter {
    [PreserveSig] int HandleInComingCall(int callType, IntPtr caller, int tickCount, IntPtr info);
    [PreserveSig] int RetryRejectedCall(IntPtr callee, int tickCount, int rejectType);
    [PreserveSig] int MessagePending(IntPtr callee, int tickCount, int pendingType);
}

// Retries COM calls that Visual Studio rejects while it is busy.
public class RetryMessageFilter : IOleMessageFilter {
    [DllImport("ole32.dll")]
    static extern int CoRegisterMessageFilter(IOleMessageFilter filter, out IOleMessageFilter old);

    public static void Register() { IOleMessageFilter old; CoRegisterMessageFilter(new RetryMessageFilter(), out old); }
    public static void Revoke() { IOleMessageFilter old; CoRegisterMessageFilter(null, out old); }

    int IOleMessageFilter.HandleInComingCall(int callType, IntPtr caller, int tickCount, IntPtr info) { return 0; }
    int IOleMessageFilter.RetryRejectedCall(IntPtr callee, int tickCount, int rejectType) { return rejectType == 2 ? 100 : -1; }
    int IOleMessageFilter.MessagePending(IntPtr callee, int tickCount, int pendingType) { return 2; }
}
'@

$reasons = @{
    5 = 'launch'; 6 = 'program ended'; 8 = 'step'; 9 = 'breakpoint'
    10 = 'exception thrown'; 11 = 'unhandled exception'; 12 = 'user break'
}

$config = Import-PowerShellDataFile -Path $Session
$exePath = (Resolve-Path $Exe).Path
$sourceRoot = (Resolve-Path $SourceDir).Path
$transcript = New-Object System.Collections.Generic.List[string]

function Write-Log([string] $text) {
    $transcript.Add($text)
    Write-Host $text
}

function Get-FrameSource($dte, $frame) {
    # Selecting a frame makes Visual Studio show its source line, as in the Call Stack window;
    # the active document then gives the file and the line of that frame.
    try {
        $dte.Debugger.CurrentStackFrame = $frame
        Start-Sleep -Milliseconds 300
        $doc = $dte.ActiveDocument
        if ($doc) { return @{ Path = $doc.FullName; Line = $doc.Selection.CurrentLine } }
    } catch { }
    return $null
}

function Format-FrameLocation($dte, $frame) {
    $source = Get-FrameSource $dte $frame
    if ($source) { return '{0}:{1}' -f (Split-Path -Leaf $source.Path), $source.Line }
    return Split-Path -Leaf $frame.Module
}

function Get-StopLocation($dte, [int] $reasonCode) {
    if ($reasonCode -eq 9) {
        $hit = $dte.Debugger.BreakpointLastHit
        return '{0}:{1}' -f (Split-Path -Leaf $hit.File), $hit.FileLine
    }
    return Format-FrameLocation $dte $dte.Debugger.CurrentStackFrame
}

function Write-Stack($dte) {
    $top = $dte.Debugger.CurrentStackFrame
    $index = 0
    $resolve = $true
    foreach ($frame in @($dte.Debugger.CurrentThread.StackFrames)) {
        # With Just My Code, VS collapses library frames, and selecting a frame below them
        # picks a neighbouring one. File:line is therefore shown only above the first
        # library frame; deeper frames are listed by function name.
        if ($frame.FunctionName -match '^std::') { $resolve = $false; $location = 'MSVC STL' }
        elseif ($resolve) { $location = Format-FrameLocation $dte $frame }
        else { $location = Split-Path -Leaf $frame.Module }
        Write-Log ('    #{0} {1}  [{2}]' -f $index, $frame.FunctionName, $location)
        $index++
        if ($frame.FunctionName -match '(^|!)main\b' -or $index -ge 10) { break }
    }
    $dte.Debugger.CurrentStackFrame = $top
}

function Write-Expression($dte, [string] $text) {
    $expr = $dte.Debugger.GetExpression($text, $true, 5000)
    if (-not $expr.IsValidValue) {
        Write-Log ('    {0} = <unavailable: {1}>' -f $text, $expr.Value)
        return
    }
    Write-Log ('    {0} = {1}' -f $text, $expr.Value)
    foreach ($member in $expr.DataMembers) {
        if ($member.Name -match '^\[\d+\]$') {
            Write-Log ('        {0} = {1}' -f $member.Name, $member.Value)
        }
    }
}

function Invoke-WithRetry([scriptblock] $action) {
    for ($attempt = 1; ; $attempt++) {
        try { return & $action }
        catch {
            if ($attempt -ge 60) { throw }
            Start-Sleep -Milliseconds 500
        }
    }
}

$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$devenv = & $vswhere -latest -property productPath
$devenvArgs = @('/debugexe', ('"{0}"' -f $exePath)) + @($Arguments -split ' ' | Where-Object { $_ })

[RetryMessageFilter]::Register()
$vs = Start-Process -FilePath $devenv -ArgumentList $devenvArgs -PassThru
$dte = $null
try {
    for ($i = 0; $i -lt 240 -and -not $dte; $i++) {
        Start-Sleep -Milliseconds 500
        $dte = [DteLocator]::Find($vs.Id)
    }
    if (-not $dte) { throw "DTE object of devenv PID $($vs.Id) was not found" }
    $dte.SuppressUI = $true

    Write-Log ('# Visual Studio {0} debugger (DTE), devenv PID {1}' -f $dte.Version, $vs.Id)
    Write-Log ('# Command: {0} {1}' -f (Split-Path -Leaf $exePath), $Arguments)
    Write-Log ('# Session: {0}' -f $config.Description)

    $breakpoints = @{}
    foreach ($bp in $config.Breakpoints) {
        $file = Join-Path $sourceRoot $bp.File
        $key = '{0}:{1}' -f $bp.File, $bp.Line
        $breakpoints[$key] = Invoke-WithRetry { $dte.Debugger.Breakpoints.Add('', $file, [int] $bp.Line) }
        Write-Log ('# Breakpoint {0}' -f $key)
    }

    $stackShown = @{}
    $stop = 0
    Invoke-WithRetry { $dte.Debugger.Go($true) } | Out-Null
    while ($true) {
        $mode = $dte.Debugger.CurrentMode
        if ($mode -ne 2) {
            Write-Log ''
            Write-Log ('== Program finished (debugger mode {0})' -f $mode)
            break
        }
        $stop++
        $reasonCode = [int] $dte.Debugger.LastBreakReason
        $reason = $reasons[$reasonCode]
        if (-not $reason) { $reason = "reason $reasonCode" }
        $frame = $dte.Debugger.CurrentStackFrame
        $location = Get-StopLocation $dte $reasonCode
        Write-Log ''
        Write-Log ('== Stop {0}: {1} at {2} in {3}' -f $stop, $reason, $location, $frame.FunctionName)

        if ($reasonCode -eq 10 -or $reasonCode -eq 11) {
            Write-Log '  Call stack:'
            Write-Stack $dte
            foreach ($candidate in @($dte.Debugger.CurrentThread.StackFrames)) {
                $source = Get-FrameSource $dte $candidate
                if ($source -and $source.Path.StartsWith($sourceRoot, [StringComparison]::OrdinalIgnoreCase)) {
                    Write-Log ('  First project frame: {0} [{1}:{2}]' -f $candidate.FunctionName,
                        (Split-Path -Leaf $source.Path), $source.Line)
                    break
                }
            }
            foreach ($text in $config.OnException) { Write-Expression $dte $text }
            break
        }

        $bp = $config.Breakpoints | Where-Object { ('{0}:{1}' -f $_.File, $_.Line) -eq $location } | Select-Object -First 1
        if ($bp) {
            if ($bp.StackOnce -and -not $stackShown[$location]) {
                $stackShown[$location] = $true
                Write-Log '  Call stack:'
                Write-Stack $dte
            }
            foreach ($text in $bp.Watch) { Write-Expression $dte $text }
            if ($bp.Once) {
                foreach ($added in $breakpoints[$location]) { $added.Enabled = $false }
            }
        }
        if ($config.StopAfter -and $config.StopAfter -eq $location) {
            Write-Log ''
            Write-Log ('== Session ends after {0}' -f $location)
            break
        }
        Invoke-WithRetry { $dte.Debugger.Go($true) } | Out-Null
    }
}
finally {
    if ($dte) {
        try {
            if ($dte.Debugger.CurrentMode -ne 1) { $dte.Debugger.TerminateAll() }
            Start-Sleep -Seconds 1
            $dte.Solution.Close($false)
            $dte.Quit()
        } catch { Write-Host "cleanup: $_" }
    }
    Start-Sleep -Seconds 3
    Get-CimInstance Win32_Process -Filter "ParentProcessId=$($vs.Id)" |
        Where-Object { $_.Name -eq 'VsDebugConsole.exe' } |
        ForEach-Object { Stop-Process -Id $_.ProcessId -Force -ErrorAction SilentlyContinue }
    if (-not $vs.HasExited) { Stop-Process -Id $vs.Id -Force }
    [RetryMessageFilter]::Revoke()
    # Path.Combine keeps an absolute -Out as is and resolves a relative one.
    [System.IO.File]::WriteAllLines([System.IO.Path]::Combine((Get-Location).Path, $Out), $transcript,
        (New-Object System.Text.UTF8Encoding $false))
}
