; Windows installer. Build: iscc /DVersion=1.0.0 /DBuild=<folder with VST3 and Standalone> Installer\setup.iss
#ifndef Version
  #define Version "1.0.0"
#endif
#ifndef Build
  #define Build "..\build\QueenElmyraExpanded_artefacts\Release"
#endif
#define Name "Queen Elmyra Expanded"

[Setup]
AppId={{6C1B7C3E-52C4-4E0B-9B52-3D1B0E8E51A7}
AppName={#Name}
AppVersion={#Version}
VersionInfoVersion={#Version}
DefaultDirName={autopf}\{#Name}
DefaultGroupName={#Name}
DisableProgramGroupPage=yes
DisableDirPage=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
OutputDir=..\installer-output
OutputBaseFilename=QueenElmyraExpanded-{#Version}-Windows
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
UninstallDisplayName={#Name}
UninstallDisplayIcon={app}\{#Name}.exe
CloseApplications=yes

[Messages]
SetupAppTitle=Instalacija
SetupWindowTitle=Instalacija - %1
WelcomeLabel1=Instalacija programa [name]
WelcomeLabel2=Biće instaliran [name/ver].%n%nPrije nastavka zatvorite muzički program (DAW).
WizardSelectComponents=Izbor dijelova
SelectComponentsDesc=Šta treba instalirati?
SelectComponentsLabel2=Označite dijelove koje želite, pa kliknite Dalje.
WizardReady=Sve je spremno
ReadyLabel1=Instalacija može da počne.
ReadyLabel2a=Kliknite Instaliraj za početak ili Nazad za izmjenu izbora.
ReadyLabel2b=Kliknite Instaliraj za početak.
WizardInstalling=Instaliranje
InstallingLabel=Sačekajte dok se [name] instalira.
FinishedHeadingLabel=[name] je instaliran
FinishedLabel=U muzičkom programu ponovo skenirajte pluginove.
FinishedLabelNoIcons=U muzičkom programu ponovo skenirajte pluginove.
ClickFinish=Kliknite Završi.
ButtonNext=&Dalje >
ButtonBack=< &Nazad
ButtonInstall=&Instaliraj
ButtonFinish=&Završi
ButtonCancel=Otkaži
ExitSetupTitle=Prekid instalacije
ExitSetupMessage=Instalacija nije završena. Prekinuti?
ConfirmUninstall=Ukloniti %1? Vaši sačuvani zvukovi ostaju u fascikli Dokumenti.
ComponentsDiskSpaceMBLabel=Potrebno je najmanje [mb] MB prostora.

[Types]
Name: "full"; Description: "Sve"
Name: "custom"; Description: "Po izboru"; Flags: iscustom

[Components]
Name: "vst3"; Description: "VST3 plugin za muzičke programe"; Types: full custom
Name: "app"; Description: "Samostalna aplikacija"; Types: full

[Files]
Source: "{#Build}\VST3\{#Name}.vst3\*"; DestDir: "{commoncf64}\VST3\{#Name}.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs; Components: vst3
Source: "{#Build}\Standalone\{#Name}.exe"; DestDir: "{app}"; Flags: ignoreversion; Components: app
Source: "..\docs\Uputstvo.pdf"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{group}\{#Name}"; Filename: "{app}\{#Name}.exe"; Components: app
Name: "{group}\Uputstvo"; Filename: "{app}\Uputstvo.pdf"

[InstallDelete]
Type: filesandordirs; Name: "{commoncf64}\VST3\{#Name}.vst3"

[UninstallDelete]
Type: filesandordirs; Name: "{commoncf64}\VST3\{#Name}.vst3"
