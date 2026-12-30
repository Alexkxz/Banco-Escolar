$ErrorActionPreference = 'Stop'
Write-Output "PID=$PID; proposito=comprobar dimensiones y alfa; cierre=al terminar el script"
Add-Type -AssemblyName System.Drawing
$root = $PSScriptRoot
$manifest = Get-Content -LiteralPath (Join-Path $root 'manifest.json') -Raw -Encoding UTF8 | ConvertFrom-Json
$rows = [int][Math]::Ceiling($manifest.Count / 4.0)
$sheet = New-Object System.Drawing.Bitmap(1280, ($rows * 210))
$g = [System.Drawing.Graphics]::FromImage($sheet)
$font = New-Object System.Drawing.Font('Segoe UI', 10)
$navy = [System.Drawing.ColorTranslator]::FromHtml('#142B49')
$brush = New-Object System.Drawing.SolidBrush($navy)
$results = @()
try {
    $g.Clear([System.Drawing.Color]::White)
    for ($i = 0; $i -lt $manifest.Count; $i++) {
        $item = $manifest[$i]
        $path = Join-Path $root $item.archivo
        $image = New-Object System.Drawing.Bitmap($path)
        try {
            if ($image.Width -ne $item.tamano -or $image.Height -ne $item.tamano) { throw "Dimensiones incorrectas: $path" }
            $transparent = 0
            $visible = 0
            for ($y=0; $y -lt $image.Height; $y++) {
                for ($x=0; $x -lt $image.Width; $x++) {
                    $alpha = $image.GetPixel($x,$y).A
                    $pixel = $image.GetPixel($x,$y)
                    if ($alpha -gt 0 -and ($pixel.R -ne 255 -or $pixel.G -ne 255 -or $pixel.B -ne 255)) { throw "Pixel no blanco: $path" }
                    if ($alpha -eq 0) { $transparent++ }
                    if ($alpha -gt 0) { $visible++ }
                }
            }
            if ($transparent -eq 0 -or $visible -eq 0) { throw "Alfa o contenido incorrecto: $path" }
            $left = ($i % 4) * 320
            $top = [int][Math]::Floor($i / 4) * 210
            $g.FillRectangle($brush, ($left+160), $top, 150, 150)
            $offset = [int]((150 - $image.Width) / 2)
            $circleBrush = [System.Drawing.SolidBrush]::new([System.Drawing.ColorTranslator]::FromHtml('#2563EB'))
            try {
                $g.FillEllipse($circleBrush,($left+$offset-8),($top+$offset-8),80,80)
                $g.FillEllipse($circleBrush,($left+160+$offset-8),($top+$offset-8),80,80)
            } finally { $circleBrush.Dispose() }
            $g.DrawImageUnscaled($image, ($left+$offset), ($top+$offset))
            $g.DrawImageUnscaled($image, ($left+160+$offset), ($top+$offset))
            $label = [System.IO.Path]::GetFileName($path)
            $g.DrawString($label, $font, $brush, [single]($left+5), [single]($top+157))
            $g.DrawString("$($item.tamano) x $($item.tamano) px", $font, $brush, [single]($left+5), [single]($top+178))
            $results += [PSCustomObject]@{archivo=$item.archivo;ancho=$image.Width;alto=$image.Height;pixeles_transparentes=$transparent;bytes=(Get-Item -LiteralPath $path).Length}
        } finally { $image.Dispose() }
    }
    $sheet.Save((Join-Path $root 'vista_conjunto.png'), [System.Drawing.Imaging.ImageFormat]::Png)
    $results | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $root 'comprobacion.json') -Encoding UTF8
    Write-Output "PASS: $($results.Count) PNG con dimensiones exactas y transparencia real."
} finally {
    $font.Dispose()
    $brush.Dispose()
    $g.Dispose()
    $sheet.Dispose()
}
