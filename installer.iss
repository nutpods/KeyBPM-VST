[Setup]
AppName=KeyBpm
AppVersion=1.0.0
DefaultDirName={commoncf64}\VST3\KeyBpm.vst3
DisableDirPage=yes
PrivilegesRequired=admin
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
UninstallFilesDir={commonpf}\KeyBpm
OutputDir=installer
OutputBaseFilename=KeyBpm-Setup

[Files]
Source: "build\KeyBpm_artefacts\Release\VST3\KeyBpm.vst3\*"; DestDir: "{app}"; Flags: recursesubdirs ignoreversion
