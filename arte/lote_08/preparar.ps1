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
        # Normalizar RGB a blanco puro; conservar exactamente el alfa remuestreado.
        for ($y=0; $y -lt $bitmap.Height; $y++) {
            for ($x=0; $x -lt $bitmap.Width; $x++) {
                $a = $bitmap.GetPixel($x,$y).A
                $bitmap.SetPixel($x,$y,[System.Drawing.Color]::FromArgb($a,255,255,255))
            }
        }
        $bitmap.Save($targetPath, [System.Drawing.Imaging.ImageFormat]::Png)
    } finally {
        $graphics.Dispose()
        $bitmap.Dispose()
        $source.Dispose()
    }
}
$cards = foreach ($item in $manifest) {
    $path = $item.archivo.Replace('\','/')
    $palette = @('#DC2626','#2563EB','#15803D','#FACC15','#7C3AED','#0E7490','#DB2777','#475569')
    $names = @('Rojo','Azul','Verde','Amarillo','Morado','Turquesa','Rosa','Gris')
    $swatches = for ($i=0; $i -lt $palette.Count; $i++) { "<span title='$($names[$i])' style='background:$($palette[$i]);border-radius:50%;width:80px;height:80px;display:inline-flex;align-items:center;justify-content:center'><img src='$path' width='64' height='64' alt='$($names[$i])'></span>" }
    "<article><div class='samples'><div class='light'><span class='circle'><img src='$path' width='64' height='64'></span></div><div class='dark'><span class='circle'><img src='$path' width='64' height='64'></span></div></div><p>$([System.IO.Path]::GetFileName($path))</p><small>64 x 64 px · blanco sobre transparente</small><div class='swatches'>$($swatches -join '')</div></article>"
}
$html = @"
<!doctype html><html lang='es'><meta charset='utf-8'><title>Banco Escolar - Arte, lote 8</title><style>body{font:15px system-ui;background:#e9f0f8;color:#142b49;margin:28px}main{display:grid;grid-template-columns:repeat(auto-fit,minmax(290px,1fr));gap:16px}article{padding:16px;background:white;border-radius:16px}p{margin:10px 0;overflow-wrap:anywhere}.samples{display:flex;gap:8px}.samples div{display:flex;align-items:center;justify-content:center;width:140px;height:145px;border-radius:10px}.light{background:#f5f9ff;border:1px solid #dae4f0}.dark{background:#142b49}img{object-fit:contain}small{color:#52677f}</style><h1>Banco Escolar · Arte · Lote 8</h1><p>16 PNG. Cada recurso se muestra a su tamaño real, sobre fondo claro y oscuro. Pendiente de aprobación visual e integración por Diseño.</p><main>$($cards -join "`n")</main></html>
"@
$html = $html.Replace('</style>', '</style><style>.circle{display:flex;align-items:center;justify-content:center;background:#2563EB;border-radius:50%;width:80px;height:80px}.swatches{display:flex;flex-wrap:wrap;gap:8px;margin-top:12px}</style>')
$html = $html.Replace('<main>', '<p>Los círculos son fondos de prueba, no forman parte del PNG. Paleta de evaluation_model.cpp. Sobre amarillo, Diseño puede teñir usando on_vivid oscuro para mejorar contraste.</p><main>')
[System.IO.File]::WriteAllText((Join-Path $root 'catalogo.html'), $html, [System.Text.UTF8Encoding]::new($false))
Write-Output "Preparados $($manifest.Count) PNG y catalogo.html"
