; SPDX-License-Identifier: GPL-3.0-only
; Inno Setup script for the Windows x64 preview. Run package.py first, then:
;   ISCC /DSource=<package.py output>\LibreBoxVM-Windows-x64 /DAppVersion=<version> LibreBoxVM.iss

#ifndef Source
  #error Pass /DSource with the folder made by package.py
#endif
#ifndef AppVersion
  #error Pass /DAppVersion
#endif

[Setup]
; Never change the AppId: upgrades and the uninstaller depend on it.
AppId={{8B0F6C1E-52B7-4E0B-9C55-6E0C6D2A7F31}
AppName=LibreBoxVM
AppVersion={#AppVersion}
AppVerName=LibreBoxVM {#AppVersion}
AppPublisher=LibreBoxVM project
AppPublisherURL=https://xmitixxx.github.io/LibreBoxVM/
AppSupportURL=https://xmitixxx.github.io/LibreBoxVM/
AppUpdatesURL=https://github.com/Xmitixxx/LibreBoxVM/releases
DefaultDirName={autopf}\LibreBoxVM
; Machine-wide COM servers must stay in a folder which only administrators can change.
DisableDirPage=yes
UsePreviousAppDir=no
DisableProgramGroupPage=yes
DisableWelcomePage=no
PrivilegesRequired=admin
ArchitecturesAllowed=x64os
ArchitecturesInstallIn64BitMode=x64os
MinVersion=10.0.17763
LicenseFile={#Source}\COPYING
SetupIconFile=..\..\..\Artwork\win\OSE\VirtualBox_win.ico
WizardStyle=modern
WizardImageFile=wizard.bmp
WizardSmallImageFile=wizard-small.bmp
UninstallDisplayIcon={app}\LibreBoxVM.exe
UninstallDisplayName=LibreBoxVM
; Closing a manager or a VM automatically could lose data, see CheckRunning.
CloseApplications=no
Compression=lzma2/max
SolidCompression=yes
OutputBaseFilename=LibreBoxVM-Setup-x64

[Languages]
Name: "en"; MessagesFile: "compiler:Default.isl"
Name: "fr"; MessagesFile: "compiler:Languages\French.isl"

[CustomMessages]
en.TaskWhp=Turn on Windows Hypervisor Platform (required to run virtual machines)
fr.TaskWhp=Activer la plateforme de l'hyperviseur Windows (nécessaire pour lancer les machines virtuelles)
en.EnablingWhp=Turning on Windows Hypervisor Platform...
fr.EnablingWhp=Activation de la plateforme de l'hyperviseur Windows...
en.WhpFailed=Windows Hypervisor Platform could not be turned on (code %1). Turn it on in "Turn Windows features on or off", then restart Windows.
fr.WhpFailed=La plateforme de l'hyperviseur Windows n'a pas pu être activée (code %1). Activez-la dans « Activer ou désactiver des fonctionnalités Windows », puis redémarrez Windows.
en.OtherVBox=Another VirtualBox installation was found:%n%1%n%nLibreBoxVM cannot be installed next to it. Uninstall it first, then run this setup again. Your virtual machine files are not removed by its uninstaller.
fr.OtherVBox=Une autre installation de VirtualBox a été trouvée :%n%1%n%nLibreBoxVM ne peut pas être installé à côté. Désinstallez-la d'abord, puis relancez cet installeur. Sa désinstallation ne supprime pas les fichiers de vos machines virtuelles.
en.Running=LibreBoxVM is still running. Shut down the virtual machines and close the manager, then try again.
fr.Running=LibreBoxVM est encore en cours d'exécution. Arrêtez les machines virtuelles et fermez le gestionnaire, puis réessayez.
en.RegisterFailed=LibreBoxVM could not be registered (%1, code %2). Restart Windows and run this setup again.
fr.RegisterFailed=LibreBoxVM n'a pas pu être enregistré (%1, code %2). Redémarrez Windows et relancez cet installeur.

[Tasks]
Name: "whp"; Description: "{cm:TaskWhp}"; Check: WhpMissing
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; Flags: unchecked

[InstallDelete]
; Files which a newer version no longer has.
Type: files; Name: "{app}\*.dll"
Type: files; Name: "{app}\*.exe"
Type: filesandordirs; Name: "{app}\nls"
Type: filesandordirs; Name: "{app}\translations"

[Files]
Source: "{#Source}\app\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs
Source: "{#Source}\licenses\*"; DestDir: "{app}\licenses"; Flags: ignoreversion recursesubdirs
Source: "{#Source}\COPYING*"; DestDir: "{app}\licenses"; Flags: ignoreversion
Source: "{#Source}\LICENSE.txt"; DestDir: "{app}\licenses"; Flags: ignoreversion
Source: "{#Source}\THIRD_PARTY_LICENSES.txt"; DestDir: "{app}\licenses"; Flags: ignoreversion
Source: "{#Source}\Source.txt"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{commonprograms}\LibreBoxVM"; Filename: "{app}\LibreBoxVM.exe"; WorkingDir: "{app}"
Name: "{commondesktop}\LibreBoxVM"; Filename: "{app}\LibreBoxVM.exe"; WorkingDir: "{app}"; Tasks: desktopicon

[Registry]
; Makes "libreboxvm" work from the Run dialog and with the start command.
Root: HKLM; Subkey: "SOFTWARE\Microsoft\Windows\CurrentVersion\App Paths\libreboxvm.exe"; ValueType: string; ValueData: "{app}\LibreBoxVM.exe"; Flags: uninsdeletekey

[Run]
Filename: "{app}\LibreBoxVM.exe"; Description: "{cm:LaunchProgram,LibreBoxVM}"; Flags: postinstall nowait skipifsilent runasoriginaluser

[UninstallRun]
Filename: "{sys}\regsvr32.exe"; Parameters: "/s /u ""{app}\VBoxProxyStub.dll"""; Flags: runhidden; RunOnceId: "ProxyStub"
Filename: "{sys}\regsvr32.exe"; Parameters: "/s /u ""{app}\VBoxC.dll"""; Flags: runhidden; RunOnceId: "VBoxC"
Filename: "{app}\VBoxSVC.exe"; Parameters: "/UnregServer"; Flags: runhidden; RunOnceId: "VBoxSVC"

[Code]
var
  RestartForWhp: Boolean;
  RegisterFailed: Boolean;

function PreviewDir: String;
begin
  { Where Setup.cmd installed the releases before alpha.15. }
  Result := ExpandConstant('{autopf}\LibreBoxVM Preview');
end;

function WmiQuery(const Query: String): Variant;
var
  Locator, Services: Variant;
begin
  Locator := CreateOleObject('WbemScripting.SWbemLocator');
  Services := Locator.ConnectServer('.', 'root\cimv2');
  Result := Services.ExecQuery(Query);
end;

function WhpMissing: Boolean;
var
  List: Variant;
begin
  Result := False;
  try
    { InstallState: 1 is enabled, 2 is disabled. }
    List := WmiQuery('SELECT Name FROM Win32_OptionalFeature WHERE Name = ''HypervisorPlatform'' AND InstallState <> 1');
    Result := List.Count > 0;
  except
    Log('Cannot query Windows Hypervisor Platform: ' + GetExceptionMessage);
  end;
end;

function IsInDir(const Path, Dir: String): Boolean;
begin
  Result := Pos(Lowercase(AddBackslash(Dir)), Lowercase(Path)) > 0;
end;

{ Counts the processes started from Dir. }
function CountProcesses(const Dir: String; const IncludeServer: Boolean): Integer;
var
  List, Process, Path: Variant;
  Name: String;
  I: Integer;
begin
  Result := 0;
  try
    List := WmiQuery('SELECT Name, ExecutablePath FROM Win32_Process');
    for I := 0 to List.Count - 1 do
    begin
      Process := List.ItemIndex(I);
      Path := Process.ExecutablePath;
      Name := Process.Name;
      if not VarIsNull(Path) then
        { The uninstaller itself also runs from this folder. }
        if IsInDir(Path, Dir) and (Pos('unins', Lowercase(Name)) <> 1)
           and (IncludeServer or ((CompareText(Name, 'VBoxSVC.exe') <> 0) and (CompareText(Name, 'VBoxSDS.exe') <> 0))) then
          Result := Result + 1;
    end;
  except
    Log('Cannot list processes: ' + GetExceptionMessage);
  end;
end;

{ Returns True if a manager or VM is running from Dir. The server normally exits a few seconds after its last
  client, but stays for minutes if a client crashed or was killed. It has no work left then, so it is stopped. }
function CheckRunning(const Dir: String): Boolean;
var
  I, Code: Integer;
begin
  I := 0;
  while (CountProcesses(Dir, False) = 0) and (CountProcesses(Dir, True) > 0) and (I < 15) do
  begin
    I := I + 1;
    if I = 12 then
    begin
      Log('Stopping the idle server');
      Exec(ExpandConstant('{sys}\taskkill.exe'), '/f /im VBoxSVC.exe', '', SW_HIDE, ewWaitUntilTerminated, Code);
    end;
    Sleep(1000);
  end;
  Result := CountProcesses(Dir, True) > 0;
end;

{ Returns the COM server of the registered VirtualBox, or an empty string. }
function RegisteredServer: String;
var
  Clsid: String;
begin
  Result := '';
  if RegQueryStringValue(HKCR64, 'VirtualBox.VirtualBox\CLSID', '', Clsid) then
    RegQueryStringValue(HKCR64, 'CLSID\' + Clsid + '\LocalServer32', '', Result);
end;

{ Removes a release which Setup.cmd installed. When installing over it instead, uninstalling would leave its folders
  behind, because the uninstaller only removes the folders which this setup created. }
procedure RemoveOldRelease(const Dir: String);
var
  Code: Integer;
begin
  if not FileExists(Dir + '\VBoxSVC.exe') or FileExists(Dir + '\unins000.exe') then
    Exit;
  Exec(ExpandConstant('{sys}\regsvr32.exe'), '/s /u "' + Dir + '\VBoxProxyStub.dll"', Dir, SW_HIDE, ewWaitUntilTerminated, Code);
  Exec(ExpandConstant('{sys}\regsvr32.exe'), '/s /u "' + Dir + '\VBoxC.dll"', Dir, SW_HIDE, ewWaitUntilTerminated, Code);
  Exec(Dir + '\VBoxSVC.exe', '/UnregServer', Dir, SW_HIDE, ewWaitUntilTerminated, Code);
  { Only remove what Setup.cmd installed. The folder stays if it has anything else in it. }
  DelTree(Dir + '\*.dll', False, True, False);
  DelTree(Dir + '\*.exe', False, True, False);
  DelTree(Dir + '\*.fd', False, True, False);
  DelTree(Dir + '\*.rom', False, True, False);
  DelTree(Dir + '\*-models.txt', False, True, False);
  DeleteFile(Dir + '\VBoxEmulate.py');
  DelTree(Dir + '\nls', True, True, True);
  DelTree(Dir + '\translations', True, True, True);
  DelTree(Dir + '\platforms', True, True, True);
  DelTree(Dir + '\styles', True, True, True);
  DelTree(Dir + '\imageformats', True, True, True);
  DelTree(Dir + '\iconengines', True, True, True);
  DelTree(Dir + '\tls', True, True, True);
  DelTree(Dir + '\networkinformation', True, True, True);
  DelTree(Dir + '\sqldrivers', True, True, True);
  RemoveDir(Dir);
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
var
  Server: String;
begin
  Result := '';
  Server := RegisteredServer;
  if (Server <> '') and not IsInDir(Server, ExpandConstant('{app}')) and not IsInDir(Server, PreviewDir) then
    Result := FmtMessage(CustomMessage('OtherVBox'), [Server])
  else if RegQueryStringValue(HKLM64, 'SOFTWARE\Oracle\VirtualBox', 'InstallDir', Server) and DirExists(Server) then
    Result := FmtMessage(CustomMessage('OtherVBox'), [Server])
  else if CheckRunning(ExpandConstant('{app}')) or CheckRunning(PreviewDir) then
    Result := CustomMessage('Running')
  else
  begin
    RemoveOldRelease(PreviewDir);
    RemoveOldRelease(ExpandConstant('{app}'));
  end;
end;

procedure Register(const Filename, Params, Name: String);
var
  Code: Integer;
begin
  if RegisterFailed then
    Exit;
  if not Exec(Filename, Params, ExpandConstant('{app}'), SW_HIDE, ewWaitUntilTerminated, Code) or (Code <> 0) then
  begin
    RegisterFailed := True;
    SuppressibleMsgBox(FmtMessage(CustomMessage('RegisterFailed'), [Name, IntToStr(Code)]), mbCriticalError, MB_OK, IDOK);
  end;
end;

procedure EnableWhp;
var
  Code: Integer;
begin
  WizardForm.StatusLabel.Caption := CustomMessage('EnablingWhp');
  if Exec(ExpandConstant('{sys}\dism.exe'), '/online /enable-feature /featurename:HypervisorPlatform /all /norestart /quiet', '',
          SW_HIDE, ewWaitUntilTerminated, Code) and ((Code = 0) or (Code = 3010)) then
    RestartForWhp := Code = 3010
  else
    SuppressibleMsgBox(FmtMessage(CustomMessage('WhpFailed'), [IntToStr(Code)]), mbError, MB_OK, IDOK);
end;

procedure CurStepChanged(CurStep: TSetupStep);
begin
  if CurStep = ssPostInstall then
  begin
    Register(ExpandConstant('{app}\VBoxSVC.exe'), '/RegServer', 'VBoxSVC.exe');
    Register(ExpandConstant('{sys}\regsvr32.exe'), '/s "' + ExpandConstant('{app}\VBoxC.dll') + '"', 'VBoxC.dll');
    Register(ExpandConstant('{sys}\regsvr32.exe'), '/s "' + ExpandConstant('{app}\VBoxProxyStub.dll') + '"', 'VBoxProxyStub.dll');
    if WizardIsTaskSelected('whp') then
      EnableWhp;
  end;
end;

function NeedRestart: Boolean;
begin
  Result := RestartForWhp;
end;

function GetCustomSetupExitCode: Integer;
begin
  Result := 0;
  if RegisterFailed then
    Result := 20;
end;

function InitializeUninstall: Boolean;
begin
  Result := not CheckRunning(ExpandConstant('{app}'));
  if not Result then
    SuppressibleMsgBox(CustomMessage('Running'), mbError, MB_OK, IDOK);
end;
