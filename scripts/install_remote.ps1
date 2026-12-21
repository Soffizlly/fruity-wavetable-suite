<#
.SYNOPSIS
  One-command terminal installer for Fruity Wavetable Suite (Fruity Wavetable, Fruity Wrap & Fruity Unison).
.EXAMPLE
  irm https://raw.githubusercontent.com/Soffizlly/fruity-wavetable-suite/main/scripts/install_remote.ps1 | iex
#>
param(
    [string]$FLRoot = "",
    [string]$StagingDir = "",
    [switch]$ElevatedCopyOnly
)

$ErrorActionPreference = "Stop"
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12

function Resolve-FLStudioRoot {
    param([string]$Requested)
    if ($Requested -and (Test-Path $Requested)) { return $Requested }
    if ($env:FL_STUDIO_PATH -and (Test-Path $env:FL_STUDIO_PATH)) { return $env:FL_STUDIO_PATH }

    $ilBase = "C:\Program Files\Image-Line"
    if (Test-Path $ilBase) {
        $candidates = Get-ChildItem -Path $ilBase -Directory -Filter "FL Studio*" |
                      Sort-Object Name -Descending
        foreach ($c in $candidates) {
            if (Test-Path (Join-Path $c.FullName "Plugins\Fruity")) {
                return $c.FullName
            }
        }
    }
    throw "Could not automatically locate FL Studio under 'C:\Program Files\Image-Line'. Set `$env:FL_STUDIO_PATH first."
}

$TargetFL = Resolve-FLStudioRoot -Requested $FLRoot

if (-not $ElevatedCopyOnly) {
    Write-Host "`n=== Fruity Wavetable Suite — One-Command Installer ===" -ForegroundColor Cyan
    Write-Host "Detected FL Studio: $TargetFL" -ForegroundColor Gray

    $StagingDir = Join-Path $env:TEMP ("FruityWavetableSuite_" + [Guid]::NewGuid().ToString("N").Substring(0, 8))
    New-Item -ItemType Directory -Force -Path $StagingDir | Out-Null

    $zipUrl  = "https://github.com/Soffizlly/fruity-wavetable-suite/releases/latest/download/FruityWavetableSuite-Win64.zip"
    $zipPath = Join-Path $StagingDir "FruityWavetableSuite-Win64.zip"
    $extract = Join-Path $StagingDir "bin"

    Write-Host "Downloading latest prebuilt native x64 binaries from GitHub Releases..." -ForegroundColor Yellow
    Invoke-WebRequest -Uri $zipUrl -OutFile $zipPath -UseBasicParsing
    Expand-Archive -Path $zipPath -DestinationPath $extract -Force

    # Elevate only for copying into Program Files
    $isAdmin = ([Security.Principal.WindowsPrincipal] [Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole(
        [Security.Principal.WindowsBuiltInRole]::Administrator
    )

    if (-not $isAdmin) {
        $selfScript = Join-Path $StagingDir "run_elevated.ps1"
        $remoteUrl = "https://raw.githubusercontent.com/Soffizlly/fruity-wavetable-suite/main/scripts/install_remote.ps1"
        if ($PSCommandPath -and (Test-Path $PSCommandPath)) {
            Copy-Item -Force $PSCommandPath $selfScript
        } else {
            Invoke-WebRequest -Uri $remoteUrl -OutFile $selfScript -UseBasicParsing
        }

        Write-Host "Requesting Administrator permission to install into '$TargetFL'..." -ForegroundColor Yellow
        $argList = "-NoProfile -ExecutionPolicy Bypass -File `"$selfScript`" -FLRoot `"$TargetFL`" -StagingDir `"$extract`" -ElevatedCopyOnly"
        $proc = Start-Process powershell.exe -Verb RunAs -ArgumentList $argList -Wait -PassThru
        Remove-Item -Recurse -Force $StagingDir -ErrorAction SilentlyContinue
        if ($proc.ExitCode -ne 0) {
            throw "Elevated copy failed with exit code $($proc.ExitCode). Make sure FL Studio is closed before installing."
        }
        Write-Host "`n[OK] Fruity Wavetable, Fruity Wrap, and Fruity Unison installed into $TargetFL!" -ForegroundColor Green
        Write-Host "Open FL Studio -> Options -> Manage plugins -> 'Find installed plugins' once, then use them inside Patcher." -ForegroundColor Cyan
        return
    }
    $StagingDir = $extract
}

$Plugins = @(
    @{
        Dll  = Join-Path $StagingDir "Fruity Wavetable_x64.dll"
        Dest = Join-Path $TargetFL "Plugins\Fruity\Generators\Fruity Wavetable"
        Name = "Fruity Wavetable"
    },
    @{
        Dll  = Join-Path $StagingDir "Fruity Wrap_x64.dll"
        Dest = Join-Path $TargetFL "Plugins\Fruity\Effects\Fruity Wrap"
        Name = "Fruity Wrap"
    },
    @{
        Dll  = Join-Path $StagingDir "Fruity Unison_x64.dll"
        Dest = Join-Path $TargetFL "Plugins\Fruity\Effects\Fruity Unison"
        Name = "Fruity Unison"
    }
)

$OldVimh = Join-Path $TargetFL "Plugins\Fruity\Effects\VIMH"
if (Test-Path $OldVimh) {
    Remove-Item -Recurse -Force $OldVimh -ErrorAction SilentlyContinue
}

foreach ($p in $Plugins) {
    if (-not (Test-Path $p.Dll)) {
        throw "Missing binary in package: $($p.Dll)"
    }
    New-Item -ItemType Directory -Force -Path $p.Dest | Out-Null
    Copy-Item -Force -Path $p.Dll -Destination $p.Dest
    Set-Content -Path (Join-Path $p.Dest "Plugin.nfo") -Value "ps_vendorname=Image-Line`r`nps_name=$($p.Name)" -Encoding ASCII
}

if (-not $ElevatedCopyOnly) {
    Remove-Item -Recurse -Force (Split-Path -Parent $StagingDir) -ErrorAction SilentlyContinue
    Write-Host "`n[OK] Fruity Wavetable, Fruity Wrap, and Fruity Unison installed into $TargetFL!" -ForegroundColor Green
}
