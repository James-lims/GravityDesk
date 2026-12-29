# Draw three blocks and a falling arrow directly into a multi-resolution Windows icon.
Add-Type -AssemblyName System.Drawing
$sizes=16,20,24,32,40,48,64,128,256
$images=@()
foreach($size in $sizes){
    $bmp = New-Object System.Drawing.Bitmap $size,$size
    $g=[System.Drawing.Graphics]::FromImage($bmp)
    $g.SmoothingMode='AntiAlias'
    $g.ScaleTransform($size/128.0,$size/128.0)
    function Add-Block([int]$x,[int]$y,[int]$w,[int]$h,[int]$r,[string]$color){
        $path=New-Object System.Drawing.Drawing2D.GraphicsPath
        $path.AddArc($x,$y,$r,$r,180,90)
        $path.AddArc(($x+$w-$r),$y,$r,$r,270,90)
        $path.AddArc(($x+$w-$r),($y+$h-$r),$r,$r,0,90)
        $path.AddArc($x,($y+$h-$r),$r,$r,90,90)
        $path.CloseFigure()
        $brush=New-Object System.Drawing.SolidBrush ([System.Drawing.ColorTranslator]::FromHtml($color))
        $g.FillPath($brush,$path)
        $brush.Dispose()
        $path.Dispose()
    }
    Add-Block 3 3 122 122 52 '#172138'
    Add-Block 22 74 38 32 14 '#72E7CE'
    Add-Block 68 74 38 32 14 '#649AFE'
    $g.TranslateTransform(41,45)
    $g.RotateTransform(14)
    Add-Block -17 -17 34 34 14 '#FFB552'
    $g.ResetTransform()
    $g.ScaleTransform($size/128.0,$size/128.0)
    $pen=New-Object System.Drawing.Pen ([System.Drawing.Color]::White),9
    $pen.StartCap='Round'
    $pen.EndCap='Round'
    $g.DrawLine($pen,87,24,87,58)
    $g.DrawLine($pen,73,44,87,58)
    $g.DrawLine($pen,101,44,87,58)
    $pen.Dispose()
    $stream=New-Object System.IO.MemoryStream
    $bmp.Save($stream,[System.Drawing.Imaging.ImageFormat]::Png)
    $images+=,($stream.ToArray())
    $stream.Dispose()
    $bmp.Dispose()
    $g.Dispose()
}
$writer=New-Object System.IO.BinaryWriter ([System.IO.File]::Create((Join-Path $PSScriptRoot 'gravity.ico')))
$writer.Write([uint16]0)
$writer.Write([uint16]1)
$writer.Write([uint16]$sizes.Count)
$offset=6+$sizes.Count*16
for($i=0;$i -lt $sizes.Count;$i++){
    $writer.Write([byte]($sizes[$i]%256))
    $writer.Write([byte]($sizes[$i]%256))
    $writer.Write([uint16]0)
    $writer.Write([uint16]1)
    $writer.Write([uint16]32)
    $writer.Write([int]$images[$i].Length)
    $writer.Write([int]$offset)
    $offset+=$images[$i].Length
}
foreach($image in $images){ $writer.Write([byte[]]$image) }
$writer.Dispose()
