CONFIG += c++14
VERSION = 0.3.0.0
QMAKE_TARGET_COMPANY = CVToolBox
QMAKE_TARGET_PRODUCT = ImagePreprocessDemo
QMAKE_TARGET_DESCRIPTION = $$TARGET
QMAKE_TARGET_COPYRIGHT = Copyright 2026 CVToolBox contributors
msvc: QMAKE_CXXFLAGS += /utf-8
win32 {
    isEmpty(OPENCV_DIR): OPENCV_DIR = $$(OPENCV_DIR)
    isEmpty(OPENCV_LIB): OPENCV_LIB = $$(OPENCV_LIB)
    isEmpty(OPENCV_LIB): error(Set OPENCV_LIB to the full opencv_world .lib path)
    INCLUDEPATH += "$$OPENCV_DIR/include"
    LIBS += "$$OPENCV_LIB"
} else {
    isEmpty(SDK) {
        CONFIG += link_pkgconfig
        PKGCONFIG += opencv4
    } else {
        INCLUDEPATH += $$SDK/include/opencv4 $$SDK/include
        LIBS += -L$$SDK/lib/x86_64-linux-gnu -lopencv_imgcodecs -lopencv_imgproc -lopencv_core
    }
}
HEADERS += core.h
SOURCES += core.cpp roispec.cpp configstore.cpp
