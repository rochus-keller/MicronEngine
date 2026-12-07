QT += core gui widgets
TEMPLATE = app
TARGET = meng
CONFIG += console
CONFIG -= app_bundle

SOURCES += Main.cpp \
        ../LeanDap/DapTransport.cpp \
        ../LeanDap/DapDebuggerBase.cpp

HEADERS += Main.h \
        ../LeanDap/DapTransport.h \
        ../LeanDap/DapDebuggerBase.h

include(Engine.pri)
