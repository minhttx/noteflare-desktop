QT += core gui network concurrent testlib
CONFIG += c++17 console
CONFIG -= app_bundle
TEMPLATE = app
TARGET = noteflare_tests

LIBS += -largon2 -lcrypto

INCLUDEPATH += ../src

SOURCES += \
    tests.cpp \
    ../src/api.cpp \
    ../src/backend.cpp \
    ../src/crypto.cpp \
    ../src/markdown.cpp \
    ../src/merge.cpp

HEADERS += \
    ../src/api.h \
    ../src/backend.h \
    ../src/crypto.h \
    ../src/markdown.h \
    ../src/merge.h
