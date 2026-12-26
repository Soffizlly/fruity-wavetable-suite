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
    Write-Host "`nSuccessfully installed Fruity Wavetable Suite v0.1.34 beta into FL Studio 2026!" -ForegroundColor Green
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

$sharedData = (Get-ItemProperty -Path "HKCU:\Software\Image-Line\Shared\Paths" -ErrorAction SilentlyContinue).'Shared data'
if (-not $sharedData) { $sharedData = Join-Path ([Environment]::GetFolderPath("MyDocuments")) "Image-Line" }
$dbRoot = Join-Path $sharedData "FL Studio\Presets\Plugin database"
if (Test-Path $dbRoot) {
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
    $regCount = 0
    foreach ($p in $Plugins) {
        $dstFile = Join-Path $p.Dest $p.Dll
        if (-not (Test-Path $dstFile)) { continue }
        $isGen = ($p.Dest -like "*\Generators\*")
        $isVfx = ($p.Name -like "VFX *")
        $cat = if ($isGen) { "Generators" } else { "Effects" }
        $rel = $dstFile.Substring($FLRoot.Length).TrimStart('\')
        $instDir = Join-Path $dbRoot ("Installed\" + $cat + "\Fruity")
        Write-SuiteEntry $instDir $p.Name $isGen $rel $false
        $favBase = Join-Path $dbRoot $cat
        $existing = if (Test-Path $favBase) { Get-ChildItem -Path $favBase -Recurse -Force -Filter ($p.Name + ".fst") -ErrorAction SilentlyContinue | Select-Object -First 1 } else { $null }
        if ($existing) {
            Write-SuiteEntry $existing.DirectoryName $p.Name $isGen $rel $true
        } elseif ($isVfx -and (Test-Path (Join-Path $dbRoot "Effects\Patcher"))) {
            Write-SuiteEntry (Join-Path $dbRoot "Effects\Patcher") $p.Name $isGen $rel $true
        } else {
            Write-SuiteEntry $favBase $p.Name $isGen $rel $true
        }
        $regCount++
    }
    Write-Host "`nZero-scan registered $regCount plugins into FL Studio Plugin Database (no rescan needed)!" -ForegroundColor Green
}

Write-Host "`nDone! Restart FL Studio to use v0.1.34 beta immediately (0 scan time)." -ForegroundColor Cyan
