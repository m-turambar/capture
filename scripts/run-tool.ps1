$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$config = if ($args.Count -gt 0) { $args[0] } else { 'Debug' }
$exe = Join-Path $root "build\tool\$config\tool.exe"

# Build if the exe is missing or any source is newer than it.
$stale = -not (Test-Path $exe)
if (-not $stale) {
    $t = (Get-Item $exe).LastWriteTime
    $stale = [bool](Get-ChildItem $root -Recurse -File -Include *.cpp,*.h,CMakeLists.txt |
        Where-Object { $_.FullName -notmatch '\\build\\' -and $_.LastWriteTime -gt $t } |
        Select-Object -First 1)
}
if ($stale) {
    cmake -S $root -B (Join-Path $root 'build')
    cmake --build (Join-Path $root 'build') --config $config
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}
& $exe
