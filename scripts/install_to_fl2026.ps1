param(
    [string]$FLRoot = "C:\Program Files\Image-Line\FL Studio 2026",
    [switch]$Elevated
)

$ErrorActionPreference = "Stop"
$ProjectRoot = Split-Path -Parent $PSScriptRoot
$BuildDir = Join-Path $ProjectRoot "build_win"
if (-not (Test-Path (Join-Path $BuildDir "Fruity Wavetable_x64.dll"))) {
    $BuildDir = Join-Path $ProjectRoot "build"
}

$Plugins = @(
    @{ Dll = "Fruity Wavetable_x64.dll";           Dest = Join-Path $FLRoot "Plugins\Fruity\Generators\Fruity Wavetable";       Name = "Fruity Wavetable";       Optional = $false },
    @{ Dll = "Fruity Warp Distortion_x64.dll";     Dest = Join-Path $FLRoot "Plugins\Fruity\Effects\Fruity Warp Distortion";    Name = "Fruity Warp Distortion"; Optional = $false },
    @{ Dll = "Fruity Unison_x64.dll";              Dest = Join-Path $FLRoot "Plugins\Fruity\Effects\Fruity Unison";             Name = "Fruity Unison";          Optional = $false },
    @{ Dll = "Fruity Unison (Legacy)_x64.dll";     Dest = Join-Path $FLRoot "Plugins\Fruity\Effects\Fruity Unison (Legacy)";    Name = "Fruity Unison (Legacy)"; Optional = $false },
    @{ Dll = "VFX Unison_x64.dll";                 Dest = Join-Path $FLRoot "Plugins\Fruity\Effects\VFX Unison";                Name = "VFX Unison";             Optional = $false },
    @{ Dll = "Multiband Dynamics_x64.dll";         Dest = Join-Path $FLRoot "Plugins\Fruity\Effects\Multiband Dynamics";        Name = "Multiband Dynamics";     Optional = $false },
    @{ Dll = "Fruity Phase Rotator_x64.dll";       Dest = Join-Path $FLRoot "Plugins\Fruity\Effects\Fruity Phase Rotator";      Name = "Fruity Phase Rotator";   Optional = $false },
    @{ Dll = "Fruity Wavetable Dev_x64.dll";       Dest = Join-Path $FLRoot "Plugins\Fruity\Generators\Fruity Wavetable Dev";   Name = "Fruity Wavetable Dev";   Optional = $true  },
    @{ Dll = "Fruity Warp Distortion Dev_x64.dll"; Dest = Join-Path $FLRoot "Plugins\Fruity\Effects\Fruity Warp Distortion Dev";Name = "Fruity Warp Distortion Dev"; Optional = $true },
    @{ Dll = "Fruity Unison Dev_x64.dll";          Dest = Join-Path $FLRoot "Plugins\Fruity\Effects\Fruity Unison Dev";         Name = "Fruity Unison Dev";      Optional = $true  },
    @{ Dll = "VFX Unison Dev_x64.dll";             Dest = Join-Path $FLRoot "Plugins\Fruity\Effects\VFX Unison Dev";            Name = "VFX Unison Dev";         Optional = $true  },
    @{ Dll = "Multiband Dynamics Dev_x64.dll";     Dest = Join-Path $FLRoot "Plugins\Fruity\Effects\Multiband Dynamics Dev";    Name = "Multiband Dynamics Dev"; Optional = $true  },
    @{ Dll = "Fruity Phase Rotator Dev_x64.dll";   Dest = Join-Path $FLRoot "Plugins\Fruity\Effects\Fruity Phase Rotator Dev";  Name = "Fruity Phase Rotator Dev"; Optional = $true  }
)

foreach ($p in $Plugins) {
    $dllPath = Join-Path $BuildDir $p.Dll
    if (-not (Test-Path $dllPath)) {
        if ($p.Optional) { continue }
        throw "Compiled DLL not found: $dllPath"
    }
}

if (-not $Elevated) {
    $PluginDb = Join-Path $env:USERPROFILE "Documents\Image-Line\FL Studio\Presets\Plugin database"
    if (Test-Path $PluginDb) {
        Get-ChildItem -Path $PluginDb -Recurse -Filter "VIMH.*" -ErrorAction SilentlyContinue | Remove-Item -Force -ErrorAction SilentlyContinue
        Get-ChildItem -Path $PluginDb -Recurse -Filter "Fruity Phat.*" -ErrorAction SilentlyContinue | Remove-Item -Force -ErrorAction SilentlyContinue
        Get-ChildItem -Path $PluginDb -Recurse -Filter "Fruity Wrap.*" -ErrorAction SilentlyContinue | Remove-Item -Force -ErrorAction SilentlyContinue
        foreach ($stale in @("Effects\Fruity Wavetable.fst", "Effects\Fruity Wavetable.nfo", "Effects\Fruity Wavetable.png", "Effects\Fruity Wavetable Dev.fst", "Effects\Fruity Wavetable Dev.nfo", "Effects\Fruity Wavetable Dev.png")) {
            $f = Join-Path $PluginDb $stale
            if (Test-Path $f) { Remove-Item -Force $f -ErrorAction SilentlyContinue }
        }
    }
}

$isAdmin = ([Security.Principal.WindowsPrincipal] [Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole(
    [Security.Principal.WindowsBuiltInRole]::Administrator
)

if (-not $isAdmin) {
    Write-Host "Requesting Administrator permission to copy native DLLs into $FLRoot ..." -ForegroundColor Yellow
    $argList = "-NoProfile -ExecutionPolicy Bypass -File `"$PSCommandPath`" -FLRoot `"$FLRoot`" -Elevated"
    $proc = Start-Process powershell.exe -Verb RunAs -ArgumentList $argList -Wait -PassThru
    if ($proc.ExitCode -ne 0) {
        throw "Elevated installation exited with code $($proc.ExitCode). Close FL Studio first if DLLs are locked."
    }
    Write-Host "`nSuccessfully installed Fruity Wavetable Suite v0.1.33 beta into FL Studio 2026!" -ForegroundColor Green
    exit 0
}

foreach ($legacySub in @("Plugins\Fruity\Effects\VIMH", "Plugins\Fruity\Effects\Fruity Phat", "Plugins\Fruity\Effects\Phat", "Plugins\Fruity\Effects\Fruity Wrap")) {
    $oldDir = Join-Path $FLRoot $legacySub
    if (Test-Path $oldDir) {
        Remove-Item -Recurse -Force $oldDir -ErrorAction SilentlyContinue
    }
}

foreach ($p in $Plugins) {
    $src = Join-Path $BuildDir $p.Dll
    if (-not (Test-Path $src)) { continue }
    $dstFile = Join-Path $p.Dest $p.Dll
    New-Item -ItemType Directory -Force -Path $p.Dest | Out-Null
    Copy-Item -Force -Path $src -Destination $dstFile
    $h1 = (Get-FileHash -Path $src -Algorithm SHA256).Hash
    $h2 = (Get-FileHash -Path $dstFile -Algorithm SHA256).Hash
    if ($h1 -ne $h2) { throw "SHA256 mismatch for $($p.Dll)" }
    Set-Content -Path (Join-Path $p.Dest "Plugin.nfo") -Value "ps_vendorname=Image-Line`r`nps_name=$($p.Name)" -Encoding ASCII
    Write-Host "Installed DLL: $dstFile" -ForegroundColor Green
}

Write-Host "`nDone! Run 'Find installed plugins' in FL Studio to refresh Fruity Wavetable under Generators." -ForegroundColor Cyan
