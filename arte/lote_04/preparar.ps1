$ErrorActionPreference = 'Stop'
Write-Output "PID=$PID; proposito=exportar PNG y catalogo; cierre=al terminar el script"
Add-Type -AssemblyName System.Drawing
$root = $PSScriptRoot
$manifest = Get-Content -LiteralPath (Join-Path $root 'manifest.json') -Raw -Encoding UTF8 | ConvertFrom-Json
foreach ($item in $manifest) {
    $sourcePath = Join-Path $root $item.original
    $targetPath = Join-Path $root $item.archivo
    New-Item -ItemType Directory -Path (Split-Path $targetPath) -Force | Out-Null
    $source = [System.Drawing.Image]::FromFile($sourcePath)
    $bitmap = New-Object System.Drawing.Bitmap($item.tamano, $item.tamano, [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $graphics = [System.Drawing.Graphics]::FromImage($bitmap)
    try {
        $graphics.Clear([System.Drawing.Color]::Transparent)
        $graphics.CompositingMode = [System.Drawing.Drawing2D.CompositingMode]::SourceCopy
        $graphics.CompositingQuality = [System.Drawing.Drawing2D.CompositingQuality]::HighQuality
        $graphics.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
        $graphics.PixelOffsetMode = [System.Drawing.Drawing2D.PixelOffsetMode]::HighQuality
        $graphics.DrawImage($source, 0, 0, $item.tamano, $item.tamano)
        $bitmap.Save($targetPath, [System.Drawing.Imaging.ImageFormat]::Png)
    } finally {
        $graphics.Dispose()
        $bitmap.Dispose()
        $source.Dispose()
    }
}
$cards = foreach ($item in $manifest) {
    $path = $item.archivo.Replace('\','/')
    $motionClass = if ($path.EndsWith('/icono_transfiriendo.png')) { 'spin' } else { '' }
    "<article><div class='samples'><div class='light'><img class='$motionClass' src='$path' width='$($item.tamano)' height='$($item.tamano)'></div><div class='dark'><img class='$motionClass' src='$path' width='$($item.tamano)' height='$($item.tamano)'></div></div><p>$([System.IO.Path]::GetFileName($path))</p><small>$($item.tamano) x $($item.tamano) px</small></article>"
}
$html = @"
<!doctype html><html lang='es'><meta charset='utf-8'><title>Banco Escolar - Arte, lote 4</title><style>body{font:15px system-ui;background:#e9f0f8;color:#142b49;margin:28px}main{display:grid;grid-template-columns:repeat(auto-fit,minmax(290px,1fr));gap:16px}article{padding:16px;background:white;border-radius:16px}p{margin:10px 0;overflow-wrap:anywhere}.samples{display:flex;gap:8px}.samples div{display:flex;align-items:center;justify-content:center;width:140px;height:145px;border-radius:10px}.light{background:#f5f9ff;border:1px solid #dae4f0}.dark{background:#142b49}img{object-fit:contain}small{color:#52677f}</style><h1>Banco Escolar · Arte · Lote 4</h1><p>6 PNG. Cada recurso se muestra a su tamaño real, sobre fondo claro y oscuro. Pendiente de aprobación visual e integración por Diseño.</p><main>$($cards -join "`n")</main></html>
"@
$motionStyle = '<style>.spin{animation:giro 1.1s linear infinite;transform-origin:50% 50%}@keyframes giro{to{transform:rotate(360deg)}}@media(prefers-reduced-motion:reduce){.spin{animation:none}}</style>'
$html = $html.Replace('</style>', ('</style>' + $motionStyle))
[System.IO.File]::WriteAllText((Join-Path $root 'catalogo.html'), $html, [System.Text.UTF8Encoding]::new($false))
Write-Output "Preparados $($manifest.Count) PNG y catalogo.html"
