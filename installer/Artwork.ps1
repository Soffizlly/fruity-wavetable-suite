param([string]$Target)
Add-Type -AssemblyName System.Drawing
$assets = Join-Path $PSScriptRoot 'assets'
$preview = [Drawing.Image]::FromFile((Join-Path $assets 'dynamics.png'))
function Save-Preview($name, $width, $height, $source) {
    $bitmap = [Drawing.Bitmap]::new($width, $height, [Drawing.Imaging.PixelFormat]::Format24bppRgb)
    $graphics = [Drawing.Graphics]::FromImage($bitmap)
    $graphics.InterpolationMode = [Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
    $graphics.DrawImage($preview, [Drawing.Rectangle]::new(0,0,$width,$height), $source, [Drawing.GraphicsUnit]::Pixel)
    $bitmap.Save((Join-Path $Target "$name.bmp"), [Drawing.Imaging.ImageFormat]::Bmp)
    $graphics.Dispose()
    $bitmap.Dispose()
}
Save-Preview Side 164 314 ([Drawing.Rectangle]::new(462,0,460,880))
Save-Preview Header 150 57 ([Drawing.Rectangle]::new(340,0,842,320))
$preview.Dispose()
