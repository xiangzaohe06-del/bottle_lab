param(
    [Parameter(Mandatory=$true)][string]$QtPrefix,
    [Parameter(Mandatory=$true)][string]$CompilerBin,
    [string]$BuildDir = "$PSScriptRoot/build"
)
$ErrorActionPreference = 'Stop'
$env:PATH = "$CompilerBin;$QtPrefix/bin;" + $env:PATH
cmake -S "$PSScriptRoot/cpp" -B $BuildDir -G Ninja -DCMAKE_BUILD_TYPE=Release "-DCMAKE_PREFIX_PATH=$QtPrefix" "-DCMAKE_CXX_COMPILER=$CompilerBin/g++.exe"
if ($LASTEXITCODE -ne 0) { throw 'CMake configuration failed' }
cmake --build $BuildDir --parallel 4
if ($LASTEXITCODE -ne 0) { throw 'C++ build failed' }
$deployDir = Join-Path $PSScriptRoot 'bin'
New-Item -ItemType Directory -Force -Path $deployDir | Out-Null
Copy-Item -LiteralPath "$BuildDir/BottleLab.exe" -Destination "$deployDir/BottleLabClassroom.exe" -Force
Copy-Item -LiteralPath "$BuildDir/BottleLabTests.exe" -Destination $deployDir -Force
& "$QtPrefix/bin/windeployqt.exe" --release --no-translations --no-opengl-sw --no-compiler-runtime "$deployDir/BottleLabClassroom.exe"
if ($LASTEXITCODE -ne 0) { throw 'Qt deployment failed' }
Copy-Item -LiteralPath "$QtPrefix/bin/Qt6Test.dll" -Destination $deployDir -Force
Copy-Item -LiteralPath "$QtPrefix/plugins/platforms/qoffscreen.dll" -Destination "$deployDir/platforms" -Force
foreach ($dll in @('libstdc++-6.dll','libgcc_s_seh-1.dll','libwinpthread-1.dll')) {
    $target = Join-Path $deployDir $dll
    if (-not (Test-Path -LiteralPath $target) -or (Get-FileHash -LiteralPath "$CompilerBin/$dll").Hash -ne (Get-FileHash -LiteralPath $target).Hash) {
        Copy-Item -LiteralPath "$CompilerBin/$dll" -Destination $deployDir -Force
    }
}
Write-Output "C++ classroom executable ready: $deployDir/BottleLabClassroom.exe"
