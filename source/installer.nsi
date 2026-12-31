Unicode true
SetCompressor zlib
!include "MUI2.nsh"
!include "x64.nsh"
!include "FileFunc.nsh"
!define APP "Memory Killer"
!define VER "1.0"
!define UNKEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\MemoryKiller"
Name "${APP}"
OutFile "MemoryKiller-Setup.exe"
InstallDir "$PROGRAMFILES64\${APP}"
RequestExecutionLevel admin
; Ask a running copy to close (it saves and undoes its cache limit), then force it
!macro CLOSEAPP
  FindWindow $0 "MemoryKiller"
  SendMessage $0 16 0 0 /TIMEOUT=3000 ; WM_CLOSE
  Sleep 500
  nsExec::Exec '"$SYSDIR\taskkill.exe" /F /IM MemoryKiller.exe'
  Pop $0
  Sleep 800
!macroend

; Removes everything the app or setup leaves behind. $INSTDIR is the installed folder.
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
  ; recursive delete only for our own folder, never for a folder the uninstaller was moved into
  ${GetFileName} "$INSTDIR" $0
  ${If} $0 == "${APP}"
    RMDir /r "$INSTDIR"
  ${Else}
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

  ; find an existing installation: registry first, then the default folder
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
    ; also covers what an older uninstaller did not remove, including itself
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
  WriteUninstaller "$INSTDIR\Uninstall.exe"
  CreateShortCut "$SMPROGRAMS\${APP}.lnk" "$INSTDIR\MemoryKiller.exe"
  CreateShortCut "$DESKTOP\${APP}.lnk" "$INSTDIR\MemoryKiller.exe"
  WriteRegStr HKLM "${UNKEY}" "DisplayName" "${APP}"
  WriteRegStr HKLM "${UNKEY}" "DisplayVersion" "${VER}"
  WriteRegStr HKLM "${UNKEY}" "DisplayIcon" "$INSTDIR\MemoryKiller.exe"
  WriteRegStr HKLM "${UNKEY}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
SectionEnd

Section "Uninstall"
  !insertmacro PURGE
SectionEnd
