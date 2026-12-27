# Fruity Wavetable & Dynamics Suite (v0.1.39 beta) - One-Command Windows Terminal Installer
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
    Write-Host "=== Fruity Wavetable & Dynamics Suite v0.1.39 beta - One-Command Installer ===" -ForegroundColor Cyan
    Write-Host "Detected FL Studio: $TargetFL" -ForegroundColor Gray
    if ($installDev) {
        Write-Host "Mode: Production + * Dev Live Hot-Reload plugins (FWT_DEV=1)" -ForegroundColor Yellow
    }

    $flProc = Get-Process -Name "FL64" -ErrorAction SilentlyContinue
    if ($flProc) {
        Write-Host "[WARNING] FL Studio (FL64.exe) is currently open!" -ForegroundColor Yellow
        Write-Host "          Close FL Studio before installing (or restart FL Studio afterward so the new v0.1.39 DLLs reload)." -ForegroundColor Yellow
    }

    $StagingDir = Join-Path $env:TEMP ("FruityWavetableSuite_" + [Guid]::NewGuid().ToString("N").Substring(0, 8))
    New-Item -ItemType Directory -Force -Path $StagingDir | Out-Null

    try {
        $zipUrl  = "https://github.com/Soffizlly/fruity-wavetable-suite/releases/download/v0.1.39-beta/FruityWavetableSuite-Win64.zip"
        $zipPath = Join-Path $StagingDir "FruityWavetableSuite-Win64.zip"
        $extract = Join-Path $StagingDir "bin"

        Write-Host "Downloading v0.1.39 beta native x64 binaries..." -ForegroundColor Yellow
        Invoke-WebRequest -Uri $zipUrl -OutFile $zipPath -UseBasicParsing
        Expand-Archive -Path $zipPath -DestinationPath $extract -Force

        if ($installDev) {
            $devZipUrl  = "https://github.com/Soffizlly/fruity-wavetable-suite/releases/download/v0.1.39-beta/FruityWavetableSuite-Dev-Win64.zip"
            $devZipPath = Join-Path $StagingDir "FruityWavetableSuite-Dev-Win64.zip"
            Write-Host "Downloading v0.1.39 beta * Dev Hot-Reload binaries..." -ForegroundColor Yellow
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
            '  foreach ($legacySub in @("Plugins\Fruity\Effects\VIMH", "Plugins\Fruity\Effects\Fruity Phat", "Plugins\Fruity\Effects\Phat", "Plugins\Fruity\Effects\Fruity Wrap", "Plugins\Fruity\Generators\Fruity Wavetable", "Plugins\Fruity\Generators\Fruity Wavetable Dev", "Plugins\Fruity\Effects\Fruity Warp Distortion", "Plugins\Fruity\Effects\Fruity Warp Distortion Dev", "Plugins\Fruity\Effects\Fruity Unison", "Plugins\Fruity\Effects\Fruity Unison Dev")) {',
            '    $legacyDir = Join-Path $TargetFL $legacySub',
            '    if (Test-Path $legacyDir) { try { Remove-Item -Recurse -Force $legacyDir -ErrorAction Stop } catch { } }',
            '  }',
            '  $Items = @(',
            '    @{ Dll = "VFX Wavetable_x64.dll";          Sub = "Plugins\Fruity\Generators\VFX Wavetable";          Name = "VFX Wavetable" },',
            '    @{ Dll = "VFX Warp Distortion_x64.dll";    Sub = "Plugins\Fruity\Effects\VFX Warp Distortion";       Name = "VFX Warp Distortion" },',
            '    @{ Dll = "VFX Unison_x64.dll";             Sub = "Plugins\Fruity\Effects\VFX Unison";                Name = "VFX Unison" },',
            '    @{ Dll = "Fruity Unison (Legacy)_x64.dll"; Sub = "Plugins\Fruity\Effects\Fruity Unison (Legacy)";    Name = "Fruity Unison (Legacy)" },',
            '    @{ Dll = "Multiband Dynamics_x64.dll";     Sub = "Plugins\Fruity\Effects\Multiband Dynamics";        Name = "Multiband Dynamics" },',
            '    @{ Dll = "Fruity Phase Rotator_x64.dll";   Sub = "Plugins\Fruity\Effects\Fruity Phase Rotator";      Name = "Fruity Phase Rotator" }',
            '  )',
            '  if ($InstallDev) {',
            '    $Items += @(',
            '      @{ Dll = "VFX Wavetable Dev_x64.dll";          Sub = "Plugins\Fruity\Generators\VFX Wavetable Dev";       Name = "VFX Wavetable Dev" },',
            '      @{ Dll = "VFX Warp Distortion Dev_x64.dll";    Sub = "Plugins\Fruity\Effects\VFX Warp Distortion Dev";    Name = "VFX Warp Distortion Dev" },',
            '      @{ Dll = "VFX Unison Dev_x64.dll";             Sub = "Plugins\Fruity\Effects\VFX Unison Dev";             Name = "VFX Unison Dev" },',
            '      @{ Dll = "Fruity Unison (Legacy) Dev_x64.dll"; Sub = "Plugins\Fruity\Effects\Fruity Unison (Legacy) Dev"; Name = "Fruity Unison (Legacy) Dev" },',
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

        $sharedData = (Get-ItemProperty -Path "HKCU:\Software\Image-Line\Shared\Paths" -ErrorAction SilentlyContinue).'Shared data'
        if (-not $sharedData) { $sharedData = Join-Path ([Environment]::GetFolderPath("MyDocuments")) "Image-Line" }
        $dbRoot = Join-Path $sharedData "FL Studio\Presets\Plugin database"
        if (Test-Path $dbRoot) {
            foreach ($stalePat in @("Fruity Phat.*", "VIMH.*", "Fruity Wrap.*", "Fruity Wavetable.*", "Fruity Wavetable Dev.*", "Fruity Warp Distortion.*", "Fruity Warp Distortion Dev.*", "Fruity Unison.*", "Fruity Unison Dev.*")) {
                Get-ChildItem -Path $dbRoot -Recurse -Force -Filter $stalePat -ErrorAction SilentlyContinue | Remove-Item -Force -ErrorAction SilentlyContinue
            }
            function New-NativeFruityFstBytes([string]$Name, [bool]$IsGen) {
                $u16 = [Text.Encoding]::Unicode.GetBytes($Name + "`0")
                $lenVar = New-Object System.Collections.Generic.List[byte]
                $rem = $u16.Length
                while ($rem -ge 0x80) { $lenVar.Add([byte](($rem -band 0x7F) -bor 0x80)); $rem = $rem -shr 7 }
                $lenVar.Add([byte]($rem -band 0x7F))
                $d4 = New-Object byte[] 52
                $d4[8] = 2
                if ($IsGen) { $d4[16] = 0x10 }
                $p = New-Object System.Collections.Generic.List[byte]
                $p.AddRange([byte[]]@(0xC7,0x07,0x31,0x31,0x2E,0x35,0x2E,0x35,0x00,0x1C,0x01,0xC9))
                $p.AddRange($lenVar.ToArray())
                $p.AddRange($u16)
                $p.Add(0xD4); $p.Add(0x34)
                $p.AddRange($d4)
                $out = New-Object System.Collections.Generic.List[byte]
                $out.AddRange([byte[]]@(0x46,0x4C,0x68,0x64,0x06,0x00,0x00,0x00,0x30,0x00,0x02,0x00,0x30,0x00,0x46,0x4C,0x64,0x74))
                $out.AddRange([BitConverter]::GetBytes([uint32]$p.Count))
                $out.AddRange($p.ToArray())
                return $out.ToArray()
            }
            function Write-SuiteEntry([string]$Dir, [string]$Name, [bool]$IsGen, [string]$RelDll, [bool]$IsFav) {
                New-Item -ItemType Directory -Force -Path $Dir | Out-Null
                $fstPath = Join-Path $Dir ($Name + ".fst")
                $nfoPath = Join-Path $Dir ($Name + ".nfo")
                if (Test-Path -LiteralPath $nfoPath) {
                    $it = Get-Item -LiteralPath $nfoPath -Force
                    $it.Attributes = $it.Attributes -band (-bnot [IO.FileAttributes]::Hidden)
                }
                [IO.File]::WriteAllBytes($fstPath, (New-NativeFruityFstBytes $Name $IsGen))
                $cat = if ($IsGen) { "Generators" } else { "Effects" }
                $pc = if ($IsGen) { 3 } else { 2 }
                $pt = if ($IsGen) { 2 } else { 1 }
                $nfo = @(
                    "fileversion=2",
                    ("ps_name=" + $Name),
                    ("ps_presetfilename=%FLPluginDBPath%\Installed\" + $cat + "\Fruity\" + $Name + ".fst"),
                    "ps_files=1",
                    ("ps_file_name_0=" + $Name),
                    ("ps_file_filename_0=%FLPath%\" + $RelDll),
                    ("ps_file_plugclass_0=" + $pc),
                    ("ps_file_type_0=" + $pt),
                    "ps_file_bitsize_0=64",
                    "ps_file_arch_0=Intel",
                    "ps_file_scanflags_0=1",
                    "ps_file_vendorname_0=Image-Line"
                ) -join "`r`n"
                [IO.File]::WriteAllText($nfoPath, $nfo + "`r`n", [Text.Encoding]::ASCII)
                if (-not $IsFav) {
                    $it = Get-Item -LiteralPath $nfoPath -Force
                    $it.Attributes = $it.Attributes -bor [IO.FileAttributes]::Hidden
                }
            }
            $regItems = @(
                @{ Name = "VFX Wavetable";          Gen = $true;  Rel = "Plugins\Fruity\Generators\VFX Wavetable\VFX Wavetable_x64.dll";          Vfx = $true  },
                @{ Name = "VFX Warp Distortion";    Gen = $false; Rel = "Plugins\Fruity\Effects\VFX Warp Distortion\VFX Warp Distortion_x64.dll"; Vfx = $true  },
                @{ Name = "VFX Unison";             Gen = $false; Rel = "Plugins\Fruity\Effects\VFX Unison\VFX Unison_x64.dll";                   Vfx = $true  },
                @{ Name = "Fruity Unison (Legacy)"; Gen = $false; Rel = "Plugins\Fruity\Effects\Fruity Unison (Legacy)\Fruity Unison (Legacy)_x64.dll"; Vfx = $false },
                @{ Name = "Multiband Dynamics";     Gen = $false; Rel = "Plugins\Fruity\Effects\Multiband Dynamics\Multiband Dynamics_x64.dll";   Vfx = $false },
                @{ Name = "Fruity Phase Rotator";   Gen = $false; Rel = "Plugins\Fruity\Effects\Fruity Phase Rotator\Fruity Phase Rotator_x64.dll"; Vfx = $false }
            )
            if ($installDev) {
                $regItems += @(
                    @{ Name = "VFX Wavetable Dev";          Gen = $true;  Rel = "Plugins\Fruity\Generators\VFX Wavetable Dev\VFX Wavetable Dev_x64.dll";          Vfx = $true  },
                    @{ Name = "VFX Warp Distortion Dev";    Gen = $false; Rel = "Plugins\Fruity\Effects\VFX Warp Distortion Dev\VFX Warp Distortion Dev_x64.dll"; Vfx = $true  },
                    @{ Name = "VFX Unison Dev";             Gen = $false; Rel = "Plugins\Fruity\Effects\VFX Unison Dev\VFX Unison Dev_x64.dll";                   Vfx = $true  },
                    @{ Name = "Fruity Unison (Legacy) Dev"; Gen = $false; Rel = "Plugins\Fruity\Effects\Fruity Unison (Legacy) Dev\Fruity Unison (Legacy) Dev_x64.dll"; Vfx = $false },
                    @{ Name = "Multiband Dynamics Dev";     Gen = $false; Rel = "Plugins\Fruity\Effects\Multiband Dynamics Dev\Multiband Dynamics Dev_x64.dll";   Vfx = $false },
                    @{ Name = "Fruity Phase Rotator Dev";   Gen = $false; Rel = "Plugins\Fruity\Effects\Fruity Phase Rotator Dev\Fruity Phase Rotator Dev_x64.dll"; Vfx = $false }
                )
            }
            foreach ($r in $regItems) {
                $cat = if ($r.Gen) { "Generators" } else { "Effects" }
                $instDir = Join-Path $dbRoot ("Installed\" + $cat + "\Fruity")
                Write-SuiteEntry $instDir $r.Name $r.Gen $r.Rel $false
                $favBase = Join-Path $dbRoot $cat
                if ($r.Vfx) {
                    foreach ($ext in @(".fst", ".nfo")) {
                        $staleRoot = Join-Path $favBase ($r.Name + $ext)
                        if (Test-Path -LiteralPath $staleRoot) {
                            Remove-Item -LiteralPath $staleRoot -Force -ErrorAction SilentlyContinue
                        }
                    }
                    Write-SuiteEntry (Join-Path $dbRoot ($cat + "\Patcher")) $r.Name $r.Gen $r.Rel $true
                } else {
                    $existing = if (Test-Path $favBase) { Get-ChildItem -Path $favBase -Recurse -Force -Filter ($r.Name + ".fst") -ErrorAction SilentlyContinue | Select-Object -First 1 } else { $null }
                    if ($existing) {
                        Write-SuiteEntry $existing.DirectoryName $r.Name $r.Gen $r.Rel $true
                    } else {
                        Write-SuiteEntry $favBase $r.Name $r.Gen $r.Rel $true
                    }
                }
            }
            Write-Host "[OK] Zero-scan registered suite entries into FL Studio Plugin Database!" -ForegroundColor Cyan
        }

        Write-Host ""
        if ($installDev) {
            Write-Host "[OK] Verified SHA256 & Installed v0.1.39 beta (6 standard + 6 * Dev plugins) into:" -ForegroundColor Green
        } else {
            Write-Host "[OK] Verified SHA256 & Installed v0.1.39 beta (6 standard plugins) into:" -ForegroundColor Green
        }
        Write-Host "     $TargetFL" -ForegroundColor Green
        Write-Host "Restart FL Studio completely so the new v0.1.39 beta DLLs load (0 scan time)!" -ForegroundColor Cyan
    } finally {
        Remove-Item -Recurse -Force $StagingDir -ErrorAction SilentlyContinue
    }
}

Invoke-FruityWavetableInstall
