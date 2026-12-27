param([switch]$NativeTests)
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
$version = (Get-Content -LiteralPath (Join-Path $root 'VERSION') -Raw).Trim()
if ($version -notmatch '^[0-9]+\.[0-9]+\.[0-9]+$') { throw 'Invalid VERSION' }
$dist = Join-Path $root 'dist'
$name = "RebootGuard-$version-windows-x64"
$archive = Join-Path $dist "$name.zip"
if ((Test-Path -LiteralPath $archive) -or (Test-Path -LiteralPath "$archive.sha256")) {
    throw "Release files for $version already exist. Refusing to overwrite them."
}

# Always compile from this checkout and run the unit tests before packaging.
& (Join-Path $root 'build.ps1') -NativeTests:$NativeTests
Add-Type -AssemblyName System.IO.Compression.FileSystem
[void][IO.Directory]::CreateDirectory($dist)
$temporary = Join-Path $dist ('.' + [guid]::NewGuid().ToString('N') + '.zip')
try {
    $zip = [IO.Compression.ZipFile]::Open($temporary, 'Create')
    try {
        $manifest = foreach ($file in @('RebootGuard.exe','install.ps1','VERSION','README.md','README.en.md','assets/preview.png','assets/menu.png','docs/IMPLEMENTATION.md')) {
            $source = if ($file -eq 'RebootGuard.exe') { Join-Path $root 'build\RebootGuard.exe' } else { Join-Path $root $file }
            [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip, $source, "$name/$file")
            $hash = (Get-FileHash -LiteralPath $source -Algorithm SHA256).Hash.ToLowerInvariant()
            "$hash  $file"
        }
        $entry = $zip.CreateEntry("$name/SHA256SUMS.txt")
        $writer = [IO.StreamWriter]::new($entry.Open(), [Text.Encoding]::ASCII)
        try { $writer.Write(($manifest -join "`n") + "`n") } finally { $writer.Dispose() }
    } finally { $zip.Dispose() }

    $zipHash = (Get-FileHash -LiteralPath $temporary -Algorithm SHA256).Hash.ToLowerInvariant()
    [IO.File]::WriteAllText("$temporary.sha256", "$zipHash  $name.zip`n", [Text.Encoding]::ASCII)
    & (Join-Path $root 'tests\package-tests.ps1') -Archive $temporary

    # File.Move refuses to overwrite a concurrent release. Undo only our own move on failure.
    [IO.File]::Move($temporary, $archive)
    try { [IO.File]::Move("$temporary.sha256", "$archive.sha256") }
    catch { [IO.File]::Delete($archive); throw }
} finally {
    [IO.File]::Delete($temporary)
    [IO.File]::Delete("$temporary.sha256")
}
Get-Item -LiteralPath $archive, "$archive.sha256" | Select-Object Name,Length
