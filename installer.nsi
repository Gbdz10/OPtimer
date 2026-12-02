!define APP_VERSION "3.0"
Name "OPtimer ${APP_VERSION}"
OutFile "OPtimer_${APP_VERSION}-Setup.exe"
InstallDir "$PROGRAMFILES64\OPtimer"
RequestExecutionLevel admin

Page directory
Page instfiles
UninstPage uninstConfirm
UninstPage instfiles

Section "Install"
    SetOutPath "$INSTDIR"
    File "build-win\OPtimer.exe"

    SetOutPath "$INSTDIR\assets"
    File /r "build-win\assets\*.*"
    SetOutPath "$INSTDIR"

    CreateDirectory "$SMPROGRAMS\OPtimer"
    CreateShortcut "$SMPROGRAMS\OPtimer\OPtimer.lnk" "$INSTDIR\OPtimer.exe"
    CreateShortcut "$DESKTOP\OPtimer.lnk" "$INSTDIR\OPtimer.exe"

    WriteUninstaller "$INSTDIR\Uninstall.exe"
    WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\OPtimer" "DisplayName" "OPtimer ${APP_VERSION}"
    WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\OPtimer" "DisplayVersion" "${APP_VERSION}"
SectionEnd

Section "Uninstall"
    Delete "$INSTDIR\OPtimer.exe"
    RMDir /r "$INSTDIR\assets"
    Delete "$INSTDIR\Uninstall.exe"
    RMDir "$INSTDIR"
    Delete "$SMPROGRAMS\OPtimer\OPtimer.lnk"
    RMDir "$SMPROGRAMS\OPtimer"
    Delete "$DESKTOP\OPtimer.lnk"
    RMDir /r "$APPDATA\OPtimer"
    DeleteRegKey HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\OPtimer"
SectionEnd