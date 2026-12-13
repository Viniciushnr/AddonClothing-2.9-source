param(
    [Parameter(Mandatory = $true)][string]$Compiler,
    [string]$Output = (Join-Path $PSScriptRoot 'auto/release-modloader'),
    [ValidateSet('pt-BR','en')][string]$Language = 'pt-BR'
)

$ErrorActionPreference = 'Stop'
$dest = New-Item -ItemType Directory -Path $Output -Force
$plugins = New-Item -ItemType Directory -Path (Join-Path $dest.FullName 'modloader/.data/plugins/gta3') -Force
$obj = New-Item -ItemType Directory -Path (Join-Path $PSScriptRoot 'auto/objects') -Force
$vendor = Join-Path $PSScriptRoot 'auto/vendor/zlib'
$objects = @()
foreach ($name in 'adler32', 'crc32', 'inflate', 'inftrees', 'inffast', 'zutil') {
    $zlibSource = Join-Path $vendor "$name.c"
    $object = Join-Path $obj.FullName "$name.o"
    & $Compiler -x c -O2 -DZ_SOLO -c $zlibSource -o $object
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    $objects += $object
}
$sources = Get-ChildItem -LiteralPath "$PSScriptRoot/src" -Filter '*.cpp' | Select-Object -ExpandProperty FullName
$localeFlag = @()
$heading = 'ACL9PT Roupas extras - PgUp'
if ($Language -eq 'en') {
    $localeFlag = @('-DADDON_CLOTHING_EN')
    $heading = 'ACL9EN Add-ons - PgUp'
}
& $Compiler -std=c++20 -O2 -shared -static -Wall -Wextra -Werror @localeFlag @sources (Join-Path $PSScriptRoot 'auto/ModLoaderBridge.cpp') @objects -lbcrypt -o (Join-Path $plugins.FullName 'addonclothing.dll')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
$text = New-Item -ItemType Directory -Path (Join-Path $dest.FullName 'modloader/Addon Clothing/CLEO/cleo_text') -Force
$heading | Set-Content -LiteralPath (Join-Path $text.FullName 'AddonClothingLocale.fxt') -Encoding Ascii
