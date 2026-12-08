@echo off
rem Build with MinGW-w64 g++ (MSYS2 ucrt64). Output: hushwave.exe
cd /d "%~dp0"
if not exist build mkdir build
if exist build\libs_impl.o goto main
echo Compiling miniaudio / stb_image (once)...
g++ -std=c++17 -O2 -w -DNOMINMAX -DWIN32_LEAN_AND_MEAN -Ithird_party -c src\vendor\libs_impl.cpp -o build\libs_impl.o
if errorlevel 1 exit /b 1
:main
echo Compiling Hushwave...
g++ -std=c++17 -O2 -Wall -DUNICODE -D_UNICODE -DNOMINMAX -DWIN32_LEAN_AND_MEAN -Isrc -Ithird_party ^
  src\main.cpp ^
  src\app\app.cpp ^
  src\audio\player.cpp ^
  src\audio\tags.cpp ^
  src\audio\library.cpp ^
  src\terminal\canvas.cpp ^
  src\terminal\terminal.cpp ^
  src\ui\cover_art.cpp ^
  src\ui\widgets.cpp ^
  src\ui\folder_picker.cpp ^
  build\libs_impl.o ^
  -o hushwave.exe -static -lole32 -lwinmm
if errorlevel 1 exit /b 1
echo Done: hushwave.exe
