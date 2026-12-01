QT += core gui widgets
TEMPLATE = app
TARGET = leanmachine
CONFIG += console
CONFIG -= app_bundle

SOURCES += Main.cpp

include(Engine.pri)
