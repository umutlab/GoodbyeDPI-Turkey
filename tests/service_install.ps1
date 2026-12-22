# Runs every service_install_*.cmd and service_remove.cmd against a fake sc.exe
# in a temporary folder. No real service is touched.
$ErrorActionPreference = 'Stop'
$repo = Split-Path $PSScriptRoot
$root = Join-Path ([IO.Path]::GetTempPath()) "gdpi 100% ^ & (test) $([guid]::NewGuid().ToString('N').Substring(0,8))"
$mockDir = Join-Path ([IO.Path]::GetTempPath()) "gdpi-mock-$([guid]::NewGuid().ToString('N').Substring(0,8))"
$dest = Join-Path $mockDir 'pf (x)\GoodbyeDPI-Turkey'
$log = Join-Path $mockDir 'sc.log'
$saved = @{}
foreach ($n in 'ProgramFiles', 'ProgramW6432', 'MOCK_DIR', 'GDPI_RUN') { $saved[$n] = [Environment]::GetEnvironmentVariable($n) }

function Save($path, $text) {
    [IO.File]::WriteAllText($path, $text.Replace("`r`n", "`n").Replace("`n", "`r`n"), [Text.Encoding]::ASCII)
}
function Edit($text, $from, $to) {
    if (-not $text.Contains($from)) { throw "Script changed, not found: $from" }
    $text.Replace($from, $to)
}
function Run($name, $folder = $root) {
    if (Test-Path -LiteralPath $log) { Remove-Item -LiteralPath $log }
    $env:GDPI_RUN = "$folder\$name"
    $out = & $env:ComSpec /d /s /c '"%GDPI_RUN%" <nul' 2>&1 | Out-String
    $calls = if (Test-Path -LiteralPath $log) { Get-Content -LiteralPath $log -Raw } else { '' }
    [pscustomobject]@{ Code = $LASTEXITCODE; Out = $out; Calls = $calls }
}
function Check($ok, $what, $r) { if (-not $ok) { throw "$what`nexit=$($r.Code)`n$($r.Calls)`n$($r.Out)" } }

