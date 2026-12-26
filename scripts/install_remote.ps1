# Fruity Wavetable & Dynamics Suite (v0.1.33 beta) - One-Command Windows Terminal Installer
# Usage:
#   irm https://raw.githubusercontent.com/Soffizlly/fruity-wavetable-suite/main/scripts/install_remote.ps1 | iex
# Optional * Dev live hot-reload plugins:
#   $env:FWT_DEV="1"; irm https://raw.githubusercontent.com/Soffizlly/fruity-wavetable-suite/main/scripts/install_remote.ps1 | iex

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

    $installDev = ($env:FWT_DEV -eq "1")

    Write-Host ""
    Write-Host "=== Fruity Wavetable & Dynamics Suite v0.1.33 beta - One-Command Installer ===" -ForegroundColor Cyan
    Write-Host "Detected FL Studio: $TargetFL" -ForegroundColor Gray
    if ($installDev) {
        Write-Host "Mode: Production + * Dev Live Hot-Reload plugins (FWT_DEV=1)" -ForegroundColor Yellow
    }

    $flProc = Get-Process -Name "FL64" -ErrorAction SilentlyContinue
    if ($flProc) {
        Write-Host "[WARNING] FL Studio (FL64.exe) is currently open!" -ForegroundColor Yellow
        Write-Host "          Close FL Studio before installing (or restart FL Studio afterward so the new v0.1.33 DLLs reload)." -ForegroundColor Yellow
    }

    $StagingDir = Join-Path $env:TEMP ("FruityWavetableSuite_" + [Guid]::NewGuid().ToString("N").Substring(0, 8))
    New-Item -ItemType Directory -Force -Path $StagingDir | Out-Null

    try {
        $zipUrl  = "https://github.com/Soffizlly/fruity-wavetable-suite/releases/download/v0.1.33-beta/FruityWavetableSuite-Win64.zip"
        $zipPath = Join-Path $StagingDir "FruityWavetableSuite-Win64.zip"
        $extract = Join-Path $StagingDir "bin"

        Write-Host "Downloading v0.1.33 beta native x64 binaries..." -ForegroundColor Yellow
        Invoke-WebRequest -Uri $zipUrl -OutFile $zipPath -UseBasicParsing
        Expand-Archive -Path $zipPath -DestinationPath $extract -Force

        if ($installDev) {
            $devZipUrl  = "https://github.com/Soffizlly/fruity-wavetable-suite/releases/download/v0.1.33-beta/FruityWavetableSuite-Dev-Win64.zip"
            $devZipPath = Join-Path $StagingDir "FruityWavetableSuite-Dev-Win64.zip"
            Write-Host "Downloading v0.1.33 beta * Dev Hot-Reload binaries..." -ForegroundColor Yellow
            Invoke-WebRequest -Uri $devZipUrl -OutFile $devZipPath -UseBasicParsing
            Expand-Archive -Path $devZipPath -DestinationPath $extract -Force
        }

        $copyScriptPath = Join-Path $StagingDir "install_elevated_copy.ps1"
        $errLogPath     = Join-Path $StagingDir "install_error.txt"
        $devFlagStr     = if ($installDev) { '$true' } else { '$false' }
        $copyScriptLines = @(
            '$ErrorActionPreference = "Stop"',
            'try {',
            ('  $TargetFL = "' + $TargetFL + '"'),
            ('  $ExtractDir = "' + $extract + '"'),
            ('  $InstallDev = ' + $devFlagStr),
            '  foreach ($legacySub in @("Plugins\Fruity\Effects\VIMH", "Plugins\Fruity\Effects\Fruity Phat", "Plugins\Fruity\Effects\Phat", "Plugins\Fruity\Effects\Fruity Wrap")) {',
            '    $legacyDir = Join-Path $TargetFL $legacySub',
            '    if (Test-Path $legacyDir) { Remove-Item -Recurse -Force $legacyDir -ErrorAction SilentlyContinue }',
            '  }',
            '  $Items = @(',
            '    @{ Dll = "Fruity Wavetable_x64.dll";       Sub = "Plugins\Fruity\Generators\Fruity Wavetable";    Name = "Fruity Wavetable" },',
            '    @{ Dll = "Fruity Warp Distortion_x64.dll"; Sub = "Plugins\Fruity\Effects\Fruity Warp Distortion"; Name = "Fruity Warp Distortion" },',
            '    @{ Dll = "Fruity Unison_x64.dll";          Sub = "Plugins\Fruity\Effects\Fruity Unison";          Name = "Fruity Unison" },',
            '    @{ Dll = "Fruity Unison (Legacy)_x64.dll"; Sub = "Plugins\Fruity\Effects\Fruity Unison (Legacy)"; Name = "Fruity Unison (Legacy)" },',
            '    @{ Dll = "VFX Unison_x64.dll";             Sub = "Plugins\Fruity\Effects\VFX Unison";             Name = "VFX Unison" },',
            '    @{ Dll = "Multiband Dynamics_x64.dll";     Sub = "Plugins\Fruity\Effects\Multiband Dynamics";     Name = "Multiband Dynamics" },',
            '    @{ Dll = "Fruity Phase Rotator_x64.dll";   Sub = "Plugins\Fruity\Effects\Fruity Phase Rotator";   Name = "Fruity Phase Rotator" }',
            '  )',
            '  if ($InstallDev) {',
            '    $Items += @(',
            '      @{ Dll = "Fruity Wavetable Dev_x64.dll";       Sub = "Plugins\Fruity\Generators\Fruity Wavetable Dev";    Name = "Fruity Wavetable Dev" },',
            '      @{ Dll = "Fruity Warp Distortion Dev_x64.dll"; Sub = "Plugins\Fruity\Effects\Fruity Warp Distortion Dev"; Name = "Fruity Warp Distortion Dev" },',
            '      @{ Dll = "Fruity Unison Dev_x64.dll";          Sub = "Plugins\Fruity\Effects\Fruity Unison Dev";          Name = "Fruity Unison Dev" },',
            '      @{ Dll = "VFX Unison Dev_x64.dll";             Sub = "Plugins\Fruity\Effects\VFX Unison Dev";             Name = "VFX Unison Dev" },',
            '      @{ Dll = "Multiband Dynamics Dev_x64.dll";     Sub = "Plugins\Fruity\Effects\Multiband Dynamics Dev";     Name = "Multiband Dynamics Dev" },',
            '      @{ Dll = "Fruity Phase Rotator Dev_x64.dll";   Sub = "Plugins\Fruity\Effects\Fruity Phase Rotator Dev";   Name = "Fruity Phase Rotator Dev" }',
            '    )',
            '  }',
            '  foreach ($it in $Items) {',
            '    $src = Join-Path $ExtractDir $it.Dll',
            '    $dst = Join-Path $TargetFL $it.Sub',
            '    $dstFile = Join-Path $dst $it.Dll',
            '    if (-not (Test-Path $src)) { throw "Missing DLL: $src" }',
            '    New-Item -ItemType Directory -Force -Path $dst | Out-Null',
            '    Copy-Item -Force -Path $src -Destination $dstFile',
            '    $srcHash = (Get-FileHash -Path $src -Algorithm SHA256).Hash',
            '    $dstHash = (Get-FileHash -Path $dstFile -Algorithm SHA256).Hash',
            '    if ($srcHash -ne $dstHash) { throw "SHA256 mismatch after copying $($it.Dll)" }',
            '    Set-Content -Path (Join-Path $dst "Plugin.nfo") -Value ("ps_vendorname=Image-Line`r`nps_name=" + $it.Name) -Encoding ASCII',
            '  }',
            '} catch {',
            ('  Set-Content -Path "' + $errLogPath + '" -Value $_.Exception.Message -Encoding ASCII'),
            '  exit 1',
            '}'
        )
        Set-Content -Path $copyScriptPath -Value ($copyScriptLines -join "`r`n") -Encoding ASCII

        $principal = New-Object Security.Principal.WindowsPrincipal([Security.Principal.WindowsIdentity]::GetCurrent())
        $isAdmin = $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)

        if ($isAdmin) {
            $global:LASTEXITCODE = 0
            & $copyScriptPath
            if ($LASTEXITCODE -ne 0) {
                $msg = if (Test-Path $errLogPath) { Get-Content $errLogPath -Raw } else { "Copy failed." }
                throw "Failed to copy DLLs: $msg (Close FL Studio completely first so DLLs are not locked!)"
            }
        } else {
            Write-Host "Requesting Administrator permission to copy DLLs into '$TargetFL'..." -ForegroundColor Yellow
            $shellExe = if (Get-Command pwsh -ErrorAction SilentlyContinue) { "pwsh.exe" } else { "powershell.exe" }
            $argList = "-NoProfile -ExecutionPolicy Bypass -File `"$copyScriptPath`""
            $proc = Start-Process $shellExe -Verb RunAs -ArgumentList $argList -Wait -PassThru
            if ($proc.ExitCode -ne 0) {
                $msg = if (Test-Path $errLogPath) { (Get-Content $errLogPath -Raw).Trim() } else { "exit code $($proc.ExitCode)" }
                throw "Elevated copy failed ($msg). Close FL Studio completely first so DLLs are not locked!"
            }
        }

        $PluginDb = Join-Path $env:USERPROFILE "Documents\Image-Line\FL Studio\Presets\Plugin database"
        if (Test-Path $PluginDb) {
            Get-ChildItem -Path $PluginDb -Recurse -Filter "Fruity Phat.*" -ErrorAction SilentlyContinue | Remove-Item -Force -ErrorAction SilentlyContinue
            Get-ChildItem -Path $PluginDb -Recurse -Filter "VIMH.*" -ErrorAction SilentlyContinue | Remove-Item -Force -ErrorAction SilentlyContinue
            Get-ChildItem -Path $PluginDb -Recurse -Filter "Fruity Wrap.*" -ErrorAction SilentlyContinue | Remove-Item -Force -ErrorAction SilentlyContinue
        }

        Write-Host ""
        if ($installDev) {
            Write-Host "[OK] Verified SHA256 & Installed v0.1.33 beta (7 standard + 6 * Dev plugins) into:" -ForegroundColor Green
        } else {
            Write-Host "[OK] Verified SHA256 & Installed v0.1.33 beta (7 standard plugins) into:" -ForegroundColor Green
        }
        Write-Host "     $TargetFL" -ForegroundColor Green
        Write-Host "Restart FL Studio completely so the new v0.1.33 beta DLLs load in memory!" -ForegroundColor Cyan
    } finally {
        Remove-Item -Recurse -Force $StagingDir -ErrorAction SilentlyContinue
    }
}

Invoke-FruityWavetableInstall
