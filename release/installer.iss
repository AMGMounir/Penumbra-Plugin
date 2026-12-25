[Setup]
AppName=Penumbra
AppVersion=0.1
DefaultDirName={autopf}\Penumbra
DisableDirPage=yes
PrivilegesRequired=admin
ArchitecturesAllowed=x64
ArchitecturesInstallIn64BitMode=x64
OutputBaseFilename=PenumbraSetup

[Files]
Source: "dist\penumbra_worker\*"; DestDir: "{app}\worker"; Flags: recursesubdirs ignoreversion
Source: "C:\AEDev\build\Penumbra.aex"; DestDir: "{commonpf}\Adobe\Common\Plug-ins\7.0\MediaCore"; Flags: ignoreversion
