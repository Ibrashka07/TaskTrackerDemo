# Run from a native Windows shell with the compiler environment for this Qt kit.
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)][string]$QtBin,
    [string]$BuildDir = '',
    [string]$OutputDir = '',
    [string]$CMake = 'cmake'
)

$ErrorActionPreference = 'Stop'
if ($env:OS -ne 'Windows_NT') { throw 'Run this deployment script on Windows.' }

$root = Split-Path -Parent $PSScriptRoot
if (-not $BuildDir) { $BuildDir = Join-Path $root 'build/cmake-release' }
if (-not $OutputDir) { $OutputDir = Join-Path $root 'dist/windows' }
$QtBin = (Resolve-Path -LiteralPath $QtBin).Path
$BuildDir = (Resolve-Path -LiteralPath $BuildDir).Path
$OutputDir = [IO.Path]::GetFullPath($OutputDir)
$tool = Join-Path $QtBin 'windeployqt.exe'
if (-not (Test-Path -LiteralPath $tool -PathType Leaf)) { throw "Missing $tool" }
if (Test-Path -LiteralPath $OutputDir) { throw "Output already exists: $OutputDir. Use a fresh directory." }

$parent = Split-Path -Parent $OutputDir
New-Item -ItemType Directory -Force -Path $parent | Out-Null
$staging = Join-Path $parent ('.windows-staging-' + [Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $staging | Out-Null
$oldPath = $env:PATH
try {
    $env:PATH = "$QtBin;$oldPath"
    & $CMake --build $BuildDir --config Release
    if ($LASTEXITCODE -ne 0) { throw 'Release build failed.' }
    & $CMake --install $BuildDir --config Release --prefix $staging
    if ($LASTEXITCODE -ne 0) { throw 'Installation into staging failed.' }

    $exe = Join-Path $staging 'TaskTrackerDemo.exe'
    if (-not (Test-Path -LiteralPath $exe -PathType Leaf)) { throw 'Expected TaskTrackerDemo.exe is missing.' }

    # The same Qt 6.11 kit must be used for compilation and dependency collection.
    & $tool --release --dir $staging --include-plugins qsqlite --add-plugin-types tls $exe
    if ($LASTEXITCODE -ne 0) { throw 'windeployqt failed.' }
    foreach ($file in @('Qt6Core.dll', 'Qt6Sql.dll', 'platforms/qwindows.dll', 'sqldrivers/qsqlite.dll')) {
        if (-not (Test-Path -LiteralPath (Join-Path $staging $file) -PathType Leaf)) {
            throw "Deployment is incomplete: missing $file."
        }
    }

    Move-Item -LiteralPath $staging -Destination $OutputDir
    Write-Output "Windows package: $OutputDir"
} finally {
    $env:PATH = $oldPath
    if (Test-Path -LiteralPath $staging) {
        Remove-Item -LiteralPath $staging -Force -Recurse
    }
}
