# Generate local SimSun bitmaps: ASCII, CJK punctuation, basic CJK, fullwidth forms.
Add-Type -AssemblyName System.Drawing
$target = Join-Path $PSScriptRoot '../components/epaper_driver/fonts/font16.bin'
$bitmap = [System.Drawing.Bitmap]::new(16,16)
$graphics = [System.Drawing.Graphics]::FromImage($bitmap)
$graphics.TextRenderingHint = [System.Drawing.Text.TextRenderingHint]::SingleBitPerPixelGridFit
$font = [System.Drawing.Font]::new('SimSun',16,[System.Drawing.FontStyle]::Regular,[System.Drawing.GraphicsUnit]::Pixel)
$format = [System.Drawing.StringFormat]::GenericTypographic.Clone()
$format.FormatFlags = $format.FormatFlags -bor [System.Drawing.StringFormatFlags]::NoWrap -bor [System.Drawing.StringFormatFlags]::NoClip
$stream = [System.IO.File]::Create($target)
try {
    foreach ($range in @(@(0x20,0x7e),@(0x3000,0x303f),@(0x4e00,0x9fff),@(0xff00,0xffef))) {
        for ($code=$range[0]; $code -le $range[1]; $code++) {
            $graphics.Clear([System.Drawing.Color]::White)
            $graphics.DrawString([string][char]$code,$font,[System.Drawing.Brushes]::Black,[single]0,[single]0,$format)
            for ($y=0; $y -lt 16; $y++) {
                for ($b=0; $b -lt 2; $b++) {
                    $value=0
                    for ($bit=0; $bit -lt 8; $bit++) {
                        if ($bitmap.GetPixel($b*8+$bit,$y).R -lt 128) { $value=$value -bor (0x80 -shr $bit) }
                    }
                    $stream.WriteByte([byte]$value)
                }
            }
        }
    }
} finally { $stream.Dispose(); $format.Dispose(); $font.Dispose(); $graphics.Dispose(); $bitmap.Dispose() }
Write-Output ('Font generated: ' + $target)
