$ErrorActionPreference = 'Stop'
$source = Get-Content "$PSScriptRoot/../windows/service_remove.cmd" -Raw
$sc = '"%SystemRoot%\System32\sc.exe"'
$file = Join-Path ([IO.Path]::GetTempPath()) "remove-$([guid]::NewGuid()).cmd"

try {
    foreach ($case in @(
        @(0, 0, 0, $true),
        @(1062, 0, 0, $true),
        @(1060, 5, 0, $false),
        @(1072, 5, 0, $false),
        @(5, 0, 5, $false),
        @(1051, 0, 1051, $false),
        @(0, 5, 5, $true),
        @(0, 1072, 0, $true),
        @(0, 1060, 0, $true)
    )) {
        $stop, $delete, $expected, $shouldDelete = $case
        # Replace both system calls before executing the temporary copy.
        $script = $source.Replace("$sc stop GoodbyeDPI", "echo STOP& call :mock $stop")
        $script = $script.Replace("$sc delete GoodbyeDPI", "echo DELETE& call :mock $delete")
        if ($script -match 'sc\.exe|WinDivert' -or $script -notmatch 'call :mock') {
            throw 'Unexpected service command'
        }
        $script = $script.Replace('pause', 'rem pause') + "`r`n:mock`r`nexit /b %1`r`n"
        [IO.File]::WriteAllText($file, $script.Replace("`r`n", "`n").Replace("`n", "`r`n"), [Text.Encoding]::ASCII)
        $output = & $env:ComSpec /d /c "call `"$file`""
        if ($LASTEXITCODE -ne $expected -or $output -notcontains 'STOP' -or
            ($output -contains 'DELETE') -ne $shouldDelete) {
            throw "Unexpected result for stop=$stop delete=$delete exit=$LASTEXITCODE output=$output"
        }
    }
    Write-Output '9 service removal cases passed'
    exit 0
} finally {
    if (Test-Path -LiteralPath $file) { Remove-Item -LiteralPath $file }
}
