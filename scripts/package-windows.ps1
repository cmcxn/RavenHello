# Build RavenHello and package the checked-in source-bundle SwiftShader, without compiling it.
param(
  [ValidateSet('x64','x86')][string]$Architecture = 'x64',
  [switch]$WithoutSoftware
)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$repo = Split-Path -Parent $PSScriptRoot
$preset = if ($Architecture -eq 'x86') { 'win-msvc-x86' } else { 'win-msvc' }
$edition = if ($WithoutSoftware) { 'msvc' } else { 'portable' }
$archive = Join-Path $repo "RavenHello-windows-$Architecture-$edition.zip"
$dist = Join-Path ([IO.Path]::GetTempPath()) ('raven-package-' + [guid]::NewGuid())
Push-Location -LiteralPath $repo
try {
  cmake --preset $preset
  cmake --build --preset $preset --parallel
  ctest --preset $preset --no-tests=error
  cmake --install "out/$preset" --config Release --prefix $dist
  if (!$WithoutSoftware) {
    & (Join-Path $PSScriptRoot 'use-swiftshader.ps1') -Mode Install -Architecture $Architecture -Dist $dist
  }
  Compress-Archive -Path (Join-Path $dist '*') -DestinationPath $archive -Force
  Write-Host $archive
} finally {
  Pop-Location
  if (Test-Path -LiteralPath $dist) { Remove-Item -LiteralPath $dist -Recurse -Force }
}
