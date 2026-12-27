# Fruity Wavetable & Dynamics Suite (v0.1.40 beta) - Local Build Windows Installer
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
if ((Test-Path (Join-Path $ResolvedBuild "Release\VFX Wavetable_x64.dll")) -and -not (Test-Path (Join-Path $ResolvedBuild "VFX Wavetable_x64.dll"))) {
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
        'foreach ($legacySub in @("Plugins\Fruity\Effects\VIMH", "Plugins\Fruity\Effects\Fruity Phat", "Plugins\Fruity\Effects\Phat", "Plugins\Fruity\Effects\Fruity Wrap", "Plugins\Fruity\Generators\Fruity Wavetable", "Plugins\Fruity\Generators\Fruity Wavetable Dev", "Plugins\Fruity\Effects\Fruity Warp Distortion", "Plugins\Fruity\Effects\Fruity Warp Distortion Dev", "Plugins\Fruity\Effects\Fruity Unison", "Plugins\Fruity\Effects\Fruity Unison Dev")) {',
        '  $legacyDir = Join-Path $TargetFL $legacySub',
        '  if (Test-Path $legacyDir) { try { Remove-Item -Recurse -Force $legacyDir -ErrorAction Stop } catch { } }',
        '}',
        '$Items = @(',
        '  @{ Dll = "VFX Wavetable_x64.dll";          Sub = "Plugins\Fruity\Generators\VFX Wavetable";          Name = "VFX Wavetable";          Optional = $false },',
        '  @{ Dll = "VFX Warp Distortion_x64.dll";    Sub = "Plugins\Fruity\Effects\VFX Warp Distortion";       Name = "VFX Warp Distortion";    Optional = $false },',
        '  @{ Dll = "VFX Unison_x64.dll";             Sub = "Plugins\Fruity\Effects\VFX Unison";                Name = "VFX Unison";             Optional = $false },',
        '  @{ Dll = "Fruity Unison (Legacy)_x64.dll"; Sub = "Plugins\Fruity\Effects\Fruity Unison (Legacy)";    Name = "Fruity Unison (Legacy)"; Optional = $false },',
        '  @{ Dll = "Multiband Dynamics_x64.dll";     Sub = "Plugins\Fruity\Effects\Multiband Dynamics";        Name = "Multiband Dynamics";     Optional = $false },',
        '  @{ Dll = "Fruity Phase Rotator_x64.dll";   Sub = "Plugins\Fruity\Effects\Fruity Phase Rotator";      Name = "Fruity Phase Rotator";   Optional = $false }',
        ')',
        'if ($IncludeDev) {',
        '  $Items += @(',
        '    @{ Dll = "VFX Wavetable Dev_x64.dll";          Sub = "Plugins\Fruity\Generators\VFX Wavetable Dev";       Name = "VFX Wavetable Dev";          Optional = $true },',
        '    @{ Dll = "VFX Warp Distortion Dev_x64.dll";    Sub = "Plugins\Fruity\Effects\VFX Warp Distortion Dev";    Name = "VFX Warp Distortion Dev";    Optional = $true },',
        '    @{ Dll = "VFX Unison Dev_x64.dll";             Sub = "Plugins\Fruity\Effects\VFX Unison Dev";             Name = "VFX Unison Dev";             Optional = $true },',
        '    @{ Dll = "Fruity Unison (Legacy) Dev_x64.dll"; Sub = "Plugins\Fruity\Effects\Fruity Unison (Legacy) Dev"; Name = "Fruity Unison (Legacy) Dev"; Optional = $true },',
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
    Write-Host "[OK] Installed v0.1.40 beta DLLs into $TargetFL" -ForegroundColor Green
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
        if ($IncludeDev) {
            $regItems += @(
                @{ Name = "VFX Wavetable Dev";          Gen = $true;  Rel = "Plugins\Fruity\Generators\VFX Wavetable Dev\VFX Wavetable Dev_x64.dll";          Vfx = $true  },
                @{ Name = "VFX Warp Distortion Dev";    Gen = $false; Rel = "Plugins\Fruity\Effects\VFX Warp Distortion Dev\VFX Warp Distortion Dev_x64.dll"; Vfx = $true  },
                @{ Name = "VFX Unison Dev";             Gen = $false; Rel = "Plugins\Fruity\Effects\VFX Unison Dev\VFX Unison Dev_x64.dll";                   Vfx = $true  },
                @{ Name = "Fruity Unison (Legacy) Dev"; Gen = $false; Rel = "Plugins\Fruity\Effects\Fruity Unison (Legacy) Dev\Fruity Unison (Legacy) Dev_x64.dll"; Vfx = $false },
                @{ Name = "Multiband Dynamics Dev";     Gen = $false; Rel = "Plugins\Fruity\Effects\Multiband Dynamics Dev\Multiband Dynamics Dev_x64.dll";   Vfx = $false },
                @{ Name = "Fruity Phase Rotator Dev";   Gen = $false; Rel = "Plugins\Fruity\Effects\Fruity Phase Rotator Dev\Fruity Phase Rotator Dev_x64.dll"; Vfx = $false }
            )
        }
        $regCount = 0
        foreach ($r in $regItems) {
            if (-not (Test-Path (Join-Path $TargetFL $r.Rel))) { continue }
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
            $regCount++
        }
        Write-Host "[OK] Zero-scan registered $regCount plugins into FL Studio Plugin Database!" -ForegroundColor Cyan
    }
} finally {
    Remove-Item -Recurse -Force $StagingDir -ErrorAction SilentlyContinue
}
