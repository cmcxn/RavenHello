param([Parameter(Mandatory)][string]$Dist)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$pin = '391ec386e00f0918de2aff8841419bda24cdbf71'
$root = Join-Path $env:RUNNER_TEMP 'raven-swiftshader'
$source = Join-Path $root 'source'
$build = Join-Path $root 'build'
New-Item -ItemType Directory -Force -Path $source | Out-Null
git -C $source init -q
git -C $source fetch --no-tags --depth 1 https://github.com/google/swiftshader.git $pin
git -C $source checkout --detach FETCH_HEAD
if ((git -C $source rev-parse HEAD) -ne $pin) { throw 'SwiftShader revision mismatch' }
cmake -S $source -B $build -G 'Visual Studio 17 2022' -A x64 -DSWIFTSHADER_BUILD_TESTS=OFF -DSWIFTSHADER_BUILD_BENCHMARKS=OFF -DSWIFTSHADER_ENABLE_ASTC=OFF -DSWIFTSHADER_WARNINGS_AS_ERRORS=OFF -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded
cmake --build $build --config Release --parallel 4 --target vk_swiftshader
# The upstream post-build copies the same standalone Vulkan DLL to this stable path.
$dll = Join-Path $build 'Windows/vulkan-1.dll'
if (!(Test-Path $dll -PathType Leaf)) { throw "SwiftShader DLL missing: $dll" }
$target = New-Item -ItemType Directory -Force -Path (Join-Path $Dist 'software')
Copy-Item $dll (Join-Path $target 'libvk_swiftshader.dll')
$licenses = New-Item -ItemType Directory -Force -Path (Join-Path $Dist 'licenses/swiftshader')
@("SwiftShader commit $pin", "Source: https://github.com/google/swiftshader/tree/$pin") |
  Set-Content -Encoding utf8 (Join-Path $licenses 'SOURCE.txt')
foreach ($rel in (git -C $source ls-files)) {
  if ((Split-Path -Leaf $rel) -match '^(LICENSE|COPYING|NOTICE|COPYRIGHT|AUTHORS)([._-].*)?$') {
    $dest = Join-Path $licenses $rel
    New-Item -ItemType Directory -Force -Path (Split-Path -Parent $dest) | Out-Null
    Copy-Item (Join-Path $source $rel) $dest
  }
}
if (!(Test-Path (Join-Path $licenses 'LICENSE.txt') -PathType Leaf)) { throw 'SwiftShader LICENSE missing' }