try {
    New-Item -ItemType Directory "$mockDir\pf (x)", "$root\x86_64" | Out-Null
    $env:ProgramFiles = "$mockDir\pf (x)"; $env:ProgramW6432 = "$mockDir\pf (x)"; $env:MOCK_DIR = $mockDir
    foreach ($f in 'goodbyedpi.exe', 'WinDivert.dll', 'WinDivert64.sys') { Save "$root\x86_64\$f" "v1 $f" }

    # The fake keeps an "exists" file. A deleted service lingers for one query.
    Save "$mockDir\mock.cmd" @'
@echo off
>>"%MOCK_DIR%\sc.log" echo %*
if "%~1"=="create" goto create
if "%~1"=="delete" goto delete
if "%~1"=="query" goto query
if "%~1"=="start" if exist "%MOCK_DIR%\failstart" exit /b 1053
exit /b 0
:create
if exist "%MOCK_DIR%\exists" exit /b 1072
echo x>"%MOCK_DIR%\exists"
exit /b 0
:delete
if not exist "%MOCK_DIR%\exists" exit /b 1060
echo x>"%MOCK_DIR%\deleting"
exit /b 0
:query
if not exist "%MOCK_DIR%\exists" exit /b 1060
if exist "%MOCK_DIR%\deleting" (
    del "%MOCK_DIR%\deleting" "%MOCK_DIR%\exists"
    exit /b 0
)
echo STATE : 4 RUNNING
exit /b 0
'@
    $scLine = 'set SC="%SystemRoot%\System32\sc.exe"'
    $mock = 'set SC=call "%MOCK_DIR%\mock.cmd"'
    $install = Edit (Get-Content "$repo\windows\_service_install.cmd" -Raw) $scLine $mock
    $install = Edit $install '"%SYS%\reg.exe" query "HKU\S-1-5-19" >nul 2>&1' 'if exist "%MOCK_DIR%\notadmin" (call) else (call )'
    $install = Edit $install 'call :sleep 4' 'rem'
    Save "$root\_service_install.cmd" $install
    Save "$root\service_remove.cmd" (Edit (Get-Content "$repo\windows\service_remove.cmd" -Raw) $scLine $mock)
    if ((Get-Content "$root\_service_install.cmd", "$root\service_remove.cmd" -Raw) -match 'sc\.exe') { throw 'real sc.exe left' }

    $yandex = '--dns-addr 77.88.8.8 --dns-port 1253 --dnsv6-addr 2a02:6b8::feed:0ff --dnsv6-port 1253'
    $expected = [ordered]@{
        ''                           = "-5 --set-ttl 5 $yandex"
        '_alternative_superonline'   = '--set-ttl 3'
        '_alternative2_superonline'  = '-5'
        '_alternative3_superonline'  = "--set-ttl 3 $yandex"
        '_alternative4_superonline'  = "-5 $yandex"
        '_alternative5_superonline'  = "-9 $yandex"
        '_alternative6_superonline'  = '-9'
    }
    # Each one replaces the previous service, as when switching methods.
    foreach ($suffix in $expected.Keys) {
        $name = "service_install_dnsredir_turkey$suffix.cmd"
        Save "$root\$name" (Get-Content "$repo\windows\$name" -Raw)
        $r = Run $name
        Check ($r.Code -eq 0) "$name failed" $r
        $want = 'binPath= "\"' + "$dest\x86_64\goodbyedpi.exe" + '\" ' + $expected[$suffix] + '" start= auto'
        Check $r.Calls.Contains($want) "$name wrong binPath, expected $want" $r
        # One-shot script must use the same options.
        $oneshot = Get-Content "$repo\windows\turkey_dnsredir$suffix.cmd" -Raw
        Check ($oneshot -match ('goodbyedpi\.exe ' + [regex]::Escape($expected[$suffix]) + '\s')) "turkey_dnsredir$suffix differs" $r
    }
    Check ((Get-Content -LiteralPath "$dest\x86_64\goodbyedpi.exe" -Raw).StartsWith('v1')) 'not copied' $r

    # A newer exe replaces the installed one.
    Save "$root\x86_64\goodbyedpi.exe" 'v2'
    $r = Run 'service_install_dnsredir_turkey.cmd'
    Check ($r.Code -eq 0 -and (Get-Content -LiteralPath "$dest\x86_64\goodbyedpi.exe" -Raw).StartsWith('v2')) 'not updated' $r

    # Failures are reported, not hidden.
    Save "$mockDir\failstart" 'x'
    $r = Run 'service_install_dnsredir_turkey.cmd'
    Check ($r.Code -eq 1) 'start failure hidden' $r
    Remove-Item -LiteralPath "$mockDir\failstart"
    Save "$mockDir\notadmin" 'x'
    $r = Run 'service_install_dnsredir_turkey.cmd'
    Check ($r.Code -eq 1 -and $r.Calls -eq '') 'must not touch the service without admin rights' $r
    Remove-Item -LiteralPath "$mockDir\notadmin"
    Rename-Item -LiteralPath "$root\x86_64\WinDivert64.sys" 'gone.sys'
    $r = Run 'service_install_dnsredir_turkey.cmd'
    Check ($r.Code -eq 1 -and $r.Calls -eq '') 'must keep the old service when a file is missing' $r

    $r = Run 'service_remove.cmd'
    Check ($r.Code -eq 0 -and -not (Test-Path -LiteralPath $dest)) 'files left after removal' $r
    # A ZIP extracted to the install folder itself must keep its files.
    New-Item -ItemType Directory "$dest\x86_64" | Out-Null
    Copy-Item -LiteralPath "$root\service_remove.cmd" $dest
    Save "$dest\x86_64\goodbyedpi.exe" 'v2'
    $r = Run 'service_remove.cmd' $dest
    Check (Test-Path -LiteralPath "$dest\x86_64\goodbyedpi.exe") 'package files deleted' $r
    $r = Run 'service_remove.cmd'
    Check ($r.Code -eq 0) 'second removal failed' $r
    Write-Output 'service install tests passed'
    exit 0
} finally {
    foreach ($n in $saved.Keys) { [Environment]::SetEnvironmentVariable($n, $saved[$n]) }
    foreach ($d in $root, $mockDir) { if (Test-Path -LiteralPath $d) { Remove-Item -LiteralPath $d -Recurse -Force } }
}
