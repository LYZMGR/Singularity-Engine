[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Exe,
    [Parameter(Mandatory)][string]$OutputDir,
    [Parameter(Mandatory)][ValidateSet('hardware','warp')][string]$Driver,
    [Parameter(Mandatory)][string]$Config
)
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
Add-Type -AssemblyName System.Drawing
New-Item -ItemType Directory -Path $OutputDir -Force | Out-Null
Set-Location -LiteralPath $OutputDir

function Assert-Condition($Condition, [string]$Message) {
    if (!$Condition) { throw $Message }
}

function Test-Result([string]$Name, [int]$Code, [string[]]$Expected) {
    $log = Get-Content -LiteralPath "$Name.log" -Raw -Encoding UTF8
    foreach ($part in @("build=$Config x64", "driver=$Driver ", 'scene=RGBA16F output=sRGB', "exit code=$Code") + $Expected) {
        Assert-Condition ($log.Contains($part)) "Missing '$part' in $Name.log"
    }
    if ($log.Contains('debug_layer=on')) {
        Assert-Condition ($log.Contains('D3D11 validation clean live_resources=0')) "Unclean shutdown in $Name.log"
    }
}

function Save-Frame([string]$Name, [string[]]$Options = @(), [int]$Frame = 1, [string]$Step = '1') {
    $start = [DateTime]::UtcNow
    & $Exe --driver $Driver --size 640 400 --fixed-dt $Step --frames $Frame --log "$Name.log" --capture $Frame "$Name.png" @Options
    Assert-Condition ($LASTEXITCODE -eq 0) "Cannot render $Name"
    Assert-Condition ((Get-Item -LiteralPath "$Name.png").LastWriteTimeUtc -ge $start) "Stale $Name.png"
    Test-Result $Name 0 @("capture frame=$Frame ", 'PBR light=', "stop reason=limit frames=$Frame")
}

function Get-Frame([string]$Name) {
    $image = [Drawing.Bitmap]::new((Resolve-Path -LiteralPath "$Name.png").Path)
    Assert-Condition ($image.Width -eq 640 -and $image.Height -eq 400) "Wrong size in $Name.png"
    return $image
}

function Compare-Frame([Drawing.Bitmap]$Reference, [string]$Name, [int]$Threshold, [int]$Minimum) {
    $image = Get-Frame $Name
    try {
        $changed = $total = $foreground = $sum = $max = 0
        for ($y = 2; $y -lt 400; $y += 4) {
            for ($x = 2; $x -lt 640; $x += 4) {
                $a = $Reference.GetPixel($x, $y)
                $b = $image.GetPixel($x, $y)
                if ($b.GetBrightness() -gt 0.28) { ++$foreground }
                $dr = $b.R - $a.R
                $dg = $b.G - $a.G
                $db = $b.B - $a.B
                $d = [Math]::Abs($dr) + [Math]::Abs($dg) + [Math]::Abs($db)
                if ($d -gt $Threshold) { ++$changed }
                if ($d -gt $max) { $max = $d }
                $sum += $dr + $dg + $db
                ++$total
            }
        }
        $stats = "$Name samples=$total foreground=$foreground delta_gt_$Threshold=$changed max_rgb=$max sum_rgb=$sum"
        Write-Host $stats
        Add-Content -LiteralPath pixels.log -Value $stats -Encoding UTF8
        Assert-Condition ($changed -ge $Minimum) "Too little change in $Name"
        if ($Name -eq 'repeat') {
            Assert-Condition ($max -le 6 -and $changed -le 16) 'Replaying the same pose changed pixels'
            Assert-Condition ($foreground -ge 900 -and $foreground -le 4200) 'Unexpected model coverage'
        }
        if ($Name -in @('dim', 'unlit', 'no-glow')) {
            Assert-Condition ($sum -lt 0) "Expected $Name to be darker"
        }
    } finally {
        $image.Dispose()
    }
}

