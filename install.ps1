[CmdletBinding(SupportsShouldProcess)]
param()
$ErrorActionPreference = 'Stop'

function Install-RebootGuardFiles($Source, $AppDir, $DesktopDir, $StartupDir) {
    $installed = Join-Path $AppDir 'RebootGuard.exe'
    $links = @((Join-Path $DesktopDir '重启保护.lnk'), (Join-Path $StartupDir '重启保护.lnk'))
    foreach ($target in @($installed) + $links) {
        if (Test-Path -LiteralPath $target) { throw "Refusing to overwrite existing file: $target. See README for manual updates." }
    }
    $shell = New-Object -ComObject WScript.Shell
    $created = @{}
    $hash = (Get-FileHash -LiteralPath $Source).Hash
    try {
        [void][IO.Directory]::CreateDirectory($AppDir)
        [IO.File]::Copy($Source, $installed, $false)
        $created[$installed] = $hash
        if ((Get-FileHash -LiteralPath $installed).Hash -ne $hash) { throw 'Installed EXE hash mismatch' }
        foreach ($path in $links) {
            $tmp = Join-Path $AppDir ("{0}.lnk" -f [guid]::NewGuid())
            try {
                $link = $shell.CreateShortcut($tmp)
                $link.TargetPath = $installed
                $link.WorkingDirectory = $AppDir
                $link.IconLocation = "$installed,0"
                # Use a locale-independent marker for the WScript.Shell installer.
                $link.Description = 'RebootGuard - Manage restart protection from the tray'
                $link.Save()
                if ($shell.CreateShortcut($tmp).TargetPath -ne $installed) { throw 'Shortcut verification failed' }
                $linkHash = (Get-FileHash -LiteralPath $tmp).Hash
                [IO.File]::Copy($tmp, $path, $false)
                $created[$path] = $linkHash
            } finally { [IO.File]::Delete($tmp) }
        }
    } catch {
        # Only undo files created by this attempt, and leave later edits alone.
        foreach ($file in $created.Keys) {
            try {
                if ((Get-FileHash -LiteralPath $file).Hash -eq $created[$file]) { [IO.File]::Delete($file) }
            } catch { Write-Warning "Could not roll back $file" }
        }
        throw
    }
    return $installed
}

# Tests dot-source only the copy routine and supply temporary folders.
if ($MyInvocation.InvocationName -eq '.') { return }
$built = Join-Path $PSScriptRoot 'RebootGuard.exe'
if (!(Test-Path -LiteralPath $built)) { $built = Join-Path $PSScriptRoot 'build\RebootGuard.exe' }
if (!(Test-Path -LiteralPath $built)) { throw 'Build the application first, or extract the release ZIP before installing.' }
$appDir = Join-Path ([Environment]::GetFolderPath('LocalApplicationData')) 'RebootGuard'
if (!$PSCmdlet.ShouldProcess($appDir, 'Install RebootGuard, create current-user desktop/startup shortcuts, and launch protection')) { return }
$installed = Install-RebootGuardFiles $built $appDir ([Environment]::GetFolderPath('Desktop')) ([Environment]::GetFolderPath('Startup'))
Start-Process -FilePath $installed -WindowStyle Hidden
Write-Host "Installed: $installed"
Write-Host 'Windows Update and power policies were not changed. Check the tray icon for protection status.'
