<#
.SYNOPSIS
    Records CPU and RAM of a running app once a second, for the performance
    pass (docs/PERFORMANCE.md).

.DESCRIPTION
    Sums every process whose name matches one of -Name, so an app made of
    several processes (Stremio's shell, its server and its web view) counts
    as one. Writes one CSV row a second and prints a summary at the end.

    CPU is a share of the whole machine: 100 means every core is busy.
    GPU is Windows' own "GPU Engine" counter (what Task Manager shows),
    added up over the processes counted, per engine type (3D, video decode,
    copy...); the column is the busiest engine type, in percent of that
    engine. Power draw is not measured: the GPU share is its stand-in.
    RAM is the private memory (what the app itself holds); the working set
    (what sits in physical RAM right now) is in the CSV too.

.EXAMPLE
    .\measure.ps1 -Name CorporalJackie -Seconds 120 -Label idle-home
    .\measure.ps1 -Name stremio,stremio-runtime,QtWebEngineProcess -Seconds 120 -Label stremio-idle
    .\measure.ps1 -Name vlc -Seconds 120 -Label vlc-1080p
#>
param(
    [Parameter(Mandatory = $true)][string[]]$Name,
    [int]$Seconds = 120,
    [string]$Label = "run",
    [string]$OutDir = "."
)

$ErrorActionPreference = "Stop"
# With -File, "-Name a,b" arrives as one string "a,b": split it.
$Name = @($Name | ForEach-Object { $_ -split "," } | ForEach-Object { $_.Trim() } | Where-Object { $_ })
$cores = [Environment]::ProcessorCount
$stamp = Get-Date -Format "yyyyMMdd-HHmmss"
$csv = Join-Path $OutDir "$Label-$stamp.csv"

# GPU share of the processes with these ids: per adapter and engine type the
# sum over the process's engines, then the busiest. Instance names look like
# pid_1234_luid_0x..._0x..._phys_0_eng_0_engtype_3D. Get-Counter takes 1-4 s
# per call over all GPU engines (600+ instances), so the raw counters are read
# directly (about 30 ms) and each value is the change since the last read.
$script:gpuCategory = $null
$script:gpuLast = $null
try { $script:gpuCategory = New-Object System.Diagnostics.PerformanceCounterCategory 'GPU Engine' } catch { }
$script:gpuAdapter = ""
function Read-GpuRaw {
    if ($null -eq $script:gpuCategory) { return $null }
    try { return $script:gpuCategory.ReadCategory()['Utilization Percentage'] } catch { return $null }
}
function Get-GpuPercent([int[]]$ids) {
    $now = Read-GpuRaw
    $last = $script:gpuLast
    $script:gpuLast = $now
    if ($null -eq $now -or $null -eq $last) { return $null }
    $byType = @{}
    foreach ($key in $now.Keys) {
        if ($key -match '^pid_(\d+)_luid_(0x[0-9a-fA-F]+_0x[0-9a-fA-F]+)_.*_engtype_(.*)$' -and ($ids -contains [int]$Matches[1]) -and $last.Contains($key)) {
            $type = "$($Matches[2]) $($Matches[3])"
            $value = [System.Diagnostics.CounterSample]::Calculate($last[$key].Sample, $now[$key].Sample)
            $byType[$type] = [double]$byType[$type] + $value
        }
    }
    if ($byType.Count -eq 0) { return 0.0 }
    $top = $byType.GetEnumerator() | Sort-Object Value -Descending | Select-Object -First 1
    $script:gpuAdapter = $top.Key
    return [math]::Min(100.0, $top.Value)
}

function Get-Sample {
    $procs = @(Get-Process -Name $Name -ErrorAction SilentlyContinue)
    $cpu = 0.0
    $private = 0
    $working = 0
    foreach ($p in $procs) {
        try {
            $cpu += $p.TotalProcessorTime.TotalSeconds
            $private += $p.PrivateMemorySize64
            $working += $p.WorkingSet64
        } catch {
            # A process that just exited, or one we may not read.
        }
    }
    [pscustomobject]@{ Count = $procs.Count; Cpu = $cpu; Private = $private; Working = $working; Ids = @($procs | ForEach-Object { $_.Id }) }
}

$first = Get-Sample
$null = Get-GpuPercent $first.Ids  # first raw read, to diff against
if ($first.Count -eq 0) {
    Write-Error "No running process named $($Name -join ', '). Start the app first."
}

Write-Host "Recording $($Name -join ', ') for $Seconds s into $csv"
"second,processes,cpu_percent,gpu_percent,gpu_engine,private_mb,working_set_mb" | Set-Content -Path $csv -Encoding ascii

$rows = New-Object System.Collections.Generic.List[object]
$previous = $first
$clock = [Diagnostics.Stopwatch]::StartNew()
$lastTick = 0.0
for ($i = 1; $i -le $Seconds; $i++) {
    # Wait for the next whole second of the stopwatch, not a fixed 1 s, so
    # the time spent sampling does not add up.
    $wait = [int](($i * 1000) - $clock.ElapsedMilliseconds)
    if ($wait -gt 0) { Start-Sleep -Milliseconds $wait }
    $now = Get-Sample
    $elapsed = $clock.Elapsed.TotalSeconds - $lastTick
    $lastTick = $clock.Elapsed.TotalSeconds
    # A process that started or exited between samples makes the difference
    # meaningless for that second; it is recorded as 0.
    $used = $now.Cpu - $previous.Cpu
    if ($used -lt 0 -or $now.Count -ne $previous.Count) { $used = 0 }
    $gpu = Get-GpuPercent $now.Ids
    $row = [pscustomobject]@{
        Second  = $i
        Count   = $now.Count
        Cpu     = [math]::Round(100.0 * $used / ($elapsed * $cores), 1)
        Gpu     = if ($null -eq $gpu) { 0.0 } else { [math]::Round($gpu, 1) }
        Private = [math]::Round($now.Private / 1MB, 1)
        Working = [math]::Round($now.Working / 1MB, 1)
    }
    $rows.Add($row)
    "$($row.Second),$($row.Count),$($row.Cpu),$($row.Gpu),$script:gpuAdapter,$($row.Private),$($row.Working)" | Add-Content -Path $csv -Encoding ascii
    $previous = $now
    if ($now.Count -eq 0) {
        Write-Host "The app closed after $i s."
        break
    }
}

$live = @($rows | Where-Object { $_.Count -gt 0 })
if ($live.Count -eq 0) { return }
$cpu = $live | Measure-Object -Property Cpu -Average -Maximum
$gpuStat = $live | Measure-Object -Property Gpu -Average -Maximum
$ram = $live | Measure-Object -Property Private -Average -Maximum
$startRam = $live[0].Private
$endRam = $live[$live.Count - 1].Private

Write-Host ""
Write-Host "Summary for $Label ($($live.Count) s, $cores logical cores)"
Write-Host ("  CPU  average {0:N1} %, peak {1:N1} %" -f $cpu.Average, $cpu.Maximum)
Write-Host ("  GPU  average {0:N1} %, peak {1:N1} % (busiest engine of one adapter; stands in for power draw; see gpu_engine in the CSV)" -f $gpuStat.Average, $gpuStat.Maximum)
Write-Host ("  RAM  average {0:N0} MB, peak {1:N0} MB, start {2:N0} MB, end {3:N0} MB (growth {4:N0} MB)" -f `
    $ram.Average, $ram.Maximum, $startRam, $endRam, ($endRam - $startRam))
Write-Host "  CSV  $csv"
