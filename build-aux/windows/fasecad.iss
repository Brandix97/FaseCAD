; Copyright 2026 The FaseCAD Team
; This file is part of FaseCAD.
;
; The installer of FaseCAD, made with Inno Setup from the packaged folder:
;   ISCC /DVersion=1.5 /DFolder=...\FaseCAD-1.5 /DOut=...\downloads fasecad.iss
; For the user alone by default, so no administrator is asked for.

#ifndef Version
  #error Version is not given
#endif

[Setup]
AppId={{6B2B8C0E-3B0D-4B58-9C1E-7A5D0F2E51FA}
AppName=FaseCAD
AppVersion={#Version}
AppPublisher=FaseCAD
AppPublisherURL=https://fasecad.com
DefaultDirName={autopf}\FaseCAD
DefaultGroupName=FaseCAD
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.17763
OutputDir={#Out}
OutputBaseFilename=FaseCAD-{#Version}-setup
SetupIconFile=nsis_base\files\ico\fasecad.ico
UninstallDisplayIcon={app}\FaseCAD.exe
LicenseFile={#Folder}\LICENSE
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
ChangesAssociations=yes
CloseApplications=yes

[Languages]
Name: "en"; MessagesFile: "compiler:Default.isl"
Name: "es"; MessagesFile: "compiler:Languages\Spanish.isl"
Name: "de"; MessagesFile: "compiler:Languages\German.isl"
Name: "fr"; MessagesFile: "compiler:Languages\French.isl"
Name: "it"; MessagesFile: "compiler:Languages\Italian.isl"
Name: "pt"; MessagesFile: "compiler:Languages\Portuguese.isl"
Name: "ptbr"; MessagesFile: "compiler:Languages\BrazilianPortuguese.isl"
Name: "tr"; MessagesFile: "compiler:Languages\Turkish.isl"
Name: "ru"; MessagesFile: "compiler:Languages\Russian.isl"
Name: "uk"; MessagesFile: "compiler:Languages\Ukrainian.isl"
Name: "pl"; MessagesFile: "compiler:Languages\Polish.isl"
Name: "cs"; MessagesFile: "compiler:Languages\Czech.isl"

[CustomMessages]
en.SymbolsKept=Symbols of FaseCAD that you had changed were copied to:%n%n%1
es.SymbolsKept=Los símbolos de FaseCAD que habías modificado se han copiado en:%n%n%1
de.SymbolsKept=Von Ihnen geänderte FaseCAD-Symbole wurden kopiert nach:%n%n%1
fr.SymbolsKept=Les symboles de FaseCAD que vous aviez modifiés ont été copiés dans :%n%n%1
it.SymbolsKept=I simboli di FaseCAD che avevi modificato sono stati copiati in:%n%n%1
pt.SymbolsKept=Os símbolos do FaseCAD que tinha alterado foram copiados para:%n%n%1
ptbr.SymbolsKept=Os símbolos do FaseCAD que você alterou foram copiados para:%n%n%1
tr.SymbolsKept=Değiştirdiğiniz FaseCAD sembolleri şuraya kopyalandı:%n%n%1
ru.SymbolsKept=Изменённые вами символы FaseCAD скопированы в:%n%n%1
uk.SymbolsKept=Змінені вами символи FaseCAD скопійовано до:%n%n%1
pl.SymbolsKept=Zmienione przez Ciebie symbole FaseCAD skopiowano do:%n%n%1
cs.SymbolsKept=Vámi změněné symboly FaseCAD byly zkopírovány do:%n%n%1
en.SymbolsNotKept=The symbols you had changed could not be copied to:%n%n%1%n%nNothing has been installed or removed.
es.SymbolsNotKept=No se han podido copiar los símbolos que habías modificado en:%n%n%1%n%nNo se ha instalado ni quitado nada.
de.SymbolsNotKept=The symbols you had changed could not be copied to:%n%n%1%n%nNothing has been installed or removed.
fr.SymbolsNotKept=The symbols you had changed could not be copied to:%n%n%1%n%nNothing has been installed or removed.
it.SymbolsNotKept=The symbols you had changed could not be copied to:%n%n%1%n%nNothing has been installed or removed.
pt.SymbolsNotKept=The symbols you had changed could not be copied to:%n%n%1%n%nNothing has been installed or removed.
ptbr.SymbolsNotKept=The symbols you had changed could not be copied to:%n%n%1%n%nNothing has been installed or removed.
tr.SymbolsNotKept=The symbols you had changed could not be copied to:%n%n%1%n%nNothing has been installed or removed.
ru.SymbolsNotKept=The symbols you had changed could not be copied to:%n%n%1%n%nNothing has been installed or removed.
uk.SymbolsNotKept=The symbols you had changed could not be copied to:%n%n%1%n%nNothing has been installed or removed.
pl.SymbolsNotKept=The symbols you had changed could not be copied to:%n%n%1%n%nNothing has been installed or removed.
cs.SymbolsNotKept=The symbols you had changed could not be copied to:%n%n%1%n%nNothing has been installed or removed.

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"
Name: "association"; Description: "{cm:AssocFileExtension,FaseCAD,.edrwz / .edrw}"
Name: "elmtassociation"; Description: "{cm:AssocFileExtension,FaseCAD,.elmt}"

[Files]
Source: "{#Folder}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{autoprograms}\FaseCAD"; Filename: "{app}\FaseCAD.exe"; WorkingDir: "{app}"
Name: "{autodesktop}\FaseCAD"; Filename: "{app}\FaseCAD.exe"; WorkingDir: "{app}"; Tasks: desktopicon

[Registry]
Root: HKA; Subkey: "Software\Classes\.edrwz"; Flags: uninsdeletekeyifempty; Tasks: association
Root: HKA; Subkey: "Software\Classes\.edrw"; Flags: uninsdeletekeyifempty; Tasks: association
Root: HKA; Subkey: "Software\Classes\.edrwz\OpenWithProgids"; ValueType: string; ValueName: "FaseCAD.Project"; ValueData: ""; Flags: uninsdeletevalue uninsdeletekeyifempty; Tasks: association
Root: HKA; Subkey: "Software\Classes\.edrw\OpenWithProgids"; ValueType: string; ValueName: "FaseCAD.Project"; ValueData: ""; Flags: uninsdeletevalue uninsdeletekeyifempty; Tasks: association
Root: HKA; Subkey: "Software\Classes\FaseCAD.Project"; ValueType: string; ValueName: ""; ValueData: "FaseCAD"; Flags: uninsdeletekey; Tasks: association
Root: HKA; Subkey: "Software\Classes\FaseCAD.Project\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\FaseCAD.exe,0"; Tasks: association
Root: HKA; Subkey: "Software\Classes\FaseCAD.Project\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\FaseCAD.exe"" ""%1"""; Tasks: association

; Symbols open in FaseCAD with a double click (Brandon, 2026-12-18)
Root: HKA; Subkey: "Software\Classes\.elmt"; ValueType: string; ValueName: ""; ValueData: "FaseCAD.Element"; Flags: uninsdeletevalue uninsdeletekeyifempty; Tasks: elmtassociation
Root: HKA; Subkey: "Software\Classes\.elmt\OpenWithProgids"; ValueType: string; ValueName: "FaseCAD.Element"; ValueData: ""; Flags: uninsdeletevalue uninsdeletekeyifempty; Tasks: elmtassociation
Root: HKA; Subkey: "Software\Classes\FaseCAD.Element"; ValueType: string; ValueName: ""; ValueData: "FaseCAD symbol"; Flags: uninsdeletekey; Tasks: elmtassociation
Root: HKA; Subkey: "Software\Classes\FaseCAD.Element\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\FaseCAD.exe,0"; Tasks: elmtassociation
Root: HKA; Subkey: "Software\Classes\FaseCAD.Element\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\FaseCAD.exe"" ""%1"""; Tasks: elmtassociation

[Run]
Filename: "{app}\FaseCAD.exe"; Description: "{cm:LaunchProgram,FaseCAD}"; WorkingDir: "{app}"; Flags: nowait postinstall skipifsilent

[Code]
// The symbols of FaseCAD changed by the user are copied to their documents
// before a newer version replaces them, or before they are removed.
// elements.manifest, packaged beside the folder, has the SHA-256 and the
// path of each file as it was installed; without it every file is copied.
var
  KeptFolder: String;
  KeptCount: Integer;

function KeepFile(const Root, Name: String): Boolean;
var
  Target: String;
begin
  Target := KeptFolder + '\' + Name;
  Result := ForceDirectories(ExtractFileDir(Target))
    and FileCopy(Root + '\' + Name, Target, False);
  if Result then
    KeptCount := KeptCount + 1;
end;

function KeepOthers(const Root, Folder: String; Known: TStringList): Boolean;
var
  Found: TFindRec;
  Name: String;
begin
  Result := True;
  if FindFirst(Root + '\' + Folder + '*', Found) then
  try
    repeat
      if (Found.Name <> '.') and (Found.Name <> '..') then
      begin
        Name := Folder + Found.Name;
        if Found.Attributes and FILE_ATTRIBUTE_DIRECTORY <> 0 then
          Result := KeepOthers(Root, Name + '\', Known)
        else if Known.IndexOf(Lowercase(Name)) < 0 then
          Result := KeepFile(Root, Name);
      end;
    until (not Result) or (not FindNext(Found));
  finally
    FindClose(Found);
  end;
end;

// Whether a file is there and was written at Date or after it
function IsNewer(const Name: String; const Date: TFileTime): Boolean;
var
  Found: TFindRec;
begin
  Result := False;
  if FindFirst(Name, Found) then
  begin
    FindClose(Found);
    Result := (Found.LastWriteTime.dwHighDateTime > Date.dwHighDateTime)
      or ((Found.LastWriteTime.dwHighDateTime = Date.dwHighDateTime)
      and (Found.LastWriteTime.dwLowDateTime >= Date.dwLowDateTime));
  end;
end;

function KeepSymbols: Boolean;
var
  List: TFindRec;
  Listed: TFileTime;
  Root, Name, Hash: String;
  Lines: TArrayOfString;
  Known: TStringList;
  I: Integer;
begin
  Result := True;
  KeptCount := 0;
  Root := ExpandConstant('{app}\elements');
  if not DirExists(Root) then
    Exit;
  KeptFolder := ExpandConstant('{userdocs}\FaseCAD\')
    + 'elements-' + GetDateTimeString('yyyymmdd-hhnnss', '-', '-');
  Known := TStringList.Create;
  try
    Known.Sorted := True;
    if FindFirst(ExpandConstant('{app}\elements.manifest'), List) then
    begin
      Listed := List.LastWriteTime;
      FindClose(List);
    end;
    if LoadStringsFromFile(ExpandConstant('{app}\elements.manifest'), Lines) then
      for I := 0 to GetArrayLength(Lines) - 1 do
        if Length(Lines[I]) > 65 then
        begin
          Hash := Copy(Lines[I], 1, 64);
          Name := Copy(Lines[I], 66, Length(Lines[I]));
          Known.Add(Lowercase(Name));
          // Its contents are compared when it is newer than the list
          if Result and IsNewer(Root + '\' + Name, Listed)
            and (CompareText(GetSHA256OfFile(Root + '\' + Name), Hash) <> 0) then
            Result := KeepFile(Root, Name);
        end;
    if Result then
      Result := KeepOthers(Root, '', Known);
  except
    Result := False;
  finally
    Known.Free;
  end;
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
begin
  Result := '';
  if not KeepSymbols then
    Result := FmtMessage(CustomMessage('SymbolsNotKept'), [KeptFolder])
  else if KeptCount > 0 then
    SuppressibleMsgBox(FmtMessage(CustomMessage('SymbolsKept'), [KeptFolder]), mbInformation, MB_OK, IDOK);
end;

procedure CurUninstallStepChanged(Step: TUninstallStep);
begin
  if Step = usUninstall then
  begin
    if not KeepSymbols then
    begin
      SuppressibleMsgBox(FmtMessage(CustomMessage('SymbolsNotKept'), [KeptFolder]), mbError, MB_OK, IDOK);
      Abort;
    end;
    if (KeptCount > 0) and (not UninstallSilent) then
      MsgBox(FmtMessage(CustomMessage('SymbolsKept'), [KeptFolder]), mbInformation, MB_OK);
  end;
end;
