{ Vendored common installer policy; see INSTALLER_POLICY.md. }
var
  InstallWarnings: String;

procedure AddInstallWarning(Detail: String);
begin
  if Detail = '' then Exit;
  Log('Optional operation warning: ' + Detail);
  if Pos(Detail, InstallWarnings) = 0 then begin
    if InstallWarnings <> '' then InstallWarnings := InstallWarnings + #13#10;
    InstallWarnings := InstallWarnings + Detail;
  end;
end;

procedure FinishInstallPolicy;
var Summary: String;
begin
  { Persist for suite aggregation and support, without changing core success. }
  Summary := InstallWarnings;
  StringChangeEx(Summary, #13#10, ' | ', True);
  if not SetIniString('Install', 'Warnings', Summary, StateFile) then
    AddInstallWarning('无法保存附加功能警告，请保留安装日志。');
end;

<event('CurPageChanged')>
procedure InstallPolicyPageChanged(CurPageID: Integer);
begin
  if CurPageID <> wpFinished then Exit;
  if InstallWarnings <> '' then begin
    WizardForm.FinishedHeadingLabel.Caption := '安装成功，部分附加功能未完成';
    WizardForm.FinishedLabel.Caption := WizardForm.FinishedLabel.Caption + #13#10#13#10 +
      InstallWarnings + #13#10 + '可使用中文快捷方式启动；详情请查看安装日志。';
  end;
end;
