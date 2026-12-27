param([string]$Archive)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.IO.Compression.FileSystem
$root = Split-Path -Parent $PSScriptRoot
$version = (Get-Content -LiteralPath (Join-Path $root 'VERSION') -Raw).Trim()
if ($version -notmatch '^[0-9]+\.[0-9]+\.[0-9]+$') { throw 'Invalid VERSION' }
$name = "RebootGuard-$version-windows-x64"
if (!$Archive) { $Archive = Join-Path $root "dist\$name.zip" }
$Archive = (Get-Item -LiteralPath $Archive).FullName
$zipHash = (Get-FileHash -LiteralPath $Archive -Algorithm SHA256).Hash.ToLowerInvariant()
if ([IO.File]::ReadAllText("$Archive.sha256") -cne "$zipHash  $name.zip`n") { throw 'ZIP checksum mismatch' }

# Verify bytes against the current build and checkout, without extracting or launching anything.
$exe = Join-Path $root 'build\RebootGuard.exe'
$fileVersion = [Diagnostics.FileVersionInfo]::GetVersionInfo($exe).FileVersion
if ($fileVersion -notin @($version, "$version.0")) { throw "EXE version '$fileVersion' does not match VERSION '$version'." }
$files = @('RebootGuard.exe','install.ps1','VERSION','README.md','README.en.md','assets/preview.png','assets/menu.png','docs/IMPLEMENTATION.md')
$zip = [IO.Compression.ZipFile]::OpenRead($Archive)
try {
    if ($zip.Entries.Count -ne ($files.Count + 1)) { throw 'Unexpected ZIP entry count' }
    $expected = foreach ($file in $files) {
        $entry = $zip.GetEntry("$name/$file")
        if (!$entry) { throw "Missing ZIP entry: $file" }
        $stream = $entry.Open()
        try { $hash = (Get-FileHash -InputStream $stream -Algorithm SHA256).Hash } finally { $stream.Dispose() }
        $source = if ($file -eq 'RebootGuard.exe') { $exe } else { Join-Path $root $file }
        if ($hash -ne (Get-FileHash -LiteralPath $source -Algorithm SHA256).Hash) { throw "Content mismatch: $file" }
        "$($hash.ToLowerInvariant())  $file"
    }
    $entry = $zip.GetEntry("$name/SHA256SUMS.txt")
    if (!$entry) { throw 'Missing internal SHA256SUMS.txt' }
    $reader = [IO.StreamReader]::new($entry.Open())
    try { $manifest = $reader.ReadToEnd() } finally { $reader.Dispose() }
    if ($manifest -cne (($expected -join "`n") + "`n")) { throw 'Internal SHA-256 manifest mismatch' }
} finally { $zip.Dispose() }
Write-Host "Package verification: PASS ($name, version, file list, SHA-256)"
