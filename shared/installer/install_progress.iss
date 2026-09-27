{ Child installers forward real Inno progress to the parent suite. No disk polling. }
function ReportInstallProgress(Channel: String; Current, Maximum: Integer): Boolean;
external 'ReportInstallProgress@files:{#ForceSupportLibrary} stdcall setuponly delayload';

procedure CurInstallProgressChanged(CurProgress, MaxProgress: Integer);
var Channel: String;
begin
  Channel := ExpandConstant('{param:SUITEPROGRESS|}');
  if Channel <> '' then ReportInstallProgress(Channel, CurProgress, MaxProgress);
end;
