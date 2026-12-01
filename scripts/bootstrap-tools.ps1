$ErrorActionPreference = 'Stop'
Set-Location -LiteralPath (Split-Path -Parent $PSScriptRoot)
New-Item -ItemType Directory -Force -Path '.tools' | Out-Null
$packages = @(
    @{Name='llvm'; Url='https://github.com/mstorsjo/llvm-mingw/releases/download/20261117/llvm-mingw-20261117-ucrt-x86_64.zip'; Sha='4d002e330a0f703625aa5ccbc37e96f8f824413e163bfc7336774aabd2c3a412'; Destination='.tools'},
    @{Name='cmake'; Url='https://github.com/Kitware/CMake/releases/download/v4.5.1/cmake-4.5.1-windows-x86_64.zip'; Sha='bfe6eadb245dc8213e0d3feea316b520cb2aae92f5667ffd76059ba6b05c430c'; Destination='.tools/cmake'},
    @{Name='ninja'; Url='https://github.com/ninja-build/ninja/releases/download/v1.13.2/ninja-win.zip'; Sha='07fc8261b42b20e71d1720b39068c2e14ffcee6396b76fb7a795fb460b78dc65'; Destination='.tools/ninja'}
)
foreach ($package in $packages) {
    $archive = Join-Path '.tools' ($package.Name + '.zip')
    if (-not (Test-Path -LiteralPath $archive)) {
        & curl.exe -L --fail --silent --show-error $package.Url -o $archive
        if ($LASTEXITCODE -ne 0) { throw ('Download failed: ' + $package.Name) }
    }
    if ((Get-FileHash -LiteralPath $archive -Algorithm SHA256).Hash.ToLower() -ne $package.Sha) {
        throw ('Checksum mismatch: ' + $package.Name)
    }
    Expand-Archive -LiteralPath $archive -DestinationPath $package.Destination -Force
}
Write-Output 'Portable build tools are ready. Run .\build.ps1.'
