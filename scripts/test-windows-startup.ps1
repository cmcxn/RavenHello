param([Parameter(Mandatory)][string]$Dist, [switch]$WithoutSoftware)
$ErrorActionPreference = 'Stop'
$exe = (Resolve-Path (Join-Path $Dist 'RavenHello.exe')).Path
function Assert-Exit([string[]]$Flags, [int]$Expected) {
  $p = Start-Process -FilePath $exe -WorkingDirectory $env:RUNNER_TEMP -ArgumentList $Flags -PassThru
  try {
    if (!$p.WaitForExit(45000)) {
      Stop-Process -Id $p.Id -Force
      throw "Timed out: $Flags"
    }
    if ($p.ExitCode -ne $Expected) { throw "$Flags exited $($p.ExitCode), expected $Expected" }
    Write-Host "PASS: $Flags returned $Expected"
  } finally {
    $p.Dispose()
  }
}
if ($WithoutSoftware) {
  Assert-Exit -Flags @('--test-fallback', '--gui-test') -Expected 10
} else {
  Assert-Exit -Flags @('--software', '--gui-test') -Expected 0
  Assert-Exit -Flags @('--test-fallback', '--gui-test') -Expected 0
}
