# Windows build. Usage: scripts\build.ps1 [-Test] [-Package] [-Config Release|Debug]
param([switch]$Test, [switch]$Package, [string]$Config = "Release")
$ErrorActionPreference = "Stop"
Set-Location (Join-Path $PSScriptRoot "..")
function Invoke-Step { param([string]$Exe, [string[]]$Arguments) & $Exe @Arguments; if ($LASTEXITCODE -ne 0) { throw "$Exe failed ($LASTEXITCODE)" } }
Invoke-Step cmake @("-S", ".", "-B", "build", "-A", "x64")
Invoke-Step cmake @("--build", "build", "--config", $Config, "--parallel")
if ($Test) { Invoke-Step ctest @("--test-dir", "build", "-C", $Config, "--output-on-failure", "-j", "$env:NUMBER_OF_PROCESSORS") }
if ($Package) {
    Push-Location build
    try { Invoke-Step cpack @("-C", $Config, "-B", "../dist") } finally { Pop-Location }
    if (Test-Path dist\_CPack_Packages) { Remove-Item -Recurse -Force dist\_CPack_Packages }
    foreach ($zip in Get-ChildItem dist -Filter "torqueline-*-windows-x64.zip") { # installer = small program + package
        $out = $zip.FullName -replace '\.zip$', '-setup.exe'
        $p = Start-Process -FilePath "build\$Config\torqueline-setup.exe" -ArgumentList "--pack", "`"$($zip.FullName)`"", "`"$out`"" -Wait -PassThru
        if ($p.ExitCode -ne 0) { throw "installer not built" }
    }
    Get-ChildItem dist
}
Write-Host "Fertig: build\$Config\torqueline.exe"
