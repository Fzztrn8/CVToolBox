TEMPLATE = lib
TARGET = ImageOperators
include(common.pri)
DEFINES += BUILD_DLL
SOURCES += operators.cpp
win32: CONFIG += skip_target_version_ext
win32: RC_FILE = library.rc
