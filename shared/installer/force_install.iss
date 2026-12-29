{ Explicit consent applies only to selected full image paths. }
var ForceInstallConsent: Boolean;
#define ManagedPathLibrary ForceSupportLibrary
#include "install_paths.iss"
function InspectInstallTarget(Directory, Product: String; CheckVersion, CheckRunning: Boolean;
  Message: String; Capacity: Cardinal): Boolean;
external 'CheckProductTargetEx@files:{#ForceSupportLibrary} stdcall setuponly delayload';
function QueryInstallProcesses(Directory, Product: String): Integer;
external 'QueryProductProcesses@files:{#ForceSupportLibrary} stdcall setuponly delayload';
function StopInstallProcesses(Directory, Product: String; var Stopped: Cardinal;
  Message: String; Capacity: Cardinal): Boolean;
external 'StopProductProcesses@files:{#ForceSupportLibrary} stdcall setuponly delayload';

function ForceInstallRequested: Boolean;
var I: Integer;
begin
  Result := False;
  for I := 1 to ParamCount do
    if CompareText(ParamStr(I), '/FORCEINSTALL') = 0 then Result := True;
end;

function EnsureInstallReady(Directory, Product: String; const Names: TArrayOfString): String;
var ForceAttempted: Boolean; State, Answer: Integer; Message, Locked: String; Stopped: Cardinal;
begin
  ForceAttempted := False;
  Result := '';
  repeat
    Result := '';
    SetLength(Message, 1024);
    if not InspectInstallTarget(Directory, Product, True, False, Message, 1024) then begin
      Result := BufferText(Message);
      Exit;
    end;
    Locked := '';
    Result := CheckManagedList(Directory, Names, Locked);
    if (Result <> '') or (Locked = '') then Exit;
    Result := Product + ' 有待替换的汉化文件正在使用：' + Locked + #13#10 +
      '请保存工程并关闭占用程序，然后重试。';
    State := QueryInstallProcesses(Directory, Product);
    Log('Process detection after confirmed file conflict: ' + IntToStr(State));
    if State <> 1 then begin
      if WizardSilent then Exit;
      if SuppressibleMsgBox(Result, mbError, MB_RETRYCANCEL, IDCANCEL) = IDRETRY then Continue;
      Exit;
    end;
    Answer := IDCANCEL;
    if (ForceInstallRequested or ForceInstallConsent) and not ForceAttempted then Answer := IDYES
    else if not WizardSilent then
      Answer := SuppressibleMsgBox('待替换文件正在使用：' + Locked + #13#10#13#10 +
        '强制关闭会丢失未保存的工程，请先保存。' + #13#10 +
        '是：强制关闭并继续；否：重新检测；取消：返回安装向导。',
        mbConfirmation, MB_YESNOCANCEL or MB_DEFBUTTON2, IDCANCEL);
    if Answer = IDNO then Continue;
    if Answer <> IDYES then begin
      Exit;
    end;
    ForceInstallConsent := True;
    ForceAttempted := True;
    Stopped := 0;
    SetLength(Message, 1024);
    if not StopInstallProcesses(Directory, Product, Stopped, Message, 1024) then begin
      Result := BufferText(Message);
      if WizardSilent then Exit;
      if SuppressibleMsgBox(Result, mbError, MB_RETRYCANCEL, IDCANCEL) = IDRETRY then Continue;
      Exit;
    end;
    Log('Explicit force-close consent; target processes stopped: ' + IntToStr(Stopped));
    { Revalidate identity, compatibility and state after closing. }
  until False;
end;

procedure RequireInstallReady(Directory, Product: String; const Names: TArrayOfString);
var Detail: String;
begin
  Detail := EnsureInstallReady(Directory, Product, Names);
  if Detail <> '' then RaiseException(Detail);
end;
