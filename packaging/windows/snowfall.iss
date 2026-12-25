; Snowfall for Windows — installer (Inno Setup 7). Built by `./snowfall.sh build windows`:
;   ISCC /DAppVersion=X.Y.Z /DSourceDir=<deployed program folder> /O<output folder> snowfall.iss
; Installs for the current user only (no administrator rights): %LOCALAPPDATA%\Programs\Snowfall.
; A newer version installs over the old one and keeps the settings (%APPDATA%\Snowfall\snowfall.ini).
; English and Ukrainian: English by default, Ukrainian if the person picks it in the first dialog; the program then
; speaks the language chosen there (unless a language was already chosen in its settings).

#ifndef AppVersion
  #error AppVersion is not set (ISCC /DAppVersion=X.Y.Z)
#endif
#ifndef SourceDir
  #error SourceDir is not set (ISCC /DSourceDir=<folder with snowfall.exe>)
#endif

[Setup]
; Never change AppId: it is how a new version finds and replaces the installed one.
AppId={{6071CFEF-19EB-433C-A72B-078BCCF2187F}
AppName=Snowfall
AppVersion={#AppVersion}
AppVerName=Snowfall {#AppVersion}
AppPublisher=tequrity
AppPublisherURL=https://github.com/tequrity/Snowfall
VersionInfoVersion={#AppVersion}
DefaultDirName={autopf}\Snowfall
DisableProgramGroupPage=yes
DisableDirPage=auto
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
OutputBaseFilename=Snowfall-{#AppVersion}-windows-setup
SetupIconFile=snowfall.ico
UninstallDisplayIcon={app}\snowfall.exe
UninstallDisplayName=Snowfall
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
ChangesEnvironment=yes
; Snowfall is stopped by our own code below (it has no window Restart Manager could close).
CloseApplications=no

ShowLanguageDialog=yes
LanguageDetectionMethod=none

[Languages]
Name: "en"; MessagesFile: "compiler:Default.isl"
Name: "uk"; MessagesFile: "compiler:Languages\Ukrainian.isl"

[CustomMessages]
en.TaskAutostart=Start Snowfall with Windows
uk.TaskAutostart=Запускати Снігопад разом із Windows
en.TaskPath=The snowfall command in the terminal (add to PATH)
uk.TaskPath=Команда snowfall у терміналі (додати до PATH)
en.TaskDesktop=Desktop icon
uk.TaskDesktop=Значок на робочому столі
en.ShortcutComment=Snow on the desktop
uk.ShortcutComment=Сніг на робочому столі
en.RunNow=Start Snowfall
uk.RunNow=Запустити Снігопад
en.NewerInstalled=A newer version of Snowfall is already installed (%1). This installer is version %2.%n%nTo go back to an older version, uninstall the newer one first (Settings → Apps).
uk.NewerInstalled=Уже встановлено новішу версію Снігопаду (%1). Ця програма встановлення — версія %2.%n%nЩоб повернутися до старішої версії, спершу видаліть новішу (Параметри → Програми).
en.DeleteSettings=Also delete the Snowfall settings?
uk.DeleteSettings=Видалити також налаштування Снігопаду?

[Tasks]
Name: "autostart"; Description: "{cm:TaskAutostart}"
Name: "addtopath"; Description: "{cm:TaskPath}"
Name: "desktopicon"; Description: "{cm:TaskDesktop}"; Flags: unchecked

[Files]
Source: "{#SourceDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
; The same name in every language, so an update in another language replaces the shortcut instead of adding one.
Name: "{userprograms}\Snowfall"; Filename: "{app}\snowfall.exe"; Comment: "{cm:ShortcutComment}"
Name: "{userdesktop}\Snowfall"; Filename: "{app}\snowfall.exe"; Tasks: desktopicon

[Registry]
; The same value the tray menu item "Start with Windows" switches.
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\Run"; ValueType: string; ValueName: "Snowfall"; ValueData: """{app}\snowfall.exe"" --background"; Tasks: autostart; Check: KeepAutostartChoice; Flags: uninsdeletevalue

[Run]
Filename: "{app}\snowfall.exe"; Parameters: "--background"; Description: "{cm:RunNow}"; Flags: nowait postinstall

[UninstallRun]
Filename: "{app}\snowfall.com"; Parameters: "quit"; Flags: runhidden waituntilterminated; RunOnceId: "StopSnowfall"

[Code]
const
  UninstallKey = 'Software\Microsoft\Windows\CurrentVersion\Uninstall\{6071CFEF-19EB-433C-A72B-078BCCF2187F}_is1';
  EnvKey = 'Environment';
  RunKey = 'Software\Microsoft\Windows\CurrentVersion\Run';

var
  // Set in InitializeSetup: an update (a version is installed) and whether Snowfall starts with Windows now.
  IsUpdate, AutostartWasOn, TasksPreset: Boolean;

// Refuse to put an older version over a newer one (data of the newer one might not be readable by the older).
function InitializeSetup(): Boolean;
var
  Installed: String;
  InstalledV, ThisV: Int64;
begin
  Result := True;
  IsUpdate := RegKeyExists(HKCU, UninstallKey);
  AutostartWasOn := RegValueExists(HKCU, RunKey, 'Snowfall');
  if RegQueryStringValue(HKCU, UninstallKey, 'DisplayVersion', Installed)
     and StrToVersion(Installed, InstalledV) and StrToVersion('{#AppVersion}', ThisV)
     and (ComparePackedVersion(InstalledV, ThisV) > 0) then
  begin
    SuppressibleMsgBox(FmtMessage(CustomMessage('NewerInstalled'), [Installed, '{#AppVersion}']), mbError, MB_OK, IDOK);
    Result := False;
  end;
end;

// "Start with Windows" is also switched in the tray menu (it adds or removes the Run value). An update keeps that
// choice: the task box starts in the current state, and a silent update (the in-app updater) writes the Run value
// only if it was there. Otherwise the remembered task of the first install would switch it back on every update.
procedure CurPageChanged(CurPageID: Integer);
begin
  if (CurPageID = wpSelectTasks) and IsUpdate and not TasksPreset then
  begin
    TasksPreset := True; // once: going Back and Next again keeps what the person ticked
    if AutostartWasOn then
      WizardSelectTasks('autostart')
    else
      WizardSelectTasks('!autostart');
  end;
end;

function KeepAutostartChoice(): Boolean;
begin
  Result := (not IsUpdate) or AutostartWasOn or not WizardSilent;
end;

// Stop the running Snowfall so its files can be replaced; it is started again at the end.
function PrepareToInstall(var NeedsRestart: Boolean): String;
var
  Code: Integer;
begin
  Result := '';
  if FileExists(ExpandConstant('{app}\snowfall.com')) then
  begin
    Exec(ExpandConstant('{app}\snowfall.com'), 'quit', '', SW_HIDE, ewWaitUntilTerminated, Code);
    Sleep(1500);
  end;
end;

procedure AddToPath(Dir: String);
var
  Paths: String;
begin
  if not RegQueryStringValue(HKCU, EnvKey, 'Path', Paths) then
    Paths := '';
  if Pos(';' + Uppercase(Dir) + ';', ';' + Uppercase(Paths) + ';') > 0 then
    exit;
  if (Paths <> '') and (Copy(Paths, Length(Paths), 1) <> ';') then
    Paths := Paths + ';';
  RegWriteExpandStringValue(HKCU, EnvKey, 'Path', Paths + Dir);
end;

procedure RemoveFromPath(Dir: String);
var
  Paths, S: String;
  P: Integer;
begin
  if not RegQueryStringValue(HKCU, EnvKey, 'Path', Paths) then
    exit;
  S := ';' + Paths + ';';
  P := Pos(';' + Uppercase(Dir) + ';', Uppercase(S));
  if P = 0 then
    exit;
  Delete(S, P, Length(Dir) + 1);
  S := Copy(S, 2, Length(S) - 2);
  RegWriteExpandStringValue(HKCU, EnvKey, 'Path', S);
end;

// The program speaks the installer's language, unless a language was already chosen in its settings.
// Values as in Settings::language: 1 = English, 2 = Ukrainian.
procedure RememberLanguage();
var
  Ini: String;
begin
  Ini := ExpandConstant('{userappdata}\Snowfall\snowfall.ini');
  if GetIniString('General', 'Language', '', Ini) <> '' then
    exit;
  ForceDirectories(ExtractFileDir(Ini));
  if ActiveLanguage = 'uk' then
    SetIniString('General', 'Language', '2', Ini)
  else
    SetIniString('General', 'Language', '1', Ini);
end;

procedure CurStepChanged(CurStep: TSetupStep);
begin
  if CurStep = ssPostInstall then
  begin
    RememberLanguage();
    if WizardIsTaskSelected('addtopath') then
      AddToPath(ExpandConstant('{app}'));
  end;
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
var
  Data: String;
begin
  if CurUninstallStep = usUninstall then
    RemoveFromPath(ExpandConstant('{app}'));
  if CurUninstallStep = usPostUninstall then
  begin
    // Settings stay unless the person explicitly asks to remove them (a silent uninstall keeps them).
    Data := ExpandConstant('{userappdata}\Snowfall');
    if DirExists(Data) and (SuppressibleMsgBox(CustomMessage('DeleteSettings') + #13#10 + Data, mbConfirmation, MB_YESNO or MB_DEFBUTTON2, IDNO) = IDYES) then
      DelTree(Data, True, True, True);
  end;
end;
