BLOOD OBS 0.1.0 (preview)

Run "Blood OBS.exe". Nothing to install. Windows 10 (1903) or later, 64-bit.
The program is not signed, so Windows asks before the first run:
choose "More info", then "Run anyway".

FIRST RECORDING
  1. Your screen is already in the scene. Add more with + next to Sources.
  2. Press "Start recording", or Ctrl + R. Press again to stop.
  3. Files are saved in your Videos folder. Change it in Settings > Output.

WHILE ANOTHER PROGRAM IS IN FRONT
  Ctrl + Alt + R  record or stop        Ctrl + Alt + B  save the replay buffer
  Ctrl + Alt + P  pause or resume       Ctrl + Alt + 1 to 9  switch scene

GOOD TO KNOW
  The status bar names the encoder in use. "H264 Encoder MFT" is Microsoft's
  software encoder; NVIDIA, AMD and Intel ones carry the maker's name.
  The Windows N editions need the Media Feature Pack.
  Scenes and settings live in %APPDATA%\Blood OBS. Deleting that folder resets
  the program. Stream keys are in Windows Credential Manager.

SOMETHING WRONG?
  In PowerShell, from this folder:
    & "./Blood OBS.exe" devices | Out-Host
    & "./Blood OBS.exe" levels 20 | Out-Host
  The first lists graphics card, screens, cameras, microphones and encoders.
  The second shows what the microphone and the speakers hear for 20 seconds.

Free and open source under the MIT License: see LICENSE.txt. Not affiliated with
the OBS Project.

This is an early preview. It was tested on Windows machines without a graphics
card, sound card or camera. See TESTING.md in the repository.
