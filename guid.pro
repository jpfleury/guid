HEADERS = Guid.h qrcodegen/qrcodegen.hpp
SOURCES = Guid.cpp qrcodegen/qrcodegen.cpp
RESOURCES = guid.qrc
QT += dbus gui widgets
unix:!macx:QT += x11extras
TARGET = guid

win32:APP_VERSION = $$system(git describe --tags --always --dirty 2>nul)
else:APP_VERSION = $$system(git describe --tags --always --dirty 2>/dev/null)
DEFINES += APP_VERSION=\\\"$$APP_VERSION\\\"

unix:!macx:LIBS += -lX11
unix:!macx:DEFINES += WS_X11

win32:CONFIG += console
win64:CONFIG += console

# Icon and file properties of the Windows executable
win32 {
	VERSION = $$replace(APP_VERSION, "^v?([0-9]+\\.[0-9]+\\.[0-9]+).*", "\\1")
	!contains(VERSION, "[0-9]+\\.[0-9]+\\.[0-9]+"):VERSION = 0.0.0
	RC_ICONS = assets/guid-logo.ico
	QMAKE_TARGET_PRODUCT = guid
	QMAKE_TARGET_DESCRIPTION = "guid (cross-platform GUI dialogs)"
	QMAKE_TARGET_COPYRIGHT = "Copyright details at https://github.com/jpfleury/guid"
}

target.path += /usr/bin
INSTALLS += target