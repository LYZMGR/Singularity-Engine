[CmdletBinding()]
param(
    [ValidateSet('Debug', 'Release', 'Both')]
    [string]$Config = 'Release',
    [ValidateSet('None', 'Hardware', 'Warp', 'Both')]
    [string]$Graphics = 'None',
    [switch]$Package
)

$ErrorActionPreference = 'Stop'
if ($Package -and $Config -eq 'Debug') { throw 'Packaging requires -Config Release or Both' }
$root = Split-Path -Parent $PSScriptRoot
$build = Join-Path $root 'out/build'
$vswhere = Join-Path ([Environment]::GetFolderPath('ProgramFilesX86')) 'Microsoft Visual Studio/Installer/vswhere.exe'
if (Test-Path -LiteralPath $vswhere) {
    $cmake = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -find 'Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe' |
        Select-Object -First 1
}
if (!$cmake) {
    $cmake = (Get-Command cmake.exe -ErrorAction Stop).Source
}
$ctest = Join-Path (Split-Path $cmake) 'ctest.exe'

& $cmake -S $root -B $build -A x64 -DBUILD_TESTING=ON
if ($LASTEXITCODE) { throw "CMake configure failed ($LASTEXITCODE)" }
$configs = if ($Config -eq 'Both') { 'Debug', 'Release' } else { $Config }
$labels = switch ($Graphics) {
    'None' { '^core$' }
    'Both' { '^(core|graphics)$' }
    default { '^(core|' + $Graphics.ToLowerInvariant() + ')$' }
}
foreach ($name in $configs) {
    & $cmake --build $build --config $name --parallel
    if ($LASTEXITCODE) { throw "$name build failed ($LASTEXITCODE)" }
    $evidence = Join-Path $build "evidence/$name"
    New-Item -ItemType Directory -Path $evidence -Force | Out-Null
    & $ctest --test-dir $build -C $name -L $labels --output-on-failure --no-tests=error --output-junit "$evidence/results-$Graphics.xml"
    if ($LASTEXITCODE) { throw "$name tests failed ($LASTEXITCODE)" }
}

if ($Package) {
    $archive = Join-Path $build 'Singularity-Sandbox-win64.zip'
    Push-Location -LiteralPath (Join-Path $build 'Release')
    try {
        Copy-Item -LiteralPath (Join-Path $root 'third_party/cgltf/NOTICE.txt') -Destination THIRD_PARTY_NOTICES.txt
        # Explicit files only. Never package logs, captures or unrelated models from the build tree.
        & $cmake -E tar cf $archive --format=zip -- sandbox.exe assets/orbit.glb THIRD_PARTY_NOTICES.txt
        if ($LASTEXITCODE) { throw "Package failed ($LASTEXITCODE)" }
        Write-Host "Created $archive"
    } finally {
        Pop-Location
    }
}
