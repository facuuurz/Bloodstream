@echo off
rem Looks at Bloodstream from outside, for when it closes before it can say anything itself.
rem Writes bloodstream-diagnosis.txt next to this file: no keys, addresses, user names or window titles.
setlocal EnableExtensions
cd /d "%~dp0"
set "R=bloodstream-diagnosis.txt"
if not exist Bloodstream.exe (echo Bloodstream.exe has to be in this folder. & goto end)
>"%R%" echo Bloodstream diagnosis
for /f "tokens=2,*" %%a in ('reg query "HKLM\HARDWARE\DESCRIPTION\System\CentralProcessor\0" /v ProcessorNameString 2^>nul ^| find "REG_SZ"') do >>"%R%" echo processor: %%b
for /f "tokens=2,*" %%a in ('reg query "HKLM\HARDWARE\DESCRIPTION\System\CentralProcessor\0" /v Identifier 2^>nul ^| find "REG_SZ"') do >>"%R%" echo model: %%b
for /f "delims=" %%a in ('ver') do >>"%R%" echo system: %%a
for /f "delims=" %%a in ('certutil -hashfile Bloodstream.exe SHA256 2^>nul ^| findstr /r /v "[:h]"') do >>"%R%" echo sha256: %%a
echo Starting Bloodstream...
Bloodstream.exe help > nul 2>&1
set "C=%ERRORLEVEL%"
if "%C%"=="0" (>>"%R%" echo starts: yes) else (>>"%R%" echo starts: no, exit code %C%)
if "%C%"=="-1073741795" >>"%R%" echo meaning: 0xC000001D, the processor lacks an instruction that this build uses. Versions up to 0.1.2 need AVX2 and BMI.
if "%C%"=="-1073741515" >>"%R%" echo meaning: 0xC0000135, a Windows component is missing. The N editions of Windows need the Media Feature Pack.
if "%C%"=="-1073741511" >>"%R%" echo meaning: 0xC0000139, this Windows is too old. Windows 10 version 1903 or later is needed.
if "%C%"=="-1073741819" >>"%R%" echo meaning: 0xC0000005, the program stopped because of an error of its own. Please report it.
if not "%C%"=="0" goto show
echo Trying every video encoder. This takes up to a minute...
Bloodstream.exe doctor bloodstream-doctor.txt > nul 2>&1
>>"%R%" echo doctor: exit code %ERRORLEVEL%
if exist bloodstream-doctor.txt >>"%R%" type bloodstream-doctor.txt
:show
echo.
type "%R%"
echo.
echo Saved as %R% in this folder. Attach it to https://github.com/facuuurz/Bloodstream/issues
:end
if /i not "%~1"=="nopause" pause
