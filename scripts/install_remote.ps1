$ErrorActionPreference = 'Stop'
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
$repo = 'Soffizlly/fruity-wavetable-suite'
$name = 'FruityWavetableBundle-Windows-x64.exe'
Write-Host 'Fruity Wavetable Bundle by Soffizlly. No affiliation with Image-Line.'
if (Get-Process -Name FL64 -ErrorAction SilentlyContinue) { throw 'Close FL Studio before installing.' }
$release = Invoke-RestMethod "https://api.github.com/repos/$repo/releases/latest"
$asset = $release.assets | Where-Object name -eq $name
$url = "https://github.com/$repo/releases/download/$($release.tag_name)/$name"
if ($asset.browser_download_url -ne $url -or $asset.digest -notmatch '^sha256:[a-f0-9]{64}$') {
    throw 'The latest release has no verified Windows installer.'
}
$folder = New-Item -Type Directory -Path (Join-Path $env:TEMP ([guid]::NewGuid()))
try {
    $file = Join-Path $folder.FullName $name
    Write-Host "Downloading $($release.tag_name) for Windows x64..."
    Invoke-WebRequest -Uri $url -OutFile $file -UseBasicParsing
    if ("sha256:$((Get-FileHash $file -Algorithm SHA256).Hash)" -ne $asset.digest) { throw 'Checksum mismatch.' }
    $process = Start-Process -FilePath $file -ArgumentList '/S' -Wait -PassThru
    if ($process.ExitCode -ne 0) { throw "Setup failed with code $($process.ExitCode)." }
    Write-Host "Installed $($release.tag_name)."
} finally {
    $folder.Delete($true)
}
