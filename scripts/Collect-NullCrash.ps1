param(
    [string]$OutputPath = (Join-Path $PSScriptRoot 'null_crash_report.txt'),
    [string]$ClientDirectory = $PSScriptRoot
)
$ErrorActionPreference = 'Stop'
$report = New-Object System.Collections.Generic.List[string]
$report.Add('NullClient crash diagnostic report')
$report.Add(('Collected: ' + (Get-Date -Format o)))
$report.Add('No settings changed. No files uploaded. No credentials collected.')
try {
    $os = Get-CimInstance Win32_OperatingSystem
    $report.Add(('Windows: {0}; build {1}; {2}' -f $os.Caption, $os.BuildNumber, $os.OSArchitecture))
    foreach ($gpu in (Get-CimInstance Win32_VideoController)) {
        $report.Add(('GPU: {0}; driver {1}' -f $gpu.Name, $gpu.DriverVersion))
    }
} catch { $report.Add('Hardware details unavailable.') }
foreach ($exe in (Get-ChildItem -LiteralPath $ClientDirectory -Filter '*DDNet*.exe' -File -ErrorAction SilentlyContinue)) {
    $report.Add(('EXE: {0}; SHA256 {1}' -f $exe.Name, (Get-FileHash -LiteralPath $exe.FullName -Algorithm SHA256).Hash))
}
$report.Add('')
$report.Add('Windows application crash/hang events (last 7 days):')
try {
    $events = @(Get-WinEvent -FilterHashtable @{ LogName='Application'; Id=1000,1001,1002; StartTime=(Get-Date).AddDays(-7) } -MaxEvents 500 -ErrorAction Stop |
        Where-Object { $_.Message -match '(?i)(DDNet[^\r\n]*\.exe|NullClient[^\r\n]*\.exe)' } |
        Select-Object -First 20)
    foreach ($event in $events) {
        $report.Add(('--- {0:o}; event {1}; {2} ---' -f $event.TimeCreated, $event.Id, $event.ProviderName))
        $report.Add($event.Message)
    }
    if (!$events.Count) { $report.Add('No matching events found. This does not rule out a crash or an external process termination.') }
} catch { $report.Add('Application events unavailable or no matching event IDs were found.') }
$roots = @($ClientDirectory)
foreach ($base in @($env:APPDATA, $env:LOCALAPPDATA)) {
    if ($base) {
        $roots += (Join-Path $base 'DDNet')
        $roots += (Join-Path $base 'Teeworlds')
    }
}
foreach ($root in ($roots | Select-Object -Unique)) {
    if (!(Test-Path -LiteralPath $root -PathType Container)) { continue }
    $report.Add('')
    $report.Add(('Config/dump location: ' + $root))
    foreach ($name in @('settings_ddnet.cfg', 'settings.cfg')) {
        $config = Join-Path $root $name
        if (Test-Path -LiteralPath $config -PathType Leaf) {
            # Exact allowlist: never include remembered login blobs, accounts or passwords.
            foreach ($line in (Get-Content -LiteralPath $config)) {
                if ($line -match '^null_(godmode|godmode_dummy|avoid_mode|juke|hook_flicker|hook_cling|anchor_hook|fly_mode|serial_killer|ml_enabled)\s+\d+\s*$') {
                    $report.Add($line)
                }
            }
        }
    }
    $dumps = Join-Path $root 'dumps'
    foreach ($file in (Get-ChildItem -LiteralPath $dumps -File -ErrorAction SilentlyContinue | Sort-Object LastWriteTime -Descending | Select-Object -First 10)) {
        $report.Add(('Dump/log: {0}; {1:o}; {2} bytes' -f $file.Name, $file.LastWriteTime, $file.Length))
    }
}
$report | Set-Content -LiteralPath $OutputPath -Encoding UTF8
Write-Host ('Report saved: ' + [IO.Path]::GetFullPath($OutputPath))
