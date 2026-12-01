param([switch]$CoreOnly, [switch]$Package, [string]$BuildDirectory='build')
$ErrorActionPreference = 'Stop'
Set-Location -LiteralPath $PSScriptRoot
$compiler = Get-ChildItem -Path '.tools/llvm-mingw-*/bin/x86_64-w64-mingw32-clang++.exe' -ErrorAction SilentlyContinue | Select-Object -First 1
$cmake = Get-ChildItem -Path '.tools/cmake/cmake-*/bin/cmake.exe' -ErrorAction SilentlyContinue | Select-Object -First 1
if (-not $compiler -or -not $cmake) { throw 'Portable toolchain missing. See README for Visual Studio and portable build instructions.' }
$env:PATH = $compiler.DirectoryName + ';' + $cmake.DirectoryName + ';' + (Join-Path $PSScriptRoot '.tools/ninja') + ';' + $env:PATH
$app = if ($CoreOnly) { 'OFF' } else { 'ON' }
& $cmake.FullName -S . -B $BuildDirectory -G Ninja '-DCMAKE_BUILD_TYPE=Release' ('-DCMAKE_CXX_COMPILER=' + $compiler.FullName) ('-DMOUSEPEN_BUILD_APP=' + $app)
if ($LASTEXITCODE -ne 0) { throw 'CMake configuration failed' }
& $cmake.FullName --build $BuildDirectory --parallel 4
if ($LASTEXITCODE -ne 0) { throw 'Compilation failed' }
& (Join-Path $cmake.DirectoryName 'ctest.exe') --test-dir $BuildDirectory --output-on-failure
if ($LASTEXITCODE -ne 0) { throw 'Tests failed' }
if ($Package) {
    $releaseFolder='dist/MousePen-5.4.0'
    New-Item -ItemType Directory -Force -Path $releaseFolder | Out-Null
    Copy-Item -LiteralPath (Join-Path $BuildDirectory 'MousePen.exe'),'README.md' -Destination $releaseFolder -Force
    Copy-Item -LiteralPath 'docs' -Destination $releaseFolder -Recurse -Force
    Compress-Archive -Path "$releaseFolder/MousePen.exe","$releaseFolder/README.md","$releaseFolder/docs" -DestinationPath 'dist/MousePen-5.4.0-Windows-x64.zip' -Force
}
