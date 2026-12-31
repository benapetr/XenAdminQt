TEMPLATE = app
CONFIG += testcase warn_on c++17
QT += testlib network xml

TARGET = xenlib-tests

SOURCES += \
    test_main.cpp \
    test_helpers.cpp \
    test_ovfdata.cpp

HEADERS += \
    test_helpers.h \
    test_ovfdata.h \
    test_drserver.h \
    test_transportserver.h

RESOURCES += \
    testdata.qrc

INCLUDEPATH += \
    ../../src \
    ../../src/xenlib

# Link with prebuilt xenlib (user-managed build output)
LIBS += -L../../release/xenlib -lxenlib

DISTFILES += \
    transport-testdata/server-cert.pem \
    transport-testdata/server-key.pem
