# Builds the DarkEdif project folder "Tiled Minimap" inside a checkout of the DarkEdif SDK (SortaCore/MMF2Exts).
# Usage: pwsh ci/assemble.ps1 -Sdk MMF2Exts
# Adapted from the TiledForFusion build, whose patches are known to work with the pinned SDK commit.
param([string]$Sdk = "MMF2Exts")
$ErrorActionPreference = "Stop"
$repo = (Get-Location).Path
$name = "Tiled Minimap"
$tpl  = Join-Path $Sdk "DarkEdif\DarkEdif Template"
$dst  = Join-Path $Sdk ("DarkEdif\" + $name)
$utf8 = New-Object Text.UTF8Encoding($true)
function Patch($path, [scriptblock]$change, $mustContain) {
  $t = [IO.File]::ReadAllText($path)
  $n = & $change $t
  if ($mustContain -and $n -notmatch $mustContain) { throw "Patch of $path did not apply (expected '$mustContain')" }
  [IO.File]::WriteAllText($path, $n, $utf8)
}

if (Test-Path $dst) { Remove-Item $dst -Recurse -Force }
Copy-Item $tpl $dst -Recurse
# Only the Windows project is built
Get-ChildItem $dst -Filter "*.Android.*" | Remove-Item -Force
Get-ChildItem $dst -Filter "*.iOS.*" | Remove-Item -Force
Get-ChildItem $dst -Filter "*.Mac.*" | Remove-Item -Force
Remove-Item (Join-Path $dst "HTML5"), (Join-Path $dst "Wua") -Recurse -Force -ErrorAction SilentlyContinue
# Rename the template's project files and the name inside them
Get-ChildItem $dst -Filter "DarkEdif Template.*" | ForEach-Object { Rename-Item $_.FullName ($_.Name -replace "DarkEdif Template", $name) }
Get-ChildItem $dst -Include *.vcxproj,*.vcxitems,*.filters,*.rc,*.hpp,*.cpp,*.h -Recurse | ForEach-Object {
  $t = [IO.File]::ReadAllText($_.FullName)
  $n = $t -replace "DarkEdif Template", $name
  if ($n -ne $t) { [IO.File]::WriteAllText($_.FullName, $n, $utf8) }
}

# Our sources replace the template's
foreach ($f in "Extension.hpp","Extension.cpp","Actions.cpp","Conditions.cpp","Expressions.cpp","DarkExt.json","LinkIds.hpp","Icon.png") {
  Copy-Item (Join-Path $repo "extension\$f") (Join-Path $dst $f) -Force
}
Copy-Item (Join-Path $repo "core") (Join-Path $dst "core") -Recurse -Force
Copy-Item (Join-Path $repo "third_party") (Join-Path $dst "third_party") -Recurse -Force

# Build id shown by DebugInfo$
$sha = if ($env:GITHUB_SHA) { $env:GITHUB_SHA.Substring(0, 7) } else { "local" }
$bid = "$sha " + (Get-Date).ToUniversalTime().ToString("yyyy-MM-dd HH:mm") + " UTC"
Patch (Join-Path $dst "Extension.cpp") { param($t) $t.Replace("@BUILD_ID@", $bid) } ([regex]::Escape($sha))

# Edittime.cpp: mute DarkEdif's update check (our extension is not in its database), replace the template's deliberate
# '#error Add your drawing tech here' (the editor shows the extension icon only: DarkEdif's Draw* functions throw
# 'Not implemented'), make the object resizable, and give it a sensible default size.
Patch (Join-Path $dst "Edittime.cpp") {
  param($e)
  $e = [regex]::Replace($e, "(?m)^(\s*)(DarkEdif::SDKUpdater::RunUpdateNotifs\s*\()", '$1// (muted for this extension) $2')
  $e = [regex]::Replace($e, '(?m)^\s*#error Add your drawing tech here.*\r?\n\s*frameSurf\.FillImageWith\(.*\r?\n', "`t// Editor shows the extension icon only.`r`n")
  $e = [regex]::Replace($e, '(?s)/\*(\s*BOOL FusionAPI SetEditSize.*?)\*/', '$1')
  $e = [regex]::Replace($e, '(?s)/\*(\s*void FusionAPI GetObjectRect.*?)\*/', '$1')
  $e = [regex]::Replace($e, 'edPtr->objSize = DarkEdif::Size \{ 32, 32 \};', 'edPtr->objSize = DarkEdif::Size { 200, 150 };')
  if ($e -match '#error Add your drawing') { throw "Edittime.cpp #error patch did not apply" }
  if ($e -match "(?m)^\s*DarkEdif::SDKUpdater::RunUpdateNotifs\s*\(") { throw "update check mute did not apply" }
  $e
} "Size \{ 200, 150 \}"

# Read the window size and layer scroll (guarded by FUSION_INTERNAL_ACCESS in Extension.cpp); errors-only logging, because
# DarkEdif logs a warning in Surface::CopySection for almost every call.
Patch (Join-Path $dst ($name + ".Windows.vcxproj")) {
  param($v)
  [regex]::Replace($v, '(<Import Project="\.\.\\Lib\\FusionSDK_AfterMSPropSheets\.props"[^>]*/>)', '$1' + "`r`n  <ItemDefinitionGroup><ClCompile><PreprocessorDefinitions>FUSION_INTERNAL_ACCESS;DARKEDIF_LOG_MIN_LEVEL=6;%(PreprocessorDefinitions)</PreprocessorDefinitions></ClCompile></ItemDefinitionGroup>")
} "FUSION_INTERNAL_ACCESS"

# Extra source files go into the shared items project
$extra = (Get-ChildItem (Join-Path $repo "core") -Filter *.cpp | ForEach-Object { "    <ClCompile Include=`"`$(MSBuildThisFileDirectory)core\$($_.Name)`" />" }) -join "`r`n"
$extra += "`r`n    <ClCompile Include=`"`$(MSBuildThisFileDirectory)third_party\pugixml\pugixml.cpp`" />"
$extra += "`r`n    <ClCompile Include=`"`$(MSBuildThisFileDirectory)third_party\miniz\miniz.c`"><CompileAs>CompileAsC</CompileAs></ClCompile>"
Patch (Join-Path $dst ($name + ".Shared.vcxitems")) {
  param($x)
  $x -replace '(<ClCompile Include="\$\(MSBuildThisFileDirectory\)Actions\.cpp" />)', ($extra.Replace('$', '$$') + "`r`n    `$1")
} "core\\render\.cpp"

# Image List properties can start with a picture: a property with "DefaultImage" in DarkExt.json gets the image made by
# DarkEdifExt_DefaultImageListImage (Extension.cpp), when an object is created and when a Markers entry is added.
Patch (Join-Path $Sdk "DarkEdif\Lib\Shared\DarkEdif.cpp") {
  param($d)
  $before = '(?m)^(\s*)ImgListProperty\* prop = \(ImgListProperty\*\)calloc\(\+\+numImages, 2\);\r?\n(\s*)prop->numImages = numImages - 1;'
  $after = '$1std::uint16_t extDefaultImg = 0;' + "`r`n" +
    '#if EditorBuild' + "`r`n" +
    '$1if (prop["DefaultImage"sv].type == json_string) { extern std::uint16_t DarkEdifExt_DefaultImageListImage(const char*); extDefaultImg = DarkEdifExt_DefaultImageListImage(std::string(std::string_view(prop["DefaultImage"sv])).c_str()); }' + "`r`n" +
    '#endif' + "`r`n" +
    '$1ImgListProperty* prop = (ImgListProperty*)calloc(++numImages, 2);' + "`r`n" +
    '$2prop->numImages = numImages - 1;' + "`r`n" +
    '$2if (extDefaultImg != 0) prop->imageIDs[0] = extDefaultImg;'
  [regex]::Replace($d, $before, $after)
} "extDefaultImg != 0"

# DarkEdif aborts when Fusion asks for the platform collision mask (flags 4096); ignore the extra flag bits.
Patch (Join-Path $Sdk "DarkEdif\Lib\Shared\Edif.General.cpp") {
  param($g)
  [regex]::Replace($g, '(?s)if \(\(flags & 1\) != flags\)\s*LOGF\(_T\("Unexpected flags passed to GetRunObjectCollisionMask[^\r\n]*\r?\n', "flags &= 1;`r`n")
} "flags &= 1;"

# SDK config: no XP toolset (not installed on the runner)
@"
[Global]
WindowsXPCompatibility = false
FavorSizeOrSpeed = speed
MakePDBDuringReleaseBuild = false
"@ | Set-Content (Join-Path $Sdk "FusionSDKConfig.ini")
Write-Host "Assembled $dst"
