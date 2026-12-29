; One download and selection UI; retain the validated per-product installers.
#ifndef SuiteFiles
  #error Build using tools/build_suite_installer.py
#endif
#define ForceSupportLibrary "suite-support.dll"

[Setup]
AppId=JangaFXChinese.Suite
AppName=JangaFX 中文补丁
AppVersion={#PackageVersion}
VersionInfoVersion={#PackageVersion}
VersionInfoProductVersion={#PackageVersion}
AppPublisher=神说要凑数
AppPublisherURL=https://space.bilibili.com/281243426
CreateAppDir=no
Uninstallable=no
DisableDirPage=yes
DisableProgramGroupPage=yes
OutputDir={#SuiteOutput}
OutputBaseFilename=JangaFXChinese-v{#PackageVersion}-Setup
SetupIconFile={#SuiteIcon}
SetupArchitecture=x64
ArchitecturesAllowed=x64os
ArchitecturesInstallIn64BitMode=x64os
MinVersion=10.0
WizardStyle=modern light windows11
WizardSizePercent=110
Compression=lzma2
SolidCompression=yes
CloseApplications=no
RestartApplications=no
RestartIfNeededByRun=no
SetupLogging=yes
ShowComponentSizes=yes
UsePreviousTasks=no
#ifdef SuiteTest
PrivilegesRequired=lowest
#else
PrivilegesRequired=admin
#endif

[Languages]
Name: "chinesesimp"; MessagesFile: "compiler:Languages\ChineseSimplified.isl"

[LangOptions]
DialogFontName=Microsoft YaHei UI
DialogFontSize=10

[Messages]
SelectComponentsLabel2=请选择需要安装或更新中文补丁的软件。已检测到的软件会自动勾选。
ComponentsDiskSpaceMBLabel=所选补丁预计占用至少 [mb] MB（含卸载文件预留，不含升级备份）。
FinishedLabel=所选中文补丁已安装。请从各软件的“中文版”快捷方式启动。%n%n四款软件分别管理卸载，可在 Windows“已安装的应用”中卸载对应的中文补丁；原软件与工程文件保留。

[Types]
Name: "custom"; Description: "选择软件"; Flags: iscustom

[Components]
Name: "embergen"; Description: "EmberGen"; Types: custom; ExtraDiskSpaceRequired: {#EmberGenInstallSize}
Name: "geogen"; Description: "GeoGen"; Types: custom; ExtraDiskSpaceRequired: {#GeoGenInstallSize}
Name: "illugen"; Description: "IlluGen"; Types: custom; ExtraDiskSpaceRequired: {#IlluGenInstallSize}
Name: "liquigen"; Description: "LiquiGen"; Types: custom; ExtraDiskSpaceRequired: {#LiquiGenInstallSize}

[Tasks]
Name: "desktopicon"; Description: "创建所选软件的中文版桌面快捷方式"
Name: "startmenuicon"; Description: "创建所选软件的中文版开始菜单快捷方式"
Name: "fileassociation"; Description: "将所选软件的工程格式关联到中文版启动器"

[Files]
#include SuiteFiles

[Code]
var
  Products, Components, Packages, PackageHashes: TArrayOfString;
  DirectoryPage: TInputDirWizardPage;
  LogDirectory: String;
  SupportVerified: Boolean;
  ForceConsents: array of Boolean;
  SuiteWarnings: String;
  PackageDestinations: TArrayOfString;
  InstallSizes: array of Int64;

function BufferText(Buffer: String): String;
var Terminator: Integer;
begin
  Terminator := Pos(#0, Buffer);
  if Terminator > 0 then Result := Copy(Buffer, 1, Terminator - 1)
  else Result := Buffer;
end;

#include "force_install.iss"

function CreateInstallProgress(Window: NativeUInt; Base, Span: Integer; Channel: String; Capacity: Cardinal): Boolean;
external 'CreateInstallProgress@files:suite-support.dll stdcall setuponly delayload';
function CloseInstallProgress(Window: NativeUInt): Integer;
external 'CloseInstallProgress@files:suite-support.dll stdcall setuponly delayload';

function HasHost(Directory, Product: String): Boolean;
begin
  Result := (Directory <> '') and FileExists(AddBackslash(Directory) + Product + '.exe');
end;

function SuitePayloadNames(Index: Integer): TArrayOfString;
var Rest, Name: String; Separator, Count: Integer;
begin
  SetArrayLength(Result, 0);
  Rest := PackageDestinations[Index];
  while Rest <> '' do begin
    Separator := Pos(';', Rest);
    if Separator = 0 then Break;
    Name := Copy(Rest, 1, Separator - 1);
    Delete(Rest, 1, Separator);
    Count := GetArrayLength(Result);
    SetArrayLength(Result, Count + 1);
    Result[Count] := Name;
  end;
end;

function RegistryDirectory(Root: Integer; Key, Product: String): String;
var Candidate: String;
begin
  Result := '';
  if RegQueryStringValue(Root, Key, 'InstallLocation', Candidate) and HasHost(Candidate, Product) then
    Result := RemoveBackslashUnlessRoot(Candidate);
end;

function DetectDirectory(Product: String): String;
var
  Key, Candidate: String;
begin
  Key := 'Software\Microsoft\Windows\CurrentVersion\Uninstall\' + Product + 'Chinese.Inno_is1';
  Result := RegistryDirectory(HKLM64, Key, Product);
  if Result = '' then Result := RegistryDirectory(HKCU, Key, Product);
  if Result = '' then begin
    if RegQueryStringValue(HKLM64, 'Software\Microsoft\Windows\CurrentVersion\App Paths\' + Product + '.exe', '', Candidate) then
      if HasHost(ExtractFileDir(Candidate), Product) then Result := ExtractFileDir(Candidate);
  end;
  if Result = '' then begin
    Candidate := ExpandConstant('{autopf}\JangaFX\') + Product;
    if HasHost(Candidate, Product) then Result := Candidate;
  end;
end;

procedure SelectDetectedProducts;
var I: Integer; Selection, Requested: String;
begin
  Selection := '';
  for I := 0 to GetArrayLength(Components) - 1 do begin
    if Selection <> '' then Selection := Selection + ',';
    Selection := Selection + '!' + Components[I];
  end;
  WizardSelectComponents(Selection);
  Requested := ExpandConstant('{param:COMPONENTS|__auto__}');
  if Requested <> '__auto__' then WizardSelectComponents(Requested)
  else
    for I := 0 to GetArrayLength(Products) - 1 do
      if HasHost(DirectoryPage.Values[I], Products[I]) then WizardSelectComponents(Components[I]);
end;

procedure InitializeWizard;
var I: Integer; Candidate: String;
begin
  #include SuiteCode
  DirectoryPage := CreateInputDirPage(wpSelectComponents, '确认软件目录',
    '选择包含原软件 EXE 的目录', '只需确认已勾选的软件。未勾选的项目不会安装。', False, '');
  for I := 0 to GetArrayLength(Products) - 1 do begin
    DirectoryPage.Add(Products[I] + '：');
    Candidate := ExpandConstant('{param:' + Products[I] + 'DIR|}');
    if Candidate = '' then Candidate := DetectDirectory(Products[I]);
    if Candidate = '' then Candidate := ExpandConstant('{autopf}\JangaFX\') + Products[I];
    DirectoryPage.Values[I] := Candidate;
  end;
  SelectDetectedProducts;
end;

procedure CurPageChanged(CurPageID: Integer);
var I: Integer; Selected: Boolean;
begin
  if CurPageID <> DirectoryPage.ID then Exit;
  for I := 0 to GetArrayLength(Products) - 1 do begin
    Selected := WizardIsComponentSelected(Components[I]);
    DirectoryPage.Edits[I].Enabled := Selected;
    DirectoryPage.Buttons[I].Enabled := Selected;
  end;
end;

function ValidateSelection: String;
var
  I, SelectedCount: Integer;
  Directory, Message, Owner, Patch, Destination, Locked: String;
  Names: TArrayOfString;
  J: Integer;
begin
  Result := '';
  if not SupportVerified then begin
    ExtractTemporaryFile('suite-support.dll');
    if GetSHA256OfFile(ExpandConstant('{tmp}\suite-support.dll')) <> '{#SupportHash}' then begin
      Result := '安装目录检查组件校验失败。';
      Exit;
    end;
    SupportVerified := True;
  end;
  SelectedCount := 0;
  for I := 0 to GetArrayLength(Products) - 1 do begin
    if WizardIsComponentSelected(Components[I]) then begin
      SelectedCount := SelectedCount + 1;
      Directory := RemoveBackslashUnlessRoot(Trim(DirectoryPage.Values[I]));
      DirectoryPage.Values[I] := Directory;
      SetLength(Message, 1024);
      if not InspectInstallTarget(Directory, Products[I], True, False, Message, 1024) then begin
        Result := Products[I] + '：' + BufferText(Message);
        Exit;
      end;
      Owner := GetIniString('Install', 'Owner', '', Directory + '\ChineseLauncher\.inno\install-state.ini');
      if (Owner <> '') and (Owner <> Products[I] + 'Chinese.Inno') then begin
        Result := Products[I] + '：补丁目录属于另一安装器，已停止覆盖。';
        Exit;
      end;
      Names := SuitePayloadNames(I);
      Locked := '';
      Result := CheckManagedList(Directory, Names, Locked);
      if Result <> '' then begin
        Result := Products[I] + '：' + Result;
        Exit;
      end;
      if (Products[I] <> 'EmberGen') and (Owner = '') then begin
        Patch := Directory + '\ChineseLauncher\';
        if FileExists(Patch + '.inno\install-state.ini') then begin
          Result := Products[I] + '：安装归属记录不可确认。';
          Exit;
        end;
        for J := 0 to GetArrayLength(Names) - 1 do begin
          Destination := Patch + Names[J];
          if FileExists(Destination) or DirExists(Destination) then begin
            Result := Products[I] + '：已有同名汉化文件且没有安装归属：' + Destination;
            Exit;
          end;
        end;
      end;
    end;
  end;
  if SelectedCount = 0 then Result := '请至少选择一款已安装的软件。';
end;

function NextButtonClick(CurPageID: Integer): Boolean;
var I, Count: Integer; Message: String;
begin
  Result := True;
  if CurPageID = wpSelectComponents then begin
    Count := 0;
    for I := 0 to GetArrayLength(Components) - 1 do
      if WizardIsComponentSelected(Components[I]) then Count := Count + 1;
    Result := Count > 0;
    if not Result then SuppressibleMsgBox('请至少选择一款已安装的软件。', mbError, MB_OK, IDOK);
  end;
  if CurPageID = DirectoryPage.ID then begin
    { Check all paths before presenting a running-process confirmation. }
    Message := ValidateSelection;
    Result := Message = '';
    if not Result then SuppressibleMsgBox(Message, mbError, MB_OK, IDOK);
  end;
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
var I: Integer;
begin
  { Finish every path/ownership/payload check before closing any application. }
  SetArrayLength(ForceConsents, GetArrayLength(Products));
  Result := ValidateSelection;
  if Result <> '' then Exit;
  try
    for I := 0 to GetArrayLength(Products) - 1 do
      if WizardIsComponentSelected(Components[I]) then begin
        ExtractTemporaryFile(Packages[I]);
        if GetSHA256OfFile(ExpandConstant('{tmp}\') + Packages[I]) <> PackageHashes[I] then begin
          Result := Products[I] + ' 安装包校验失败，尚未关闭软件或开始安装。';
          Exit;
        end;
      end;
  except
    Result := '无法准备安装文件：' + GetExceptionMessage;
    Exit;
  end;
  SuiteWarnings := '';
  for I := 0 to GetArrayLength(Products) - 1 do
    if WizardIsComponentSelected(Components[I]) then begin
      ForceInstallConsent := ForceInstallRequested;
      Result := EnsureInstallReady(DirectoryPage.Values[I], Products[I], SuitePayloadNames(I));
      ForceConsents[I] := ForceInstallConsent;
      if Result <> '' then begin Result := Products[I] + '：' + Result; Exit; end;
    end;
  Result := ValidateSelection;
end;

function SelectedTasks: String;
begin
  Result := '';
  if WizardIsTaskSelected('desktopicon') then Result := 'desktopicon';
  if WizardIsTaskSelected('startmenuicon') then begin
    if Result <> '' then Result := Result + ',';
    Result := Result + 'startmenuicon';
  end;
  if WizardIsTaskSelected('fileassociation') then begin
    if Result <> '' then Result := Result + ',';
    Result := Result + 'fileassociation';
  end;
end;

procedure CurStepChanged(CurStep: TSetupStep);
var
  I, ExitCode, Count, Current, Base, Boundary: Integer;
  TotalSize, CompletedSize: Int64;
  Filename, Parameters, ChildLog, Channel, Warning: String;
  ProgressConnected: Boolean;
begin
  if CurStep <> ssInstall then Exit;
  #ifdef SuiteTest
  LogDirectory := ExpandConstant('{param:TESTLOGDIR|{tmp}}');
  #else
  try
    LogDirectory := ExpandConstant('{localappdata}\JangaFXChinese\install-logs\') +
      GetDateTimeString('yyyymmdd-hhnnss', '-', ':');
  except
    LogDirectory := '';
  end;
  #endif
  if (LogDirectory = '') or not ForceDirectories(LogDirectory) then begin
    LogDirectory := ExpandConstant('{tmp}\JangaFXChildLogs');
    if not ForceDirectories(LogDirectory) then RaiseException('无法创建临时安装日志目录。');
    Log('Using temporary child logs: ' + LogDirectory);
  end;
  Count := 0;
  TotalSize := 0;
  for I := 0 to GetArrayLength(Products) - 1 do
    if WizardIsComponentSelected(Components[I]) then begin
      Count := Count + 1;
      TotalSize := TotalSize + InstallSizes[I];
    end;
  Current := 0;
  CompletedSize := 0;
  WizardForm.ProgressGauge.Max := 65535;
  WizardForm.ProgressGauge.Position := 0;
  for I := 0 to GetArrayLength(Products) - 1 do
    if WizardIsComponentSelected(Components[I]) then begin
      Current := Current + 1;
      Base := CompletedSize * 65535 div TotalSize;
      Boundary := (CompletedSize + InstallSizes[I]) * 65535 div TotalSize;
      WizardForm.ProgressGauge.Position := Base;
      WizardForm.StatusLabel.Caption := '正在安装（' + IntToStr(Current) + '/' + IntToStr(Count) + '）：' + Products[I] + ' 中文补丁…';
      WizardForm.FilenameLabel.Caption := DirectoryPage.Values[I] + '\ChineseLauncher';
      Filename := ExpandConstant('{tmp}\') + Packages[I];
      ChildLog := LogDirectory + '\' + Products[I] + '.log';
      Parameters := '/SP- /VERYSILENT /SUPPRESSMSGBOXES /NORESTART /DIR="' + DirectoryPage.Values[I] +
        '" /TASKS="' + SelectedTasks + '" /LOG="' + ChildLog + '"';
      if ForceConsents[I] then Parameters := Parameters + ' /FORCEINSTALL';
      SetLength(Channel, 128);
      ProgressConnected := CreateInstallProgress(WizardForm.ProgressGauge.Handle, Base, Boundary - Base, Channel, 128);
      if ProgressConnected then Parameters := Parameters + ' /SUITEPROGRESS="' + BufferText(Channel) + '"';
      Log('Installing ' + Products[I] + ' into ' + DirectoryPage.Values[I]);
      try
        if not Exec(Filename, Parameters, '', SW_HIDE, ewWaitUntilTerminated, ExitCode) then
          RaiseException(Products[I] + ' 安装器无法启动：' + SysErrorMessage(ExitCode));
      finally
        if ProgressConnected then Log('Child progress: ' + IntToStr(CloseInstallProgress(WizardForm.ProgressGauge.Handle)));
      end;
      if ExitCode <> 0 then
        RaiseException(Products[I] + ' 安装未完成，退出码 ' + IntToStr(ExitCode) + '。日志：' + ChildLog);
      CompletedSize := CompletedSize + InstallSizes[I];
      WizardForm.ProgressGauge.Position := Boundary;
      Log('Installed ' + Products[I] + ', exit=0');
      Warning := GetIniString('Install', 'Warnings', '', DirectoryPage.Values[I] + '\ChineseLauncher\.inno\install-state.ini');
      if Warning <> '' then SuiteWarnings := SuiteWarnings + Products[I] + '：' + Warning + #13#10;
    end;
  WizardForm.StatusLabel.Caption := '所选中文补丁安装完成。';
  WizardForm.FilenameLabel.Caption := '';
end;

<event('CurPageChanged')>
procedure SuitePolicyPageChanged(CurPageID: Integer);
begin
  if (CurPageID = wpFinished) and (SuiteWarnings <> '') then begin
    WizardForm.FinishedHeadingLabel.Caption := '安装成功，部分附加功能未完成';
    WizardForm.FinishedLabel.Caption := SuiteWarnings + #13#10 + '详情请查看各产品安装日志。';
  end;
end;
