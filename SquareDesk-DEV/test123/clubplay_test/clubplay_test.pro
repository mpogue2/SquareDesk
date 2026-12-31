# Standalone unit tests for SongSettings::playCountsForCurrentClub() (#1831).
#   Not part of the SquareDesk build.

QT       += core sql
QT       -= gui
CONFIG   += console c++17
CONFIG   -= app_bundle
TARGET    = clubplay_test

INCLUDEPATH += ..
SOURCES += main.cpp ../songsettings.cpp ../clubinfo.cpp
HEADERS += ../songsettings.h ../clubinfo.h ../sessioninfo.h ../songsetting_attributes.h ../default_colors.h
