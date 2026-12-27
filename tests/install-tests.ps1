$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
. (Join-Path $root 'install.ps1')
$source = Join-Path $root 'build\RebootGuard.exe'
$sandbox = Join-Path $root "build\install-test-$([guid]::NewGuid())"
$app = Join-Path $sandbox 'app'
$desk = Join-Path $sandbox 'desktop'
$startup = Join-Path $sandbox 'startup'
$exe = Join-Path $app 'RebootGuard.exe'
$desktopLink = Join-Path $desk '重启保护.lnk'
$startupLink = Join-Path $startup '重启保护.lnk'
[void][IO.Directory]::CreateDirectory($desk)
try {
    # Fail the second link copy and check that the first link and EXE are rolled back.
    $failed = $false
    try { Install-RebootGuardFiles $source $app $desk $startup }
    catch { $failed = $_.Exception.GetBaseException() -is [IO.DirectoryNotFoundException] }
    if (!$failed -or (Test-Path -LiteralPath $exe) -or (Test-Path -LiteralPath $desktopLink)) { throw 'Rollback check failed' }

    [void][IO.Directory]::CreateDirectory($startup)
    [IO.File]::WriteAllText($startupLink, 'existing')
    $failed = $false
    try { Install-RebootGuardFiles $source $app $desk $startup }
    catch { $failed = $_.Exception.Message -like 'Refusing to overwrite*' }
    if (!$failed -or [IO.File]::ReadAllText($startupLink) -ne 'existing') { throw 'Existing shortcut was not preserved' }
    [IO.File]::Delete($startupLink)

    $installed = Install-RebootGuardFiles $source $app $desk $startup
    if ($installed -ne $exe -or (Get-FileHash -LiteralPath $exe).Hash -ne (Get-FileHash -LiteralPath $source).Hash) { throw 'Copy check failed' }
    $inspect = Join-Path $root 'build\startup-tests.exe'
    foreach ($file in @($desktopLink, $startupLink)) {
        if (!(Test-Path -LiteralPath $file -PathType Leaf)) { throw 'Installed shortcut missing' }
        & $inspect --inspect $file $exe
        if ($LASTEXITCODE -ne 0) { throw 'Shortcut does not match the installed EXE and description' }
    }
    Write-Host 'Isolated install, conflict, rollback and retry: PASS'
} finally {
    foreach ($file in @($desktopLink, $startupLink, $exe)) {
        if (Test-Path -LiteralPath $file) { [IO.File]::Delete($file) }
    }
    foreach ($folder in @($app, $desk, $startup, $sandbox)) {
        if (Test-Path -LiteralPath $folder) { [IO.Directory]::Delete($folder) }
    }
}
