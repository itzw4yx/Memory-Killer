Unicode True
!include "MUI2.nsh"
!include "x64.nsh"
Name "Memory Killer"
OutFile "MemoryKiller-Setup.exe"
InstallDir "$PROGRAMFILES64\Memory Killer"
RequestExecutionLevel admin
!define MUI_ICON "app.ico"
!define MUI_FINISHPAGE_RUN
!define MUI_FINISHPAGE_RUN_FUNCTION Launch
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_LANGUAGE "English"
!insertmacro MUI_LANGUAGE "Turkish"
!define KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\MemoryKiller"

Function Launch
  ExecShell "" "$INSTDIR\MemoryKiller.exe"
FunctionEnd

Section
  FindWindow $0 "MemoryKiller"
  ${If} $0 != 0
    MessageBox MB_ICONSTOP "Close Memory Killer from the tray icon, then run setup again."
    Abort
  ${EndIf}
  SetOutPath "$APPDATA\MemoryKiller"
  File "logo.png"
  SetOutPath "$INSTDIR"
  File "MemoryKiller.exe"
  WriteUninstaller "$INSTDIR\Uninstall.exe"
  CreateShortcut "$DESKTOP\Memory Killer.lnk" "$INSTDIR\MemoryKiller.exe"
  CreateShortcut "$SMPROGRAMS\Memory Killer.lnk" "$INSTDIR\MemoryKiller.exe"
  SetRegView 64
  WriteRegStr HKLM "${KEY}" "DisplayName" "Memory Killer"
  WriteRegStr HKLM "${KEY}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
SectionEnd

Section "Uninstall"
  Delete "$DESKTOP\Memory Killer.lnk"
  Delete "$SMPROGRAMS\Memory Killer.lnk"
  Delete "$INSTDIR\MemoryKiller.exe"
  Delete "$INSTDIR\Uninstall.exe"
  RMDir "$INSTDIR"
  SetRegView 64
  DeleteRegKey HKLM "${KEY}"
SectionEnd
