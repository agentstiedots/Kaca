Unicode true
!include "MUI2.nsh"
!include "x64.nsh"
!define VERSION "1.3.0"
!define UNINSTALL_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\Kaca"
Name "Kaca"
OutFile "..\dist\Kaca-${VERSION}-Windows-x64-Setup.exe"
RequestExecutionLevel user
InstallDir "$LOCALAPPDATA\Programs\Kaca"
SetCompressor /SOLID lzma
!define MUI_ICON "..\assets\Kaca.ico"
!define MUI_UNICON "..\assets\Kaca.ico"
!define MUI_ABORTWARNING
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_INSTFILES
!define MUI_FINISHPAGE_RUN "$INSTDIR\Kaca.exe"
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "SimpChinese"
!insertmacro MUI_LANGUAGE "English"

Function .onInit
  ${IfNot} ${RunningX64}
    MessageBox MB_OK "Kaca 需要 64 位 Windows。"
    Abort
  ${EndIf}
FunctionEnd

Section "Kaca"
  SetOutPath "$INSTDIR"
  File /oname=Kaca.exe "..\dist\Kaca-${VERSION}-Windows-x64.exe"
  File /oname=LICENSE.txt "..\LICENSE"
  WriteUninstaller "$INSTDIR\Uninstall.exe"
  CreateShortcut "$SMPROGRAMS\Kaca.lnk" "$INSTDIR\Kaca.exe"
  WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayName" "Kaca"
  WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayVersion" "${VERSION}"
  WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayIcon" "$INSTDIR\Kaca.exe"
  WriteRegStr HKCU "${UNINSTALL_KEY}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
  WriteRegDWORD HKCU "${UNINSTALL_KEY}" "NoModify" 1
  WriteRegDWORD HKCU "${UNINSTALL_KEY}" "NoRepair" 1
SectionEnd

Section "Uninstall"
  ClearErrors
  Delete "$INSTDIR\Kaca.exe"
  IfErrors 0 +3
  MessageBox MB_OK "请先退出 Kaca 再卸载。"
  Abort
  Delete "$SMPROGRAMS\Kaca.lnk"
  Delete "$INSTDIR\LICENSE.txt"
  Delete "$INSTDIR\Uninstall.exe"
  DeleteRegKey HKCU "${UNINSTALL_KEY}"
  RMDir "$INSTDIR"
SectionEnd
