TARGET = PluginCheck
include(common.pri)
HEADERS += controller.h
SOURCES += controller.cpp execution.cpp plugincheck.cpp
contains(CONFIG, explicit_load) {
 DEFINES += EXPLICIT_LOAD
} else {
 DEFINES += IMPLICIT_LOAD
 LIBS += -L"$$OUT_PWD" -L"$$OUT_PWD/release" -L"$$OUT_PWD/debug" -lImageOperators
 unix: QMAKE_RPATHDIR += $$OUT_PWD
}
CONFIG += console
