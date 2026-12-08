param(
  [Parameter(Mandatory)][ValidateSet('Build','Install')][string]$Mode,
  [string]$Payload,
  [string]$Dist,
  [ValidateSet('x64','x86')][string]$Architecture = 'x64'
)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
if (!$Payload) {
  if ($Mode -eq 'Build') { throw 'Build requires an explicit fresh payload path' }
  $Payload = Join-Path (Split-Path -Parent $PSScriptRoot) "vendor/swiftshader/windows-$Architecture"
  if (!(Test-Path -LiteralPath $Payload -PathType Container)) {
    throw "Bundled SwiftShader payload unavailable: $Payload"
  }
}
$recipeName = if ($Architecture -eq 'x86') { 'build-swiftshader-x86.ps1' } else { 'build-swiftshader.ps1' }
$recipe = Join-Path $PSScriptRoot $recipeName
# Hash the same recipe identically under Git's LF and CRLF checkout settings.
$recipeText = [IO.File]::ReadAllText($recipe).Replace("`r`n", "`n")
function Get-RecipeHash([string]$Text) {
  [Convert]::ToHexString([Security.Cryptography.SHA256]::HashData([Text.Encoding]::UTF8.GetBytes($Text)))
}
$recipeHash = Get-RecipeHash $recipeText
$legacyRecipeHash = Get-RecipeHash ($recipeText.Replace("`n", "`r`n"))
$manifestName = 'SHA256SUMS.txt'
function Get-Inventory([string]$Root) {
  $rootPath = (Resolve-Path -LiteralPath $Root).Path
  $entries = @(Get-ChildItem -LiteralPath $rootPath -Recurse -Force)
  if ($entries | Where-Object { $_.Attributes -band [IO.FileAttributes]::ReparsePoint }) {
    throw 'Unexpected reparse point in SwiftShader payload'
  }
  [string[]]$lines = @(
    foreach ($file in $entries | Where-Object { !$_.PSIsContainer }) {
      $rel = [IO.Path]::GetRelativePath($rootPath, $file.FullName).Replace('\','/')
      if ($rel -ceq $manifestName) { continue }
      if ($rel -cne 'software/libvk_swiftshader.dll' -and
          !$rel.StartsWith('licenses/swiftshader/', [StringComparison]::Ordinal)) {
        throw "Unexpected file in SwiftShader payload: $rel"
      }
      if ($file.Length -eq 0) { throw "Empty payload file: $rel" }
      "{0}  {1}" -f (Get-FileHash -LiteralPath $file.FullName -Algorithm SHA256).Hash, $rel
    }
  )
  [Array]::Sort($lines, [StringComparer]::Ordinal)
  $lines
}
function Assert-Payload([string]$Root) {
  foreach ($rel in @('software/libvk_swiftshader.dll','licenses/swiftshader/LICENSE.txt',
                     'licenses/swiftshader/SOURCE.txt','licenses/swiftshader/RECIPE-SHA256.txt',
                     $manifestName)) {
    if (!(Test-Path -LiteralPath (Join-Path $Root $rel) -PathType Leaf)) {
      throw "Missing SwiftShader payload file: $rel"
    }
  }
  $actual = (Get-Inventory $Root) -join "`n"
  $expected = (Get-Content -LiteralPath (Join-Path $Root $manifestName)) -join "`n"
  if ($actual -cne $expected) { throw 'SwiftShader SHA-256 inventory mismatch' }
  $recorded = (Get-Content -Raw -LiteralPath (Join-Path $Root 'licenses/swiftshader/RECIPE-SHA256.txt')).Trim()
  if ($recorded -cne $recipeHash -and $recorded -cne $legacyRecipeHash) { throw 'SwiftShader build recipe mismatch' }
}
if ($Mode -eq 'Build') {
  if (Test-Path -LiteralPath $Payload) { throw 'Build requires a fresh SwiftShader payload path' }
  & $recipe -Dist $Payload
  Set-Content -LiteralPath (Join-Path $Payload 'licenses/swiftshader/RECIPE-SHA256.txt') -Value $recipeHash -Encoding ascii
  Get-Inventory $Payload | Set-Content -LiteralPath (Join-Path $Payload $manifestName) -Encoding utf8
  Assert-Payload $Payload
  return
}
if (!$Dist -or !(Test-Path -LiteralPath $Dist -PathType Container)) { throw 'Missing app distribution directory' }
Assert-Payload $Payload
foreach ($rel in @('software/libvk_swiftshader.dll','licenses/swiftshader')) {
  $target = Join-Path $Dist $rel
  if (Test-Path -LiteralPath $target) { throw "Install target already exists: $target" }
  New-Item -ItemType Directory -Force -Path (Split-Path -Parent $target) | Out-Null
  Copy-Item -LiteralPath (Join-Path $Payload $rel) -Destination $target -Recurse
}
$dllHash = (Get-FileHash -LiteralPath (Join-Path $Dist 'software/libvk_swiftshader.dll') -Algorithm SHA256).Hash
if ($dllHash -cne (Get-FileHash -LiteralPath (Join-Path $Payload 'software/libvk_swiftshader.dll') -Algorithm SHA256).Hash) {
  throw 'Installed SwiftShader DLL SHA-256 mismatch'
}
Copy-Item -LiteralPath (Join-Path $Payload $manifestName) -Destination (Join-Path $Dist 'SWIFTSHADER-SHA256SUMS.txt')
Write-Host "Verified SwiftShader SHA-256: $dllHash"
