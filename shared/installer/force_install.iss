{ Explicit consent applies only to selected full image paths. }
var ForceInstallConsent: Boolean;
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

function EnsureInstallStopped(Directory, Product: String): String;
var State, Answer: Integer; Message: String; Stopped: Cardinal;
begin
  Result := '';
  repeat
    Result := '';
    SetLength(Message, 1024);
    if not InspectInstallTarget(Directory, Product, True, False, Message, 1024) then begin
      Result := BufferText(Message);
      Exit;
    end;
    State := QueryInstallProcesses(Directory, Product);
    if State = 0 then Exit;
    if State < 0 then begin
      Result := '无法确认目标软件的运行状态，请检查进程访问权限后重新检测。';
      if WizardSilent then Exit;
      if SuppressibleMsgBox(Result, mbError, MB_RETRYCANCEL, IDCANCEL) = IDRETRY then Continue;
      Exit;
    end;
    Answer := IDCANCEL;
    if (ForceInstallRequested or ForceInstallConsent) then Answer := IDYES
    else if not WizardSilent then
      Answer := SuppressibleMsgBox(Product + ' 或对应中文启动器正在运行。' + #13#10#13#10 +
        '强制关闭会丢失未保存的工程，请先保存。' + #13#10 +
        '是：强制关闭并继续；否：重新检测；取消：返回安装向导。',
        mbConfirmation, MB_YESNOCANCEL or MB_DEFBUTTON2, IDCANCEL);
    if Answer = IDNO then Continue;
    if Answer <> IDYES then begin
      Result := '目标软件仍在运行，尚未替换汉化文件。保存并关闭后可重新安装。';
      Exit;
    end;
    ForceInstallConsent := True;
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
