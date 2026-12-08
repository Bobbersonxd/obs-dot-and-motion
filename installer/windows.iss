; Windows installer for Dot and Motion (Inno Setup 6). Built by GitHub Actions:
;   iscc /DVERSION=0.6.0 /DSTAGE=<folder holding dot-and-motion\> /O<output folder> installer\windows.iss
; Installs into OBS's plugin folder for all users: C:\ProgramData\obs-studio\plugins\dot-and-motion

#ifndef VERSION
  #define VERSION "dev"
#endif
#ifndef STAGE
  #define STAGE "..\stage"
#endif

[Setup]
AppId={{6B0E1C52-7E4B-4C67-9E3A-2D5F0A8B1D43}
AppName=Dot and Motion for OBS
AppVersion={#VERSION}
AppPublisher=Dot and Motion contributors
AppPublisherURL=https://github.com/Bobbersonxd/obs-dot-and-motion
AppSupportURL=https://github.com/Bobbersonxd/obs-dot-and-motion/issues
DefaultDirName={commonappdata}\obs-studio\plugins\dot-and-motion
DisableDirPage=yes
DisableProgramGroupPage=yes
PrivilegesRequired=admin
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputBaseFilename=dot-and-motion-{#VERSION}-windows-x64-installer
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
LicenseFile={#STAGE}\dot-and-motion\LICENSE
UninstallDisplayName=Dot and Motion for OBS

[Messages]
WelcomeLabel2=This installs Dot and Motion [ver], filters and a transition for OBS Studio (31 or newer).%n%nPlease close OBS before you go on: it only finds new plugins when it starts.

[Files]
Source: "{#STAGE}\dot-and-motion\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Code]
// OBS keeps the plugin open while it runs: ask for it to be closed first
function IsObsRunning(): Boolean;
var
  Code: Integer;
begin
  Result := Exec(ExpandConstant('{cmd}'), '/C tasklist /FI "IMAGENAME eq obs64.exe" | find /I "obs64.exe"', '',
                 SW_HIDE, ewWaitUntilTerminated, Code) and (Code = 0);
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
begin
  Result := '';
  while IsObsRunning() do
    if MsgBox('OBS is running. Please close it, then press OK (or Cancel to stop).', mbInformation, MB_OKCANCEL) = IDCANCEL then
    begin
      Result := 'OBS was still running.';
      exit;
    end;
end;
