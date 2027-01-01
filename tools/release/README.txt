Bloodstream (preview)

Run "Bloodstream.exe". Nothing to install. Windows 10 (1903) or later, 64-bit.
The program is not signed, so Windows asks before the first run:
check the source and checksum before running it.

FIRST RECORDING
  1. Your screen is already in the scene. Add more with + next to Sources.
  2. Press "Start recording", or Ctrl + R. Press again to stop.
  3. Files are saved in your Videos folder. Change it in Settings > Output.

WHILE ANOTHER PROGRAM IS IN FRONT
  Ctrl + Alt + R  record or stop        Ctrl + Alt + B  save the replay buffer
  Ctrl + Alt + P  pause or resume       Ctrl + Alt + 1 to 9  switch scene
  Settings > Shortcuts changes them.

GOOD TO KNOW
  The status bar names the encoder in use. "H264 Encoder MFT" is Microsoft's
  software encoder; NVIDIA, AMD and Intel ones carry the maker's name.
  The Windows N editions need the Media Feature Pack.
  Scenes and settings live in %APPDATA%\Blood OBS. Deleting that folder resets
  the program. Stream keys are in Windows Credential Manager.

SOMETHING WRONG?
  Double-click Diagnose.cmd. It says whether the program starts, tries every
  video encoder and saves bloodstream-diagnosis.txt, without keys, addresses
  or window names.

  Virus scanners may show a generic warning: the program is new, not signed,
  records the screen and has global shortcuts. Compare the SHA-256 of the zip
  with the one on the release page. If it differs, do not run it.
  More: https://github.com/facuuurz/Bloodstream/blob/main/SECURITY.md

  In PowerShell, from this folder:
    & "./Bloodstream.exe" doctor | Out-Host
    & "./Bloodstream.exe" devices | Out-Host
    & "./Bloodstream.exe" levels 20 | Out-Host
  The first tries every video encoder and saves bloodstream-doctor.txt, which
  holds no keys, addresses or window names.
  The second lists graphics card, screens, cameras, microphones and encoders.
  The third shows what the microphone and the speakers hear for 20 seconds.

Free and open source under the MIT License: see LICENSE.txt. Not affiliated with
the OBS Project.

This is an early preview. See the hardware test checklist in the repository.
