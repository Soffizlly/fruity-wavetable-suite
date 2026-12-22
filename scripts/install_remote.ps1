# Fruity Wavetable & Dynamics Suite (v0.1.10 beta) - One-Command Windows Terminal Installer
# Usage:
#   irm https://github.com/Soffizlly/fruity-wavetable-suite/releases/latest/download/install.ps1 | iex

function Invoke-FruityWavetableInstall {
    $ErrorActionPreference = "Stop"
    [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12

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
        throw "Could not automatically locate FL Studio under 'C:\Program Files\Image-Line'. Set `$env:FL_STUDIO_PATH first."
    }

    Write-Host ""
    Write-Host "=== Fruity Wavetable & Dynamics Suite v0.1.10 beta - One-Command Installer ===" -ForegroundColor Cyan
    Write-Host "Detected FL Studio: $TargetFL" -ForegroundColor Gray

    $StagingDir = Join-Path $env:TEMP ("FruityWavetableSuite_" + [Guid]::NewGuid().ToString("N").Substring(0, 8))
    New-Item -ItemType Directory -Force -Path $StagingDir | Out-Null

    try {
        $zipUrl  = "https://github.com/Soffizlly/fruity-wavetable-suite/releases/latest/download/FruityWavetableSuite-Win64.zip"
        $zipPath = Join-Path $StagingDir "FruityWavetableSuite-Win64.zip"
        $extract = Join-Path $StagingDir "bin"

        Write-Host "Downloading v0.1.10 beta native x64 binaries (Fruity Wavetable, Fruity Warp Distortion, Fruity Unison, Multiband Dynamics)..." -ForegroundColor Yellow
        Invoke-WebRequest -Uri $zipUrl -OutFile $zipPath
        Expand-Archive -Path $zipPath -DestinationPath $extract -Force

        $copyScriptPath = Join-Path $StagingDir "install_elevated_copy.ps1"
        $copyScriptLines = @(
            '$ErrorActionPreference = "Stop"',
            ('$TargetFL = "' + $TargetFL + '"'),
            ('$ExtractDir = "' + $extract + '"'),
            'foreach ($legacySub in @("Plugins\Fruity\Effects\VIMH", "Plugins\Fruity\Effects\Fruity Phat", "Plugins\Fruity\Effects\Phat", "Plugins\Fruity\Effects\Fruity Wrap")) {',
            '  $legacyDir = Join-Path $TargetFL $legacySub',
            '  if (Test-Path $legacyDir) { Remove-Item -Recurse -Force $legacyDir -ErrorAction SilentlyContinue }',
            '}',
            '$Items = @(',
            '  @{ Dll = "Fruity Wavetable_x64.dll";       Sub = "Plugins\Fruity\Generators\Fruity Wavetable";       Name = "Fruity Wavetable" },',
            '  @{ Dll = "Fruity Warp Distortion_x64.dll"; Sub = "Plugins\Fruity\Effects\Fruity Warp Distortion";    Name = "Fruity Warp Distortion" },',
            '  @{ Dll = "Fruity Unison_x64.dll";          Sub = "Plugins\Fruity\Effects\Fruity Unison";             Name = "Fruity Unison" },',
            '  @{ Dll = "Multiband Dynamics_x64.dll";     Sub = "Plugins\Fruity\Effects\Multiband Dynamics";        Name = "Multiband Dynamics" }',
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
        Set-Content -Path $copyScriptPath -Value ($copyScriptLines -join "`r`n") -Encoding ASCII

        $principal = New-Object Security.Principal.WindowsPrincipal([Security.Principal.WindowsIdentity]::GetCurrent())
        $isAdmin = $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)

        if ($isAdmin) {
            & $copyScriptPath
        } else {
            Write-Host "Requesting Administrator permission to copy DLLs into '$TargetFL'..." -ForegroundColor Yellow
            $shellExe = if (Get-Command pwsh -ErrorAction SilentlyContinue) { "pwsh.exe" } else { "powershell.exe" }
            $argList = "-NoProfile -ExecutionPolicy Bypass -File `"$copyScriptPath`""
            $proc = Start-Process $shellExe -Verb RunAs -ArgumentList $argList -Wait -PassThru
            if ($proc.ExitCode -ne 0) {
                throw "Elevated copy failed (exit code $($proc.ExitCode)). Close FL Studio first so DLLs are not locked."
            }
        }

        $PluginDb = Join-Path $env:USERPROFILE "Documents\Image-Line\FL Studio\Presets\Plugin database"
        if (Test-Path $PluginDb) {
            Get-ChildItem -Path $PluginDb -Recurse -Filter "Fruity Phat.*" -ErrorAction SilentlyContinue | Remove-Item -Force -ErrorAction SilentlyContinue
            Get-ChildItem -Path $PluginDb -Recurse -Filter "VIMH.*" -ErrorAction SilentlyContinue | Remove-Item -Force -ErrorAction SilentlyContinue
            Get-ChildItem -Path $PluginDb -Recurse -Filter "Fruity Wrap.*" -ErrorAction SilentlyContinue | Remove-Item -Force -ErrorAction SilentlyContinue
            @(
                "Generators\Fruity Wavetable.png",
                "Effects\Fruity Warp Distortion.png",
                "Effects\Fruity Unison.png",
                "Effects\Multiband Dynamics.png"
            ) | ForEach-Object {
                $p = Join-Path $PluginDb $_
                if (Test-Path $p) { Remove-Item -Force $p -ErrorAction SilentlyContinue }
            }
        }

        Write-Host ""
        Write-Host "[OK] Installed v0.1.10 beta (Fruity Wavetable, Fruity Warp Distortion, Fruity Unison, Multiband Dynamics) into:" -ForegroundColor Green
        Write-Host "     $TargetFL" -ForegroundColor Green
        Write-Host "Open FL Studio -> Options -> Manage plugins -> 'Find installed plugins' once to register Fruity Warp Distortion!" -ForegroundColor Cyan
    } finally {
        Remove-Item -Recurse -Force $StagingDir -ErrorAction SilentlyContinue
    }
}

Invoke-FruityWavetableInstall
