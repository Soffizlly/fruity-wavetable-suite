param(
    [string]$FLRoot = "C:\Program Files\Image-Line\FL Studio 2026",
    [switch]$Elevated
)

$ErrorActionPreference = "Stop"
$ProjectRoot = Split-Path -Parent $PSScriptRoot
$BuildDir = Join-Path $ProjectRoot "build"

$Plugins = @(
    @{
        Dll  = Join-Path $BuildDir "Fruity Wavetable_x64.dll"
        Dest = Join-Path $FLRoot "Plugins\Fruity\Generators\Fruity Wavetable"
        Name = "Fruity Wavetable"
    },
    @{
        Dll  = Join-Path $BuildDir "Fruity Wrap_x64.dll"
        Dest = Join-Path $FLRoot "Plugins\Fruity\Effects\Fruity Wrap"
        Name = "Fruity Wrap"
    },
    @{
        Dll  = Join-Path $BuildDir "Fruity Unison_x64.dll"
        Dest = Join-Path $FLRoot "Plugins\Fruity\Effects\Fruity Unison"
        Name = "Fruity Unison"
    },
    @{
        Dll  = Join-Path $BuildDir "Fruity Phat_x64.dll"
        Dest = Join-Path $FLRoot "Plugins\Fruity\Effects\Fruity Phat"
        Name = "Fruity Phat"
    }
)

foreach ($p in $Plugins) {
    if (-not (Test-Path $p.Dll)) {
        throw "Compiled DLL not found: $($p.Dll). Run scripts\build.ps1 first."
    }
}

# Clean up any legacy VIMH or auto-Patcher .fst wrappers from Documents\Image-Line\FL Studio\Presets\Plugin database
if (-not $Elevated) {
    $PluginDb = Join-Path $env:USERPROFILE "Documents\Image-Line\FL Studio\Presets\Plugin database"
    if (Test-Path $PluginDb) {
        Get-ChildItem -Path $PluginDb -Recurse -Filter "VIMH.*" -ErrorAction SilentlyContinue | Remove-Item -Force

        # Remove cross-category auto-Patcher .fst wrappers and oversized .png node thumbnails
        @(
            "Generators\Fruity Wavetable.png",
            "Effects\Fruity Wavetable.fst", "Effects\Fruity Wavetable.png",
            "Generators\Fruity Wrap.fst",   "Generators\Fruity Wrap.png",
            "Effects\Fruity Wrap.png",
            "Generators\Fruity Unison.fst", "Generators\Fruity Unison.png",
            "Effects\Fruity Unison.png"
        ) | ForEach-Object {
            $f = Join-Path $PluginDb $_
            if (Test-Path $f) { Remove-Item -Force $f }
        }

        # Replace any Patcher-wrapped .fst (> 300 bytes) with FL Studio's direct native .fst from Installed\
        $DirectMappings = @(
            @{ Src = "Installed\Generators\Fruity\Fruity Wavetable.fst"; Dst = "Generators\Fruity Wavetable.fst" },
            @{ Src = "Installed\Effects\Fruity\Fruity Wrap.fst";         Dst = "Effects\Fruity Wrap.fst" },
            @{ Src = "Installed\Effects\Fruity\Fruity Unison.fst";       Dst = "Effects\Fruity Unison.fst" }
        )
        foreach ($m in $DirectMappings) {
            $srcPath = Join-Path $PluginDb $m.Src
            $dstPath = Join-Path $PluginDb $m.Dst
            if (Test-Path $srcPath) {
                Copy-Item -Force -Path $srcPath -Destination $dstPath
            } elseif ((Test-Path $dstPath) -and ((Get-Item $dstPath).Length -gt 300)) {
                Remove-Item -Force $dstPath
            }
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
        throw "Elevated installation exited with code $($proc.ExitCode)"
    }
    Write-Host "`nSuccessfully installed Fruity Wavetable, Fruity Wrap, Fruity Unison, and Fruity Phat into FL Studio 2026!" -ForegroundColor Green
    exit 0
}

# Remove old VIMH plugin directory so no duplicate legacy entry remains
$OldVimhDir = Join-Path $FLRoot "Plugins\Fruity\Effects\VIMH"
if (Test-Path $OldVimhDir) {
    Remove-Item -Recurse -Force $OldVimhDir
    Write-Host "Removed legacy folder: $OldVimhDir" -ForegroundColor DarkYellow
}

foreach ($p in $Plugins) {
    New-Item -ItemType Directory -Force -Path $p.Dest | Out-Null
    Copy-Item -Force -Path $p.Dll -Destination $p.Dest
    Set-Content -Path (Join-Path $p.Dest "Plugin.nfo") -Value "ps_vendorname=Image-Line`r`nps_name=$($p.Name)" -Encoding ASCII
    Write-Host "Installed DLL: $($p.Dest)" -ForegroundColor Green
}

Write-Host "`nDone! Run 'Find installed plugins' once in FL Studio to load Fruity Phat in the Mixer & Patcher." -ForegroundColor Cyan
