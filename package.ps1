# Release only known files. Never collect a game directory or the entire build tree.
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.IO.Compression.FileSystem
$files = [ordered]@{
    'Data/plugins/PathfindingFix.asi' = 'dist\PathfindingFix.asi'
    'Data/PathfindingFix.ini'         = 'config\PathfindingFix.ini'
    'config/winmm.ini'               = 'config\winmm.ini'
    'README.md'                      = 'README.md'
    'docs/diagnostics.md'            = 'docs\diagnostics.md'
    'docs/build.md'                  = 'docs\build.md'
    'LICENSE'                        = 'LICENSE'
}
foreach ($relative in $files.Values) {
    if (!(Test-Path -LiteralPath (Join-Path $PSScriptRoot $relative) -PathType Leaf)) {
        throw "Missing $relative. Run build.cmd first."
    }
}
$out = Join-Path $PSScriptRoot 'release'
[void][IO.Directory]::CreateDirectory($out)
$zip = Join-Path $out 'RA3-PathfindingFix-v1.4-win32.zip'
$temporary = Join-Path $out ([IO.Path]::GetRandomFileName())
try {
    $archive = [IO.Compression.ZipFile]::Open($temporary, [IO.Compression.ZipArchiveMode]::Create)
    try {
        foreach ($entry in $files.GetEnumerator()) {
            [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile(
                $archive, (Join-Path $PSScriptRoot $entry.Value), $entry.Key)
        }
    } finally {
        $archive.Dispose()
    }
    Move-Item -LiteralPath $temporary -Destination $zip -Force
    Get-FileHash -LiteralPath $zip -Algorithm SHA256
} finally {
    if (Test-Path -LiteralPath $temporary) { Remove-Item -LiteralPath $temporary }
}
