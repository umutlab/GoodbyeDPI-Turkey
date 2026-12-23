# Installs the REAL service with the REAL WinDivert driver, checks it and
# removes it again. Needs administrator rights; meant for the CI runner only.
# Usage: windows_e2e.ps1 <folder with the .cmd files and x86_64\>
param([Parameter(Mandatory)][string]$Package)
$ErrorActionPreference = 'Stop'
if (-not $env:CI) { throw 'This test replaces the GoodbyeDPI service. Run it in CI only.' }
$installed = "$env:ProgramFiles\GoodbyeDPI-Turkey\x86_64\goodbyedpi.exe"
$exe = "$Package\x86_64\goodbyedpi.exe"

function Run($name, $expected = 0) {
    $out = & $env:ComSpec /d /c "call `"$Package\$name`" <nul" 2>&1 | Out-String
    if ($LASTEXITCODE -ne $expected) { throw "$name exit=$LASTEXITCODE`n$out" }
}
function Get-Exe { (Get-CimInstance Win32_Service -Filter "Name='GoodbyeDPI'") }
function Test-Network {
    # The queries go to another resolver: the reply must look like it came from it.
    $a = Resolve-DnsName example.com -Type A -Server 1.1.1.1 -DnsOnly
    if (-not ($a | Where-Object IPAddress)) { throw 'DNS lookup failed' }
    foreach ($url in 'https://example.com/', 'http://example.com/') {
        $code = & curl.exe -s -o NUL -w '%{http_code}' --max-time 20 --retry 2 $url
        if ($code -ne '200') { throw "$url returned $code" }
    }
}

# Every option set used by the scripts must give a filter the driver accepts.
$y = '--dns-addr 77.88.8.8 --dns-port 1253 --dnsv6-addr 2a02:6b8::feed:0ff --dnsv6-port 1253'
foreach ($a in "-5 --set-ttl 5 $y", '--set-ttl 3', '-5', "--set-ttl 3 $y", "-5 $y", "-9 $y", '-9',
               '-1', '-k 2', '-9 -w --port 8080', '-p --ip-id 100 --ip-id 200') {
    $p = Start-Process $exe "$a --debug-exit" -PassThru -Wait -NoNewWindow
    if ($p.ExitCode -ne 0) { throw "options '$a' exit $($p.ExitCode)" }
}
$p = Start-Process $exe '--dns-addr 1.1.1.1 --dns-port abc' -PassThru -Wait -NoNewWindow
if ($p.ExitCode -eq 0) { throw 'bad option accepted' }
Write-Output 'options ok'

Test-Network
Run 'service_install_dnsredir_turkey.cmd'
if ((Get-Service GoodbyeDPI).Status -ne 'Running') { throw 'not running' }
if ((Get-Exe).PathName -notlike "`"$installed`" -5 --set-ttl 5*") { throw "path: $((Get-Exe).PathName)" }
Test-Network
Write-Output 'install ok'

# A standard user must not be able to change what LocalSystem runs.
$write = [Security.AccessControl.FileSystemRights]'Write, Delete, ChangePermissions, TakeOwnership'
$users = 'S-1-5-32-545', 'S-1-5-11', 'S-1-1-0', 'S-1-5-4'
foreach ($path in (Split-Path $installed), $installed) {
    foreach ($rule in (Get-Acl $path).GetAccessRules($true, $true, [Security.Principal.SecurityIdentifier])) {
        if ($rule.IdentityReference.Value -in $users -and $rule.AccessControlType -eq 'Allow' -and
            ($rule.FileSystemRights -band $write)) { throw "$path writable by $($rule.IdentityReference)" }
    }
}
Write-Output 'permissions ok'

# Windows restarts it after a crash.
$old = (Get-Exe).ProcessId
Stop-Process -Id $old -Force
$deadline = (Get-Date).AddSeconds(30)
do { Start-Sleep 1; $new = (Get-Exe).ProcessId } until (($new -and $new -ne $old) -or (Get-Date) -gt $deadline)
if (-not $new -or $new -eq $old) { throw 'not restarted after a crash' }
Write-Output 'restart ok'

# A normal stop is clean and does not trigger a restart.
Stop-Service GoodbyeDPI
if ((Get-Exe).ExitCode -ne 0) { throw "stop exit code $((Get-Exe).ExitCode)" }
Start-Sleep 7
if ((Get-Service GoodbyeDPI).Status -ne 'Stopped') { throw 'restarted after a normal stop' }
Start-Service GoodbyeDPI
Write-Output 'stop ok'

# Switch methods while the service is running.
# Alternatives 5 and 6 (-9) are not used here: their wrong-checksum packets make
# some servers stall now and then, which failed this test at random.
Run 'service_install_dnsredir_turkey_alternative4_superonline.cmd'
if ((Get-Exe).PathName -notlike '*" -5 --dns-addr*') { throw "path: $((Get-Exe).PathName)" }
Test-Network
Run 'service_install_dnsredir_turkey_alternative2_superonline.cmd'
if ((Get-Exe).PathName -notlike '*" -5') { throw "path: $((Get-Exe).PathName)" }
Test-Network
Write-Output 'switch ok'

Run 'service_remove.cmd'
if (Get-Service GoodbyeDPI -ErrorAction SilentlyContinue) { throw 'service still there' }
if (Test-Path $installed) { throw 'exe still there' }
Test-Network
Write-Output 'end-to-end test passed'
exit 0
