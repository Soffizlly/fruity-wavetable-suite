# Fruity Wavetable & Dynamics Suite (v0.1.17 beta) - Local Build Windows Installer
param(
    [string]$BuildDir = (Join-Path $PSScriptRoot "..\build")
)

$ErrorActionPreference = "Stop"

$TargetFL = $null
if ($env:FL_STUDIO_PATH -and (Test-Path $env:FL_STUDIO_PATH)) {
    $TargetFL = $env:FL_STUDIO_PATH
} else {
    $ilBase = "C:\Program Files\Image-Line"
    if (Test-Path $ilBase) {
        $candidates = Get-ChildItem -Path $ilBase -Directory -Filter "FL Studio*" | Sort-Object Name -Descending
        foreach ($c in $candidates) {
            if (Test-Path (Join-Path $c.FullName "Plugins\Fruity")) {
                $TargetFL = $c.FullName
                break
            }
        }
    }
}

if (-not $TargetFL) {
    throw "Could not locate FL Studio under 'C:\Program Files\Image-Line'. Set `$env:FL_STUDIO_PATH first."
}

$ResolvedBuild = (Resolve-Path $BuildDir).Path
if ((Test-Path (Join-Path $ResolvedBuild "Release\Fruity Wavetable_x64.dll")) -and -not (Test-Path (Join-Path $ResolvedBuild "Fruity Wavetable_x64.dll"))) {
    $ResolvedBuild = Join-Path $ResolvedBuild "Release"
}
$StagingDir = Join-Path $env:TEMP ("FruityLocalInstall_" + [Guid]::NewGuid().ToString("N").Substring(0, 8))
New-Item -ItemType Directory -Force -Path $StagingDir | Out-Null

try {
    $copyScriptPath = Join-Path $StagingDir "copy_local_fl.ps1"
    $copyLines = @(
        '$ErrorActionPreference = "Stop"',
        ('$TargetFL = "' + $TargetFL + '"'),
        ('$ExtractDir = "' + $ResolvedBuild + '"'),
        'foreach ($legacySub in @("Plugins\Fruity\Effects\VIMH", "Plugins\Fruity\Effects\Fruity Phat", "Plugins\Fruity\Effects\Phat", "Plugins\Fruity\Effects\Fruity Wrap")) {',
        '  $legacyDir = Join-Path $TargetFL $legacySub',
        '  if (Test-Path $legacyDir) { Remove-Item -Recurse -Force $legacyDir -ErrorAction SilentlyContinue }',
        '}',
        '$Items = @(',
        '  @{ Dll = "Fruity Wavetable_x64.dll";       Sub = "Plugins\Fruity\Generators\Fruity Wavetable";       Name = "Fruity Wavetable" },',
        '  @{ Dll = "Fruity Warp Distortion_x64.dll"; Sub = "Plugins\Fruity\Effects\Fruity Warp Distortion";    Name = "Fruity Warp Distortion" },',
        '  @{ Dll = "Fruity Unison_x64.dll";          Sub = "Plugins\Fruity\Effects\Fruity Unison";             Name = "Fruity Unison" },',
        '  @{ Dll = "Multiband Dynamics_x64.dll";     Sub = "Plugins\Fruity\Effects\Multiband Dynamics";        Name = "Multiband Dynamics" },',
        '  @{ Dll = "Fruity Phase Rotator_x64.dll";   Sub = "Plugins\Fruity\Effects\Fruity Phase Rotator";      Name = "Fruity Phase Rotator" }',
        ')',
        'foreach ($it in $Items) {',
        '  $src = Join-Path $ExtractDir $it.Dll',
        '  $dst = Join-Path $TargetFL $it.Sub',
        '  if (-not (Test-Path $src)) { throw "Missing DLL: $src" }',
        '  New-Item -ItemType Directory -Force -Path $dst | Out-Null',
        '  Copy-Item -Force -Path $src -Destination $dst',
        '  Set-Content -Path (Join-Path $dst "Plugin.nfo") -Value ("ps_vendorname=Image-Line`r`nps_name=" + $it.Name) -Encoding ASCII',
        '}'
    )
    Set-Content -Path $copyScriptPath -Value ($copyLines -join "`r`n") -Encoding ASCII

    $principal = New-Object Security.Principal.WindowsPrincipal([Security.Principal.WindowsIdentity]::GetCurrent())
    $isAdmin = $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)

    if ($isAdmin) {
        & $copyScriptPath
    } else {
        $shellExe = if (Get-Command pwsh -ErrorAction SilentlyContinue) { "pwsh.exe" } else { "powershell.exe" }
        $proc = Start-Process $shellExe -Verb RunAs -ArgumentList "-NoProfile -ExecutionPolicy Bypass -File `"$copyScriptPath`"" -Wait -PassThru
        if ($proc.ExitCode -ne 0) {
            throw "Elevated copy failed (exit code $($proc.ExitCode)). Make sure FL Studio is closed."
        }
    }
    Write-Host "[OK] Installed v0.1.17 beta DLLs into $TargetFL" -ForegroundColor Green
} finally {
    Remove-Item -Recurse -Force $StagingDir -ErrorAction SilentlyContinue
}
