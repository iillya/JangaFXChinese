{ Only retire the exact dictionary filenames shipped by earlier releases.
  Back them up and verify hashes first; preserve user-created dictionaries. }
#ifndef CurrentDictionaryNames
  #define CurrentDictionaryNames ";dictionary_zh.json;"
#endif
function LegacyDictionaryNames(Product: String): String;
begin
  if Product = 'EmberGen' then begin
    Result := ';dictionary_coverage_zh.json;dictionary_interface_zh.json;' +
      'dictionary_nodes_ui_zh.json;dictionary_project_content_zh.json;' +
      'dictionary_project_presets_zh.json;dictionary_ui_zh.json;dictionary_display_enums_zh.json;';
    Exit;
  end;
  Result := ';dictionary_carryover_zh.json;dictionary_common_zh.json;' +
    'dictionary_coverage_zh.json;dictionary_cross_reused_zh.json;dictionary_cross_ui_zh.json;' +
    'dictionary_dynamic_zh.json;dictionary_help_carryover_zh.json;dictionary_help_manual_zh.json;' +
    'dictionary_help_zh.json;dictionary_product_zh.json;dictionary_project_content_zh.json;' +
    'dictionary_project_presets_zh.json;dictionary_ui_zh.json;dictionary_display_enums_zh.json;';
  if (Product = 'GeoGen') or (Product = 'IlluGen') then
    Result := Result + 'dictionary_node_presets_zh.json;';
  if (Product = 'IlluGen') or (Product = 'LiquiGen') then
    Result := Result + 'dictionary_live_ui_zh.json;';
end;

procedure MigrateLegacyDictionaries(Product: String);
var
  Names, Files: TArrayOfString;
  Entry: TFindRec;
  Known, Current, Source, Backup, Base, Target: String;
  Count, I, Suffix: Integer;
begin
  Known := LegacyDictionaryNames(Product);
  Current := Lowercase('{#CurrentDictionaryNames}');
  Count := 0;
  if FindFirst(InstallRoot + '\translations\*_zh.json', Entry) then begin
    try
      repeat
        if (Pos(';' + Lowercase(Entry.Name) + ';', Known) > 0) and
          (Pos(';' + Lowercase(Entry.Name) + ';', Current) = 0) then begin
          if (Entry.Attributes and $410) <> 0 then
            RaiseException('旧词典路径不是普通文件，已停止清理：' + Entry.Name);
          SetArrayLength(Files, Count + 1);
          SetArrayLength(Names, Count + 1);
          Files[Count] := InstallRoot + '\translations\' + Entry.Name;
          Names[Count] := Entry.Name;
          Count := Count + 1;
        end;
      until not FindNext(Entry);
    finally
      FindClose(Entry);
    end;
  end;
  if Count = 0 then Exit;
  #ifdef TestMode
  Base := InstallRoot + '\.inno\backups\dictionary-migration-';
  #else
  Base := ExpandConstant('{localappdata}') + '\JangaFXChinese\' + Product + '\dictionary-backups\';
  #endif
  Base := Base + GetDateTimeString('yyyymmdd-hhnnss', '-', ':');
  Backup := Base;
  Suffix := 0;
  while DirExists(Backup) do begin
    Suffix := Suffix + 1;
    Backup := Base + '-' + IntToStr(Suffix);
  end;
  RequireInstallDirectory(Backup);
  if not ForceDirectories(Backup) then RaiseException('无法创建旧词典备份，未删除旧词典。');
  for I := 0 to Count - 1 do begin
    Source := Files[I];
    if InspectManagedInstallPath(Source, False, PathInspectOnly) <> 0 then
      RaiseException('旧词典路径不可安全访问，已保留原文件：' + Source);
    Target := Backup + '\' + Names[I];
    if not CopyFile(Source, Target, True) or
      (GetSHA256OfFile(Source) <> GetSHA256OfFile(Target)) then
      RaiseException('无法验证旧词典备份，未删除旧词典：' + Source);
  end;
  for I := 0 to Count - 1 do
    if not DeleteFile(Files[I]) then RaiseException('旧词典已备份，但无法移除：' + Files[I]);
  Log('Retired dictionaries backed up: ' + Backup);
end;
