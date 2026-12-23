#define AppName "BeamEdge Client"
#define AppPublisher "BeamEdge"
#define AppExeName "beamedge_client.exe"

#ifndef AppVersion
  #error AppVersion must be defined; build the installer with scripts/build_installer.sh (reads VERSION)
#endif

#ifndef StageDir
  #define StageDir "..\..\build-portable\BeamEdge-Client"
#endif

#ifndef OutputDir
  #define OutputDir "..\..\dist"
#endif

[Setup]
AppId={{26736084-F4D9-4FE8-B75F-46856C78F7EA}
AppName={#AppName}
AppVersion={#AppVersion}
AppPublisher={#AppPublisher}
DefaultDirName={localappdata}\Programs\{#AppName}
DefaultGroupName={#AppName}
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
OutputDir={#OutputDir}
OutputBaseFilename=BeamEdge-Client-{#AppVersion}-x64-setup
SetupIconFile=..\..\ui\icons\app_icon.ico
UninstallDisplayIcon={app}\{#AppExeName}
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
ChangesAssociations=yes
CloseApplications=yes
RestartApplications=no
UsePreviousAppDir=yes

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"
Name: "chinesesimplified"; MessagesFile: "ChineseSimplified.isl"

[CustomMessages]
english.FileAssocTask=Associate .ebf and .escn recordings with BeamEdge Client
english.FileAssocGroup=File associations
chinesesimplified.FileAssocTask=将 .ebf 和 .escn 录制文件关联到 BeamEdge Client
chinesesimplified.FileAssocGroup=文件关联

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked
Name: "fileassoc"; Description: "{cm:FileAssocTask}"; GroupDescription: "{cm:FileAssocGroup}"

[Files]
Source: "{#StageDir}\*"; DestDir: "{app}"; Flags: recursesubdirs createallsubdirs ignoreversion

[Icons]
Name: "{userprograms}\{#AppName}"; Filename: "{app}\{#AppExeName}"; WorkingDir: "{app}"
Name: "{userdesktop}\{#AppName}"; Filename: "{app}\{#AppExeName}"; WorkingDir: "{app}"; Tasks: desktopicon

[Registry]
Root: HKA; Subkey: "Software\Classes\.ebf"; ValueType: string; ValueName: ""; ValueData: "BeamEdge.Client.Ebf"; Flags: uninsdeletevalue uninsdeletekeyifempty; Tasks: fileassoc
Root: HKA; Subkey: "Software\Classes\BeamEdge.Client.Ebf"; ValueType: string; ValueName: ""; ValueData: "BeamEdge BF recording"; Flags: uninsdeletekey; Tasks: fileassoc
Root: HKA; Subkey: "Software\Classes\BeamEdge.Client.Ebf\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\file_ebf.ico,0"; Tasks: fileassoc
Root: HKA; Subkey: "Software\Classes\BeamEdge.Client.Ebf\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\{#AppExeName}"" --playback ""%1"""; Tasks: fileassoc
Root: HKA; Subkey: "Software\Classes\.escn"; ValueType: string; ValueName: ""; ValueData: "BeamEdge.Client.Escn"; Flags: uninsdeletevalue uninsdeletekeyifempty; Tasks: fileassoc
Root: HKA; Subkey: "Software\Classes\BeamEdge.Client.Escn"; ValueType: string; ValueName: ""; ValueData: "BeamEdge scan recording"; Flags: uninsdeletekey; Tasks: fileassoc
Root: HKA; Subkey: "Software\Classes\BeamEdge.Client.Escn\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\file_escn.ico,0"; Tasks: fileassoc
Root: HKA; Subkey: "Software\Classes\BeamEdge.Client.Escn\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\{#AppExeName}"" --scan-playback ""%1"""; Tasks: fileassoc

[Run]
Filename: "{app}\{#AppExeName}"; Description: "{cm:LaunchProgram,{#AppName}}"; Flags: nowait postinstall skipifsilent
