$msbuild = 'C:\Program Files\Microsoft Visual Studio\18\Insiders\MSBuild\Current\Bin\MSBuild.exe'
$proj = 'C:\Users\Erwann\Documents\SDK\ClientModding\ClientModding.vcxproj'
$output = & $msbuild $proj /p:Configuration=Release /p:Platform=x86 /nologo /verbosity:minimal 2>&1
$output | Where-Object { $_ -match ': error ' } | Select-Object -First 30
Write-Host "---LAST LINES---"
$output | Select-Object -Last 5
