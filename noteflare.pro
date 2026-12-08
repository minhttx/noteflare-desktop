QT += core gui qml quick quickcontrols2 network concurrent

CONFIG += c++17
TEMPLATE = app
TARGET = noteflare

# Argon2id comes from the reference library; AES-256-GCM from OpenSSL.
LIBS += -largon2 -lcrypto

QMAKE_CXXFLAGS += -Wall -Wextra

SOURCES += \
    src/api.cpp \
    src/attachmentprovider.cpp \
    src/backend.cpp \
    src/crypto.cpp \
    src/main.cpp \
    src/markdown.cpp \
    src/merge.cpp \
    src/theme.cpp \
    src/translator.cpp

HEADERS += \
    src/api.h \
    src/attachmentprovider.h \
    src/backend.h \
    src/crypto.h \
    src/markdown.h \
    src/merge.h \
    src/theme.h \
    src/translator.h

RESOURCES += src/resources.qrc
