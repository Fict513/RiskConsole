@echo off
setlocal
pushd "%~dp0" || exit /b 1
if not exist "build" mkdir "build"
copy /y "assets\London-example.jsonl" "build\London-example.jsonl" >nul
if errorlevel 1 goto fail
if not exist "build\commanders\vale\clips" mkdir "build\commanders\vale\clips"
copy /y "assets\commanders\vale\clips.txt" "build\commanders\vale\clips.txt" >nul
if errorlevel 1 goto fail
copy /y "assets\commanders\vale\clips\*.mp4" "build\commanders\vale\clips\" >nul
if errorlevel 1 goto fail
set "gameExe=RiskConsole-1.6-rc1"
set "edition=/DRISK_FOCUS"
set "riskVsDir="
for /f "usebackq delims=" %%V in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "riskVsDir=%%V"
if not defined riskVsDir (
  echo Visual Studio C++ x64 Build Tools are required.
  goto fail
)
call "%riskVsDir%\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 goto fail
fxc /nologo /O3 /T vs_5_0 /E BoardVS /Vn boardVS /Fh build\board_vs.h native\board.hlsl
if errorlevel 1 goto fail
fxc /nologo /O3 /T ps_5_0 /E BoardPS /Vn boardPS /Fh build\board_ps.h native\board.hlsl
if errorlevel 1 goto fail
fxc /nologo /O3 /DMAP_WORLD=1 /T ps_5_0 /E BoardPS /Vn groundPS /Fh build\ground_ps.h native\board.hlsl
if errorlevel 1 goto fail
fxc /nologo /O3 /T vs_5_0 /E CityVS /Vn cityVS /Fh build\city_vs.h native\city.hlsl
if errorlevel 1 goto fail
fxc /nologo /O3 /T ps_5_0 /E CityPS /Vn cityPS /Fh build\city_ps.h native\city.hlsl
if errorlevel 1 goto fail
fxc /nologo /O3 /T vs_5_0 /E PlumeVS /Vn plumeVS /Fh build\plume_vs.h native\plume.hlsl
if errorlevel 1 goto fail
fxc /nologo /O3 /T ps_5_0 /E PlumePS /Vn plumePS /Fh build\plume_ps.h native\plume.hlsl
if errorlevel 1 goto fail
fxc /nologo /O3 /T vs_5_0 /E UnitVS /Vn unitVS /Fh build\unit_vs.h native\field_units.hlsl
if errorlevel 1 goto fail
fxc /nologo /O3 /T ps_5_0 /E UnitPS /Vn unitPS /Fh build\unit_ps.h native\field_units.hlsl
if errorlevel 1 goto fail
fxc /nologo /O3 /T vs_5_0 /E ScreenVS /Vn screenVS /Fh build\screen_vs.h native\effects.hlsl
if errorlevel 1 goto fail
fxc /nologo /O3 /T ps_5_0 /E WaterPS /Vn waterPS /Fh build\water_ps.h native\effects.hlsl
if errorlevel 1 goto fail
fxc /nologo /O3 /T ps_5_0 /E FinishPS /Vn finishPS /Fh build\finish_ps.h native\effects.hlsl
if errorlevel 1 goto fail
dxc -nologo -O3 -T cs_6_5 -E TraceSun -Vn sunCS -Fh build\sun_cs.h native\sun.hlsl
if errorlevel 1 goto fail
dxc -nologo -O3 -T cs_6_5 -E TraceLighting -Vn lightingCS -Fh build\indirect_cs.h native\indirect.hlsl
if errorlevel 1 goto fail
rc /nologo %edition% /I native /fo build\version.res native\version.rc
if errorlevel 1 goto fail
cl /nologo /MP4 /std:c++17 /EHsc /O2 /MT /utf-8 /W4 %edition% /DNOMINMAX /DUNICODE /D_UNICODE /Ibuild /Fobuild\ /Febuild\%gameExe%.exe ^
  native\boards.cpp native\board_render.cpp native\graphics.cpp native\match.cpp native\orders.cpp native\strategy.cpp native\match_check.cpp native\save.cpp ^
  native\seat.cpp native\seat_host.cpp native\seat_io.cpp native\seat_check.cpp ^
  native\campaign.cpp native\campaign_ui.cpp native\campaign_check.cpp native\replay.cpp native\history.cpp ^
  native\city_scene.cpp native\city_view.cpp native\lighting.cpp native\effects.cpp native\play.cpp native\presentation.cpp native\film.cpp native\sound.cpp native\score.cpp native\dice.cpp native\viewer.cpp ^
  /link /SUBSYSTEM:WINDOWS windowsapp.lib user32.lib shell32.lib comdlg32.lib d3d12.lib d3d11.lib dxgi.lib d2d1.lib dwrite.lib windowscodecs.lib ole32.lib mfplat.lib mfreadwrite.lib mfuuid.lib xaudio2.lib xinput9_1_0.lib psapi.lib build\version.res
if errorlevel 1 goto fail
popd
exit /b 0
:fail
popd
exit /b 1
