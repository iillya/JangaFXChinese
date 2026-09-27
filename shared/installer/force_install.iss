{ Included in [Code] after BufferText. Both the suite and child installers use
  this opt-in path; uninstall continues to use its ordinary running-state guard. }
function InspectInstallTarget(Directory, Product: String; CheckVersion, CheckRunning: Boolean;
  Message: String; Capacity: Cardinal): Boolean;
external 'CheckProductTargetEx@files:{#ForceSupportLibrary} stdcall setuponly delayload';

function StopInstallProcesses(Directory, Product: String; var Stopped: Cardinal;
  Message: String; Capacity: Cardinal): Boolean;
external 'StopProductProcesses@files:{#ForceSupportLibrary} stdcall setuponly delayload';

function ForceInstallRequested: Boolean;
var I: Integer;
begin
  Result := False;
  for I := 1 to ParamCount do
    if CompareText(ParamStr(I), '/FORCEINSTALL') = 0 then begin
      Result := True;
      Exit;
    end;
end;

function ConfirmForceInstall(Products: String): Boolean;
begin
  { A suite child receives this only after its parent obtained consent.
    Silent unattended installs must supply explicit command-line consent. }
  Result := ForceInstallRequested;
  if Result or WizardSilent then Exit;
  if not Result then
    Result := SuppressibleMsgBox(Products + ' 或对应中文启动器正在运行。' + #13#10#13#10 +
      '继续安装将强制关闭这些程序，未保存的工程会丢失。请先保存工程。' + #13#10#13#10 +
      '是否强制关闭并继续安装？', mbConfirmation, MB_YESNO or MB_DEFBUTTON2, IDNO) = IDYES;
end;

function ForceInstallTarget(Directory, Product: String): String;
var Message: String; Stopped: Cardinal;
begin
  Result := '';
  SetLength(Message, 1024);
  Stopped := 0;
  if not StopInstallProcesses(Directory, Product, Stopped, Message, 1024) then
    Result := BufferText(Message);
  Log('Force install ' + Product + ': terminated=' + IntToStr(Stopped));
end;

function EnsureInstallStopped(Directory, Product: String): String;
var Message: String;
begin
  Result := '';
  SetLength(Message, 1024);
  if InspectInstallTarget(Directory, Product, True, True, Message, 1024) then Exit;
  if not ConfirmForceInstall(Product) then begin
    Result := '尚未关闭 ' + Product + '，未开始安装。请保存工程并退出，或确认强制安装。';
    Exit;
  end;
  Result := ForceInstallTarget(Directory, Product);
end;
