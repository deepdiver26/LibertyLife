; =====================================================================
;  LibertyLife & OverDrive Runtime Subsystem - Inno Setup Script
;  Target: Grand Theft Auto III (RenderWare v3.x, Win32 / x86 Architecture)
;  Author / Lead: DeepDiver26
; =====================================================================

#define MyAppName "LibertyLife & OverDrive Runtime Subsystem"
#define MyAppVersion "1.0.0"
#define MyAppPublisher "DeepDiver26"
#define MyAppURL "https://github.com/DeepDiver26/LibertyLife"

[Setup]
AppId={{88A72C31-19AA-4E8D-B096-0B16FE58814C}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppPublisher={#MyAppPublisher}
AppPublisherURL={#MyAppURL}
DefaultDirName={autopf}\Rockstar Games\GTAIII
DefaultGroupName={#MyAppName}
AllowNoIcons=yes
OutputDir=..\dist\installer
OutputBaseFilename=LibertyLife_OverDrive_Setup_v1.0
Compression=lzma2/ultra64
SolidCompression=yes
ArchitecturesInstallIn64BitMode=
WizardStyle=modern
DisableWelcomePage=no
LicenseFile=..\dist\LICENSE.txt

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Files]
; Compiled ASI plugin
Source: "..\build\bin\LibertyLife.asi"; DestDir: "{app}"; Flags: ignoreversion
; Default Configuration
Source: "..\dist\LibertyLife.ini"; DestDir: "{app}"; Flags: onlyifdoesntexist uninsneveruninstall
; Full Consolidated Source Distribution (D-Day source release terms)
Source: "..\dist\source_LibertyLife.txt"; DestDir: "{app}"; Flags: ignoreversion
; License Document
Source: "..\dist\LICENSE.txt"; DestDir: "{app}"; Flags: ignoreversion
; 4GB LAA PE Patch Utility
Source: "..\build\bin\ApplyLAA.exe"; DestDir: "{app}\OverDrive_Tools"; Flags: ignoreversion
; Automated Backup Tool
Source: "..\build\bin\BackupTool.exe"; DestDir: "{app}\OverDrive_Tools"; Flags: ignoreversion

[Run]
; Run automated 4GB PE Header patch on gta3.exe
Filename: "{app}\OverDrive_Tools\ApplyLAA.exe"; Parameters: """{app}\gta3.exe"""; StatusMsg: "OverDrive: Applying 4GB Large Address Aware (LAA) PE Header Patch to gta3.exe..."; Flags: runhidden
; Run initial installation backup gatekeeper initialization
Filename: "{app}\OverDrive_Tools\BackupTool.exe"; Parameters: """{app}"" ""{app}\GTA3_OverDrive_Backup"""; StatusMsg: "OverDrive: Generating cryptographic installation backup snapshot..."; Flags: runhidden

[Code]
// Pascal Script for GTA III Directory & Prerequisite Verification

function NextButtonClick(CurPageID: Integer): Boolean;
var
  GtaExePath: String;
begin
  Result := True;
  if CurPageID = wpSelectDir then
  begin
    GtaExePath := ExpandConstant('{app}\gta3.exe');
    if not FileExists(GtaExePath) then
    begin
      MsgBox('Could not locate "gta3.exe" in the selected directory:' + #13#10 +
             ExpandConstant('{app}') + #13#10#13#10 +
             'Please select a valid Grand Theft Auto III installation folder.', mbError, MB_OK);
      Result := False;
      Exit;
    end;

    // Prerequisite verification: Check for standard ASI loader
    if not FileExists(ExpandConstant('{app}\dinput8.dll')) and
       not FileExists(ExpandConstant('{app}\vorbisFile.dll')) then
    begin
      if MsgBox('Notice: No standard ASI loader (dinput8.dll or vorbisFile.dll) was detected.' + #13#10 +
                'LibertyLife.asi requires an ASI loader (e.g., SilentPatch / Ultimate ASI Loader) to boot with GTA III.' + #13#10#13#10 +
                'Do you wish to continue the installation anyway?', mbConfirmation, MB_YESNO) = IDNO then
      begin
        Result := False;
        Exit;
      end;
    end;
  end;
end;
