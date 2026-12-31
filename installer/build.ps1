param(
    [Parameter(Mandatory=$true)][string]$Package,
    [Parameter(Mandatory=$true)][string]$Output,
    [string]$Makensis = 'makensis.exe'
)
$ErrorActionPreference = 'Stop'
$compiler = Join-Path $env:WINDIR 'Microsoft.NET\Framework64\v4.0.30319\csc.exe'
$packagePath = (Resolve-Path $Package).Path
$env:BUNDLE_OUTPUT = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Output)
$env:BUNDLE_WORK = Join-Path $env:TEMP ('BundleSetup-' + [guid]::NewGuid())
$staging = New-Item -ItemType Directory -Path $env:BUNDLE_WORK
try {
    $arguments = @('/nologo', '/target:exe', '/platform:x64', '/optimize+', '/codepage:65001',
        '/reference:System.IO.Compression.dll', '/reference:System.IO.Compression.FileSystem.dll',
        "/out:$env:BUNDLE_WORK\Install.exe", "/resource:$packagePath,bundle.zip",
        "$PSScriptRoot\Bundle.cs", "$PSScriptRoot\Install.cs")
    & $compiler @arguments
    if ($LASTEXITCODE -ne 0) { throw 'Plugin installer compilation failed.' }
    & "$PSScriptRoot\Artwork.ps1" -Target $staging.FullName
    $cmake = Get-Content "$PSScriptRoot/../CMakeLists.txt" -Raw
    if ($cmake -notmatch 'project\(FruityWavetableSuite VERSION ([0-9.]+)') { throw "Missing version" }
    & $Makensis /V3 "/DVERSION=$($Matches[1])" "$PSScriptRoot\Setup.nsi"
    if ($LASTEXITCODE -ne 0) { throw 'NSIS compilation failed.' }
} finally {
    $staging.Delete($true)
}
