# Run one Skyrim Autotest VR scenario with the optional shared exit witness.
# No extra external reservation: the managed run owns its Launch Queue ticket.
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Autotest,
    [Parameter(Mandatory)][string]$CaseDirectory,
    [Parameter(Mandatory)][string]$Profile,
    [switch]$AllowIdleSteamRestart
)
$ErrorActionPreference = 'Stop'
$case = (Resolve-Path -LiteralPath $CaseDirectory).ProviderPath
$exe = (Resolve-Path -LiteralPath $Autotest).ProviderPath
if ([IO.Path]::GetFileName($exe) -ine 'Autotest.cmd') { throw 'Select the managed Autotest.cmd' }
if ($Profile -notmatch '^VRIF [a-zA-Z0-9 -]+$') { throw 'Select a dedicated VRIF test profile' }
$config = Join-Path $case 'config.json'
$scenario = Join-Path $case 'scenario.json'
$settings = Get-Content -LiteralPath $config -Raw -Encoding UTF8 | ConvertFrom-Json
if ($settings.game_edition -ne 'vr' -or $settings.mo2 -ine 'D:\Skyrim Modding\Mo2\mo2 vr test' -or
    $settings.runtime -notlike 'D:\*') { throw 'Unexpected VR test setup' }
if ($settings.allow_steam_client_restart -and
    (!$AllowIdleSteamRestart -or [IO.Path]::GetFileName($settings.steam_exe) -ine 'steam.exe')) {
    throw 'An idle Steam restart requires explicit permission and the configured Steam client.'
}
foreach ($name in 'start.utc','probe.json','managed.json','managed.err') {
    if (Test-Path -LiteralPath (Join-Path $case $name)) { throw 'Use a fresh case directory' }
}

$preflight = & $exe --config $config config-check --scenario $scenario | ConvertFrom-Json
if ($LASTEXITCODE -ne 0 -or !$preflight.vrFileDriver.ready -or
    !$preflight.scenarioValid -or !$preflight.configurationValid) { throw 'Preflight rejected' }

$mapping = [IO.MemoryMappedFiles.MemoryMappedFile]::CreateNew('Local\VRHavokExit.Test.v2', 32)
try {
    $view = $mapping.CreateViewAccessor()
    [IO.File]::WriteAllText("$case/start.utc", [DateTime]::UtcNow.ToString('o'))
    & $exe --config $config run --json --requester VRIF --profile $Profile --scenario $scenario --launch-attempts 1 1> "$case/managed.json" 2> "$case/managed.err"
    $rc = $LASTEXITCODE
    $probe = [ordered]@{
        version = $view.ReadUInt32(0)
        pid = $view.ReadUInt32(4)
        armed = $view.ReadUInt32(8)
        changed = $view.ReadUInt32(12)
        invalid = $view.ReadUInt32(16)
        finished = $view.ReadUInt32(20)
        activeCount = $view.ReadUInt32(24)
        drivingMask = $view.ReadUInt32(28)
    }
    $probe | ConvertTo-Json -Compress | Set-Content -LiteralPath "$case/probe.json" -Encoding utf8
    $probe | ConvertTo-Json -Compress
} finally {
    if ($view) { $view.Dispose() }
    $mapping.Dispose()
}
$receipt = Get-Content -LiteralPath "$case/managed.json" -Tail 1 | ConvertFrom-Json
$receipt | Select-Object result,reason,scenarioResult,launchNoticeClosed,restored,run | ConvertTo-Json -Compress
if ($rc -ne 0) { throw "Autotest exit $rc. Check restoration before cleaning up." }