function Test-Orbit {
    $copy = ([char]0x5947).ToString() + [char]0x70B9 + ' orbit.glb'
    Copy-Item -LiteralPath (Join-Path (Split-Path $Exe) 'assets/orbit.glb') -Destination $copy
    Save-Frame 'base'
    Test-Result 'base' 0 @('parts=9 images=1', 'tonemap=aces')
    Save-Frame 'rotated' @('--model', $copy) 3
    Test-Result 'rotated' 0 @("loading model=$copy", 'seconds=2.000000000')
    Save-Frame 'repeat' @() 5 '0.5'
    $base = Get-Frame 'base'
    $rotated = Get-Frame 'rotated'
    try {
        Compare-Frame $base 'rotated' 60 1200
        Compare-Frame $rotated 'repeat' 0 0
        Save-Frame 'matte' @('--roughness', '1')
        Compare-Frame $base 'matte' 25 450
        Save-Frame 'dielectric' @('--metallic', '0')
        Compare-Frame $base 'dielectric' 25 450
        Save-Frame 'dim' @('--exposure', '-2')
        Compare-Frame $base 'dim' 45 1600
        Save-Frame 'unlit' @('--light', '0')
        Compare-Frame $base 'unlit' 45 1400
        Save-Frame 'no-glow' @('--bloom', '0')
        Compare-Frame $base 'no-glow' 5 100
        Save-Frame 'no-curve' @('--tonemap', 'off')
        Compare-Frame $base 'no-curve' 25 1400
    } finally {
        $base.Dispose()
        $rotated.Dispose()
    }
    # Preserve the mesh but fail during material upload, after GPU resources exist.
    $path = (Resolve-Path -LiteralPath $copy).Path
    $bytes = [IO.File]::ReadAllBytes($path)
    $length = [BitConverter]::ToInt32($bytes, 12)
    $doc = [Text.Encoding]::UTF8.GetString($bytes, 20, $length) | ConvertFrom-Json
    $offset = 28 + $length + $doc.bufferViews[$doc.images[0].bufferView].byteOffset
    [Array]::Clear($bytes, $offset, 8)
    [IO.File]::WriteAllBytes($path, $bytes)
    & $Exe --driver $Driver --frames 1 --model $copy --log broken-image.log
    Assert-Condition ($LASTEXITCODE -eq 1) 'Expected corrupt GLB image to fail'
    Test-Result 'broken-image' 1 @('Decode GLB image')
    Remove-Item -LiteralPath $path
}

function New-MirrorFixture([string]$Name, [string]$Material, [switch]$Jpeg) {
    # Two front-facing quads with reflected U coordinates and a known constant swatch.
    $format = if ($Jpeg) { [Drawing.Imaging.ImageFormat]::Jpeg } else { [Drawing.Imaging.ImageFormat]::Png }
    $mime = if ($Jpeg) { 'image/jpeg' } else { 'image/png' }
    $swatch = [Drawing.Bitmap]::new(2, 2)
    $stream = [IO.MemoryStream]::new()
    try {
        foreach ($x in 0, 1) {
            foreach ($y in 0, 1) {
                $swatch.SetPixel($x, $y, [Drawing.Color]::FromArgb(44, 128, 220))
            }
        }
        $swatch.Save($stream, $format)
        $encoded = $stream.ToArray()
    } finally {
        $swatch.Dispose()
        $stream.Dispose()
    }
    $dataSize = 240 + $encoded.Length
    $doc = @"
{"asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":[0]}],"nodes":[{"mesh":0}],
"meshes":[{"primitives":[{"attributes":{"POSITION":0,"TEXCOORD_0":1},"material":0}]}],
"materials":[$Material],
"textures":[{"source":0}],"images":[{"mimeType":"$mime","bufferView":1}],
"buffers":[{"byteLength":$dataSize}],
"bufferViews":[{"buffer":0,"byteLength":240,"byteStride":20},{"buffer":0,"byteOffset":240,"byteLength":$($encoded.Length)}],
"accessors":[{"bufferView":0,"componentType":5126,"count":12,"type":"VEC3","min":[-1,-0.6,0],"max":[1,0.6,0]},
{"bufferView":0,"componentType":5126,"count":12,"type":"VEC2","byteOffset":12}]}
"@
    while ($doc.Length % 4) { $doc += ' ' }
    $padding = (4 - $dataSize % 4) % 4
    $writer = [IO.BinaryWriter]::new([IO.File]::Create((Join-Path $OutputDir "$Name.glb")))
    try {
        foreach ($value in 0x46546C67, 2, (28 + $doc.Length + $dataSize + $padding), $doc.Length, 0x4E4F534A) {
            $writer.Write([int]$value)
        }
        $writer.Write([Text.Encoding]::ASCII.GetBytes($doc))
        $writer.Write([int]($dataSize + $padding))
        $writer.Write(0x004E4942)
        foreach ($half in 0, 1) {
            foreach ($i in 0, 1, 3, 0, 3, 2) {
                $x = $i % 2
                $y = $i -shr 1
                $writer.Write([single]($half + $x - 1))
                $writer.Write([single]($y * 1.2 - 0.6))
                $writer.Write([single]0)
                $writer.Write([single]($x -bxor $half))
                $writer.Write([single](1 - $y))
            }
        }
        $writer.Write($encoded)
        $writer.Write([byte[]]::new($padding))
    } finally {
        $writer.Dispose()
    }
}

