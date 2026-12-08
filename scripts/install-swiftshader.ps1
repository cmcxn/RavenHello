param(
  [Parameter(Mandatory)][string]$Dist,
  [Parameter(Mandatory)][ValidateSet('x86','x64')][string]$Architecture
)
$ErrorActionPreference = 'Stop'
$Payload = Join-Path (Split-Path -Parent $PSScriptRoot) "vendor/swiftshader/windows-$Architecture"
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
