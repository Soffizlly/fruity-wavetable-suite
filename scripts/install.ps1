# Fruity Wavetable & Dynamics Suite (v0.1.33 beta) - Local Build Windows Installer
param(
    [string]$BuildDir = (Join-Path $PSScriptRoot "..\build"),
    [switch]$IncludeDev = $true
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
    $incDevFlag = if ($IncludeDev) { '$true' } else { '$false' }
    $copyLines = @(
        '$ErrorActionPreference = "Stop"',
        ('$TargetFL = "' + $TargetFL + '"'),
        ('$ExtractDir = "' + $ResolvedBuild + '"'),
        ('$IncludeDev = ' + $incDevFlag),
        'foreach ($legacySub in @("Plugins\Fruity\Effects\VIMH", "Plugins\Fruity\Effects\Fruity Phat", "Plugins\Fruity\Effects\Phat", "Plugins\Fruity\Effects\Fruity Wrap")) {',
        '  $legacyDir = Join-Path $TargetFL $legacySub',
        '  if (Test-Path $legacyDir) { Remove-Item -Recurse -Force $legacyDir -ErrorAction SilentlyContinue }',
        '}',
        '$Items = @(',
        '  @{ Dll = "Fruity Wavetable_x64.dll";       Sub = "Plugins\Fruity\Generators\Fruity Wavetable";       Name = "Fruity Wavetable";       Optional = $false },',
        '  @{ Dll = "Fruity Warp Distortion_x64.dll"; Sub = "Plugins\Fruity\Effects\Fruity Warp Distortion";    Name = "Fruity Warp Distortion"; Optional = $false },',
        '  @{ Dll = "Fruity Unison_x64.dll";          Sub = "Plugins\Fruity\Effects\Fruity Unison";             Name = "Fruity Unison";          Optional = $false },',
        '  @{ Dll = "Fruity Unison (Legacy)_x64.dll"; Sub = "Plugins\Fruity\Effects\Fruity Unison (Legacy)";    Name = "Fruity Unison (Legacy)"; Optional = $false },',
        '  @{ Dll = "VFX Unison_x64.dll";             Sub = "Plugins\Fruity\Effects\VFX Unison";                Name = "VFX Unison";             Optional = $false },',
        '  @{ Dll = "Multiband Dynamics_x64.dll";     Sub = "Plugins\Fruity\Effects\Multiband Dynamics";        Name = "Multiband Dynamics";     Optional = $false },',
        '  @{ Dll = "Fruity Phase Rotator_x64.dll";   Sub = "Plugins\Fruity\Effects\Fruity Phase Rotator";      Name = "Fruity Phase Rotator";   Optional = $false }',
        ')',
        'if ($IncludeDev) {',
        '  $Items += @(',
        '    @{ Dll = "Fruity Wavetable Dev_x64.dll";       Sub = "Plugins\Fruity\Generators\Fruity Wavetable Dev";    Name = "Fruity Wavetable Dev";       Optional = $true },',
        '    @{ Dll = "Fruity Warp Distortion Dev_x64.dll"; Sub = "Plugins\Fruity\Effects\Fruity Warp Distortion Dev"; Name = "Fruity Warp Distortion Dev"; Optional = $true },',
        '    @{ Dll = "Fruity Unison Dev_x64.dll";          Sub = "Plugins\Fruity\Effects\Fruity Unison Dev";          Name = "Fruity Unison Dev";          Optional = $true },',
        '    @{ Dll = "VFX Unison Dev_x64.dll";             Sub = "Plugins\Fruity\Effects\VFX Unison Dev";             Name = "VFX Unison Dev";             Optional = $true },',
        '    @{ Dll = "Multiband Dynamics Dev_x64.dll";     Sub = "Plugins\Fruity\Effects\Multiband Dynamics Dev";     Name = "Multiband Dynamics Dev";     Optional = $true },',
        '    @{ Dll = "Fruity Phase Rotator Dev_x64.dll";   Sub = "Plugins\Fruity\Effects\Fruity Phase Rotator Dev";   Name = "Fruity Phase Rotator Dev";   Optional = $true }',
        '  )',
        '}',
        'foreach ($it in $Items) {',
        '  $src = Join-Path $ExtractDir $it.Dll',
        '  if (-not (Test-Path $src)) {',
        '    if ($it.Optional) { continue }',
        '    throw "Missing DLL: $src"',
        '  }',
        '  $dst = Join-Path $TargetFL $it.Sub',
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
    Write-Host "[OK] Installed v0.1.33 beta DLLs into $TargetFL" -ForegroundColor Green
} finally {
    Remove-Item -Recurse -Force $StagingDir -ErrorAction SilentlyContinue
}