function Test-Texture {
    # The same image supplies linear normals and sRGB emission in a single draw.
    $surface = '{"normalTexture":{"index":0},"emissiveTexture":{"index":0},"emissiveFactor":[1,1,1],
                 "pbrMetallicRoughness":{"metallicFactor":0,"baseColorFactor":[0.55,0.55,0.55,1]}}'
    New-MirrorFixture 'mirror' $surface
    New-MirrorFixture 'jpeg' $surface -Jpeg
    $raw = @('--bloom', '0', '--exposure', '0', '--tonemap', 'off')
    $options = $raw + @('--model', 'mirror.glb')
    Save-Frame 'mirror' $options
    Save-Frame 'emission' ($options + @('--light', '0'))
    Save-Frame 'jpeg' ($raw + @('--model', 'jpeg.glb', '--light', '0'))
    $mirror = Get-Frame 'mirror'
    $emission = Get-Frame 'emission'
    $jpeg = Get-Frame 'jpeg'
    try {
        $left = $mirror.GetPixel(250, 200)
        $right = $mirror.GetPixel(390, 200)
        $sample = $emission.GetPixel(250, 200)
        $stats = "mirror red_left=$($left.R) red_right=$($right.R) emission=$($sample.R),$($sample.G),$($sample.B)"
        Write-Host $stats
        Add-Content -LiteralPath pixels.log -Value $stats -Encoding UTF8
        Assert-Condition ($left.R -gt $right.R + 30) 'Mirrored UV normal points away from key light'
        Assert-Condition ([Math]::Abs($sample.R - 44) -le 2 -and [Math]::Abs($sample.G - 128) -le 2 -and
            [Math]::Abs($sample.B - 220) -le 2) 'Incorrect sRGB round trip'
        $lossy = $jpeg.GetPixel(250, 200)
        foreach ($channel in 'R', 'G', 'B') {
            Assert-Condition ([Math]::Abs($lossy.$channel - $sample.$channel) -le 5) 'Incorrect JPEG sample'
        }
    } finally {
        $mirror.Dispose()
        $emission.Dispose()
        $jpeg.Dispose()
    }
}

function Test-PackedTexture {
    $material = '{"occlusionTexture":{"index":0,"strength":1},
                  "pbrMetallicRoughness":{"metallicRoughnessTexture":{"index":0}}}'
    New-MirrorFixture 'packed' $material
    New-MirrorFixture 'no-ao' ($material.Replace('"strength":1', '"strength":0'))
    $options = @('--model', 'packed.glb', '--bloom', '0')
    Save-Frame 'packed' $options
    # G=128/255 for roughness, B=220/255 for metallic, both in linear space.
    Save-Frame 'constants' ($options + @('--roughness', '0.5019608', '--metallic', '0.8627451'))
    Save-Frame 'no-ao' @('--model', 'no-ao.glb', '--bloom', '0')
    $packed = Get-Frame 'packed'
    $constants = Get-Frame 'constants'
    $clear = Get-Frame 'no-ao'
    try {
        $a = $packed.GetPixel(250, 200)
        $b = $constants.GetPixel(250, 200)
        $c = $clear.GetPixel(250, 200)
        Add-Content -LiteralPath pixels.log -Value "packed=$a constants=$b no_ao=$c" -Encoding UTF8
        foreach ($channel in 'R', 'G', 'B') {
            Assert-Condition ([Math]::Abs($a.$channel - $b.$channel) -le 2) 'Wrong roughness or metallic channel'
        }
        Assert-Condition ($c.B -gt $a.B + 25) 'Expected red-channel ambient occlusion'
    } finally {
        $packed.Dispose()
        $constants.Dispose()
        $clear.Dispose()
    }
}

Set-Content -LiteralPath pixels.log -Value "$Config $Driver" -Encoding UTF8
Test-Texture
Test-PackedTexture
Test-Orbit
