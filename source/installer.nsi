Unicode true
SetCompressor zlib
!include "MUI2.nsh"
!include "x64.nsh"
!include "FileFunc.nsh"
!define APP "Memory Killer"
!define VER "2.0"
!define UNKEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\MemoryKiller"
Name "${APP}"
OutFile "MemoryKiller-Setup.exe"
InstallDir "$PROGRAMFILES64\${APP}"
RequestExecutionLevel admin
!macro CLOSEAPP
  FindWindow $0 "MemoryKiller"
  SendMessage $0 16 0 0 /TIMEOUT=3000
  Sleep 500
  nsExec::Exec '"$SYSDIR\taskkill.exe" /F /IM MemoryKiller.exe'
  Pop $0
  Sleep 800
!macroend

!macro PURGE
  !insertmacro CLOSEAPP
  nsExec::Exec '"$SYSDIR\schtasks.exe" /Delete /TN "MemoryKiller" /F'
  Pop $0
  nsExec::Exec '"$SYSDIR\schtasks.exe" /Delete /TN "MemoryKillerSkipUac" /F'
  Pop $0
  SetRegView 64
  DeleteRegValue HKCU "Software\Microsoft\Windows\CurrentVersion\Run" "MemoryKiller"
  DeleteRegKey HKCU "${UNKEY}"
  DeleteRegKey HKLM "${UNKEY}"
  SetShellVarContext current
  RMDir /r "$APPDATA\MemoryKiller"
  Delete "$SMPROGRAMS\${APP}.lnk"
  Delete "$DESKTOP\${APP}.lnk"
  SetShellVarContext all
  RMDir /r "$APPDATA\MemoryKiller"
  Delete "$SMPROGRAMS\${APP}.lnk"
  Delete "$DESKTOP\${APP}.lnk"
  SetOutPath "$TEMP"
  ${GetFileName} "$INSTDIR" $0
  ${If} $0 == "${APP}"
    RMDir /r "$INSTDIR"
  ${Else}
  Delete "$INSTDIR\MemoryKiller-2.ico"
    Delete "$INSTDIR\MemoryKiller.exe"
    Delete "$INSTDIR\settings.ini"
    Delete "$INSTDIR\settings.ini.tmp"
    Delete "$INSTDIR\test-report.txt"
    Delete "$INSTDIR\Uninstall.exe"
    RMDir "$INSTDIR"
  ${EndIf}
!macroend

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

LangString ASK_REMOVE ${LANG_ENGLISH} "Memory Killer is already installed. Do you want to remove it completely, with all files, settings and registry entries? (Click 'No' to install an update over it)"
LangString ASK_REMOVE ${LANG_TURKISH} "Memory Killer bilgisayarınızda zaten yüklü. Tüm dosyaları, ayarları ve kayıtlarıyla birlikte tamamen kaldırmak ister misiniz? (Üzerine güncelleme kurmak için 'Hayır'a tıklayın)"

Function .onInit
  ${IfNot} ${RunningX64}
    MessageBox MB_ICONSTOP "64-bit Windows 10 or 11 is required."
    Abort
  ${EndIf}
  SetRegView 64

  ReadRegStr $R0 HKLM "${UNKEY}" "UninstallString"
  StrCpy $1 $R0 1
  ${If} $1 == '"'
    StrCpy $R0 $R0 -1 1
  ${EndIf}
  ${IfNot} ${FileExists} "$R0"
    StrCpy $R0 "$PROGRAMFILES64\${APP}\Uninstall.exe"
  ${EndIf}
  ${IfNot} ${FileExists} "$R0"
    Return
  ${EndIf}
  ${GetParent} "$R0" $INSTDIR

  MessageBox MB_YESNOCANCEL|MB_ICONQUESTION "$(ASK_REMOVE)" /SD IDNO IDYES remove IDNO update
  Abort
remove:
  ClearErrors
  ExecWait '"$R0" _?=$INSTDIR' $1
  ${IfNot} ${Errors}
  ${AndIf} $1 = 0
    !insertmacro PURGE
  ${EndIf}
  Quit
update:
FunctionEnd

Section
  !insertmacro CLOSEAPP
  SetShellVarContext all
  SetOutPath "$INSTDIR"
  File "MemoryKiller.exe"
  File /oname=MemoryKiller-2.ico "app.ico"
  WriteUninstaller "$INSTDIR\Uninstall.exe"
  CreateShortCut "$SMPROGRAMS\${APP}.lnk" "$INSTDIR\MemoryKiller.exe" "" "$INSTDIR\MemoryKiller-2.ico" 0
  CreateShortCut "$DESKTOP\${APP}.lnk" "$INSTDIR\MemoryKiller.exe" "" "$INSTDIR\MemoryKiller-2.ico" 0
  WriteRegStr HKLM "${UNKEY}" "DisplayName" "${APP}"
  WriteRegStr HKLM "${UNKEY}" "DisplayVersion" "${VER}"
  System::Call 'shell32::SHChangeNotify(i 0x08000000, i 0, p 0, p 0)'
  WriteRegStr HKLM "${UNKEY}" "DisplayIcon" "$INSTDIR\MemoryKiller.exe"
  WriteRegStr HKLM "${UNKEY}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
SectionEnd

Section "Uninstall"
  !insertmacro PURGE
SectionEnd
