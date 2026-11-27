# Local bitmap font

`font16.bin` is generated from the Windows-installed SimSun font by
`powershell -ExecutionPolicy Bypass -File tools/Generate-Font.ps1` from the project root.
Font usage/distribution is subject to the source font license. To distribute with an
alternative font, adapt the generator's font family to an appropriately licensed font.
The file is embedded in flash; no filesystem upload is required.

Ranges in order: U+0020..007E, U+3000..303F, U+4E00..9FFF, U+FF00..FFEF.
Each glyph occupies 32 bytes: 16 rows, two bytes per row, MSB first, 1 = ink.
ASCII advances 8 pixels; other characters advance 16. Base height: 16 pixels.
