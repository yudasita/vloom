; VLOOM Windows x64 Installer (VST3 + Standalone, Inno Setup 6)
; ビルド例:
;   ISCC.exe /DAppVersion=1.0.0 /DVst3Source="..\..\Builds\VisualStudio2022\x64\Release\VST3\VLOOM.vst3" /DStandaloneSource="..\..\Builds\VisualStudio2022\x64\Release\Standalone Plugin\VLOOM.exe" /DOutputDir="..\..\dist" VLOOM.iss

#ifndef AppVersion
  #define AppVersion "1.0.0"
#endif

#ifndef Vst3Source
  #define Vst3Source "..\..\Builds\VisualStudio2022\x64\Release\VST3\VLOOM.vst3"
#endif

#ifndef StandaloneSource
  #define StandaloneSource "..\..\Builds\VisualStudio2022\x64\Release\Standalone Plugin\VLOOM.exe"
#endif

#ifndef OutputDir
  #define OutputDir "..\..\dist"
#endif

[Setup]
AppId={{8B6E4F2A-3D91-4C7B-A5E2-9F0C1D2E3A4B}
AppName=VLOOM
AppVersion={#AppVersion}
AppVerName=VLOOM {#AppVersion}
AppPublisher=yuda
AppPublisherURL=https://yuda.world
AppSupportURL=https://github.com/yudasita/vloom/issues
AppUpdatesURL=https://github.com/yudasita/vloom/releases
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
DefaultDirName={commonpf64}\VLOOM
DisableDirPage=yes
DisableProgramGroupPage=yes
UsePreviousAppDir=no
DirExistsWarning=no
CreateAppDir=yes
UninstallFilesDir={app}
Uninstallable=yes
UninstallDisplayName=VLOOM {#AppVersion}
OutputDir={#OutputDir}
OutputBaseFilename=VLOOM-{#AppVersion}-Windows-x64-Setup
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
InfoBeforeFile=info_before.txt
InfoAfterFile=info_after.txt
LanguageDetectionMethod=uilanguage
ShowLanguageDialog=auto

[Languages]
Name: "japanese"; MessagesFile: "compiler:Languages\Japanese.isl"
Name: "english"; MessagesFile: "compiler:Default.isl"

[CustomMessages]
japanese.TypeFull=フルインストール (VST3 + Standalone)
japanese.TypeVst3Only=VST3 プラグインのみ
japanese.TypeStandaloneOnly=Standalone アプリのみ
japanese.TypeCustom=カスタムインストール
japanese.ComponentVst3=VST3 プラグイン (C:\Program Files\Common Files\VST3\VLOOM.vst3)
japanese.ComponentStandalone=Standalone アプリ (C:\Program Files\VLOOM\VLOOM.exe)
japanese.LaunchStandalone=VLOOM Standalone を起動
english.TypeFull=Full installation (VST3 + Standalone)
english.TypeVst3Only=VST3 plugin only
english.TypeStandaloneOnly=Standalone app only
english.TypeCustom=Custom installation
english.ComponentVst3=VST3 plugin (C:\Program Files\Common Files\VST3\VLOOM.vst3)
english.ComponentStandalone=Standalone app (C:\Program Files\VLOOM\VLOOM.exe)
english.LaunchStandalone=Launch VLOOM Standalone

[Types]
Name: "full"; Description: "{cm:TypeFull}"
Name: "vst3only"; Description: "{cm:TypeVst3Only}"
Name: "standaloneonly"; Description: "{cm:TypeStandaloneOnly}"
Name: "custom"; Description: "{cm:TypeCustom}"; Flags: iscustom

[Components]
Name: "vst3"; Description: "{cm:ComponentVst3}"; Types: full vst3only custom
Name: "standalone"; Description: "{cm:ComponentStandalone}"; Types: full standaloneonly custom

[InstallDelete]
; 旧アルファ版 HarmonyVisualizer.vst3 のみを主要なプラグインディレクトリから削除する（Standalone 版は触らない）
Type: filesandordirs; Name: "{commoncf64}\VST3\HarmonyVisualizer.vst3"; Components: vst3
Type: filesandordirs; Name: "{commoncf32}\VST3\HarmonyVisualizer.vst3"; Components: vst3
Type: filesandordirs; Name: "{localappdata}\Programs\Common\VST3\HarmonyVisualizer.vst3"; Components: vst3
Type: filesandordirs; Name: "{commonpf64}\VstPlugins\HarmonyVisualizer.vst3"; Components: vst3
Type: filesandordirs; Name: "{commonpf64}\Steinberg\VstPlugins\HarmonyVisualizer.vst3"; Components: vst3
Type: filesandordirs; Name: "{commonpf32}\VstPlugins\HarmonyVisualizer.vst3"; Components: vst3
Type: filesandordirs; Name: "{commonpf32}\Steinberg\VstPlugins\HarmonyVisualizer.vst3"; Components: vst3
; 既存の VLOOM.vst3 / VLOOM.exe をクリーンに更新するため事前削除
Type: filesandordirs; Name: "{commoncf64}\VST3\VLOOM.vst3"; Components: vst3
Type: files; Name: "{app}\VLOOM.exe"; Components: standalone

[Files]
Source: "{#Vst3Source}\*"; DestDir: "{commoncf64}\VST3\VLOOM.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs; Components: vst3
Source: "{#StandaloneSource}"; DestDir: "{app}"; DestName: "VLOOM.exe"; Flags: ignoreversion; Components: standalone

[Icons]
Name: "{autoprograms}\VLOOM"; Filename: "{app}\VLOOM.exe"; Components: standalone

[UninstallDelete]
Type: filesandordirs; Name: "{commoncf64}\VST3\VLOOM.vst3"
Type: files; Name: "{app}\VLOOM.exe"

[Run]
Filename: "{app}\VLOOM.exe"; Description: "{cm:LaunchStandalone}"; Flags: nowait postinstall skipifsilent unchecked; Components: standalone

[Code]
procedure RemoveLegacyVst3InDir(const BaseDir: String);
var
  TargetPath: String;
begin
  if BaseDir = '' then
    Exit;

  TargetPath := AddBackslash(BaseDir) + 'HarmonyVisualizer.vst3';

  if DirExists(TargetPath) then
  begin
    Log('Removing legacy VST3 directory: ' + TargetPath);
    DelTree(TargetPath, True, True, True);
  end
  else if FileExists(TargetPath) then
  begin
    Log('Removing legacy VST3 file: ' + TargetPath);
    DeleteFile(TargetPath);
  end;
end;

procedure RemoveLegacyVst3FromRegistry(const RootKey: Integer; const SubKeyName: String);
var
  VstDir: String;
begin
  if RegQueryStringValue(RootKey, SubKeyName, 'VSTPluginsPath', VstDir) then
  begin
    RemoveLegacyVst3InDir(VstDir);
  end;
end;

procedure CurStepChanged(CurStep: TSetupStep);
begin
  if (CurStep = ssInstall) and WizardIsComponentSelected('vst3') then
  begin
    // レジストリに登録されたカスタム VST プラグインディレクトリも確認する
    RemoveLegacyVst3FromRegistry(HKLM, 'SOFTWARE\VST');
    RemoveLegacyVst3FromRegistry(HKLM, 'SOFTWARE\WOW6432Node\VST');
    RemoveLegacyVst3FromRegistry(HKCU, 'SOFTWARE\VST');
  end;
end;
