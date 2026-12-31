Unicode true
!include "MUI2.nsh"
!include "x64.nsh"
!define APP "Memory Killer"
!define VER "0.15.0"
!define UNKEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\MemoryKiller"
Name "${APP}"
OutFile "MemoryKiller-Setup.exe"
InstallDir "$PROGRAMFILES64\${APP}"
RequestExecutionLevel admin
!define MUI_ICON "app.ico"
!define MUI_UNICON "app.ico"
!define MUI_FINISHPAGE_RUN "$INSTDIR\MemoryKiller.exe"
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"
!insertmacro MUI_LANGUAGE "Turkish"

Function .onInit
  ${IfNot} ${RunningX64}
    MessageBox MB_ICONSTOP "64-bit Windows 10 or 11 is required."
    Abort
  ${EndIf}
  SetRegView 64
FunctionEnd

Section
  ; close a running copy so the exe can be replaced
  nsExec::Exec '"$SYSDIR\taskkill.exe" /f /im MemoryKiller.exe'
  Sleep 800
  SetShellVarContext all
  SetOutPath "$INSTDIR"
  File "MemoryKiller.exe"
  WriteUninstaller "$INSTDIR\Uninstall.exe"
  CreateShortCut "$SMPROGRAMS\${APP}.lnk" "$INSTDIR\MemoryKiller.exe"
  CreateShortCut "$DESKTOP\${APP}.lnk" "$INSTDIR\MemoryKiller.exe"
  WriteRegStr HKLM "${UNKEY}" "DisplayName" "${APP}"
  WriteRegStr HKLM "${UNKEY}" "DisplayVersion" "${VER}"
  WriteRegStr HKLM "${UNKEY}" "DisplayIcon" "$INSTDIR\MemoryKiller.exe"
  WriteRegStr HKLM "${UNKEY}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
SectionEnd

Section "Uninstall"
  SetRegView 64
  SetShellVarContext all
  nsExec::Exec '"$SYSDIR\taskkill.exe" /f /im MemoryKiller.exe'
  nsExec::Exec '"$SYSDIR\schtasks.exe" /delete /tn MemoryKiller /f'
  nsExec::Exec '"$SYSDIR\schtasks.exe" /delete /tn MemoryKillerSkipUac /f'
  Sleep 800
  Delete "$INSTDIR\MemoryKiller.exe"
  Delete "$INSTDIR\settings.ini"
  Delete "$INSTDIR\settings.ini.tmp"
  Delete "$INSTDIR\test-report.txt"
  Delete "$INSTDIR\Uninstall.exe"
  RMDir "$INSTDIR"
  Delete "$SMPROGRAMS\${APP}.lnk"
  Delete "$DESKTOP\${APP}.lnk"
  DeleteRegKey HKLM "${UNKEY}"
SectionEnd
