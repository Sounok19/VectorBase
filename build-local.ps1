$ErrorActionPreference = 'Stop'
$tools = Join-Path $PSScriptRoot '../../work'
$compiler = Get-ChildItem "$tools/llvm-*/bin/clang++.exe" -ErrorAction SilentlyContinue | Select-Object -First 1
if (!$compiler) { throw 'Portable compiler missing. See README for a standard CMake build.' }
$originalPath = $env:Path
Push-Location $PSScriptRoot
try {
    $env:Path = "$($compiler.DirectoryName);$((Resolve-Path $tools).Path);$env:Path"
    cmake -S . -B ../../work/vb-build -G Ninja -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_BUILD_TYPE=Release -DCMAKE_EXE_LINKER_FLAGS=-static
    if ($LASTEXITCODE) { throw 'Configure failed' }
    cmake --build ../../work/vb-build
    if ($LASTEXITCODE) { throw 'Build failed' }
    ctest --test-dir ../../work/vb-build -V
    if ($LASTEXITCODE) { throw 'Tests failed' }
    Copy-Item ../../work/vb-build/embedding_worker.exe ./embedding_worker.exe -Force
    Copy-Item ../../work/vb-build/ingest_worker.exe ./ingest_worker.exe -Force
    Copy-Item ../../work/vb-build/storage_demo.exe ./storage_demo.exe -Force
    Copy-Item ../../work/vb-build/vector_bench.exe ./vector_bench.exe -Force
    Copy-Item ../../work/vb-build/vector_demo.exe ./vector_demo.exe -Force
} finally {
    Pop-Location
    $env:Path = $originalPath
}




