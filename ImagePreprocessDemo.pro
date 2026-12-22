TARGET = ImagePreprocessDemo
QT += widgets
include(common.pri)
SOURCES += mainwindow.cpp roiitem.cpp view.cpp controller.cpp execution.cpp
contains(CONFIG, tests) {
    QT += testlib
    CONFIG += console
    SOURCES += tests.cpp
    TARGET = DemoTests
} else {
    SOURCES += main.cpp
}
HEADERS += roiitem.h controller.h view.h mainwindow.h
RESOURCES += translations.qrc
TRANSLATIONS += zh_CN.ts en_US.ts
contains(CONFIG, explicit_load) {
    DEFINES += EXPLICIT_LOAD
} else:contains(CONFIG, implicit_load) {
    DEFINES += IMPLICIT_LOAD
    LIBS += -L"$$OUT_PWD" -L"$$OUT_PWD/release" -L"$$OUT_PWD/debug" -lImageOperators
    unix: QMAKE_RPATHDIR += $$OUT_PWD
} else {
    SOURCES += operators.cpp
}
win32:!contains(CONFIG, tests): RC_FILE = version.rc
FORMS += mainwindow.ui
HEADERS += taskwidgets.h
