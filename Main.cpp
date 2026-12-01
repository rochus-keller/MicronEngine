/*
* Copyright 2026 Rochus Keller <mailto:me@rochus-keller.ch>
*
* This file is part of the MicronEngine project.
*
* The following is the license that applies to this copy of the
* file. For a license to use the file under conditions
* other than those described here, please email to me@rochus-keller.ch.
*
* GNU General Public License Usage
* This file may be used under the terms of the GNU General Public
* License (GPL) versions 2.0 or 3.0 as published by the Free Software
* Foundation and appearing in the file LICENSE.GPL included in
* the packaging of this file. Please review the following information
* to ensure GNU General Public Licensing requirements will be met:
* http://www.fsf.org/licensing/licenses/info/GPLv2.html and
* http://www.gnu.org/copyleft/gpl.html.
*/

#include <QApplication>
#include <QCoreApplication>
#include <cstdio>
#include <csignal>

static volatile sig_atomic_t interrupted = 0;
static void interruptHandler(int) { interrupted = 1; }

int main(int argc, char** argv)
{
    QStringList arguments;
    for( int i = 1; i < argc; i++ )
        arguments.append(QString::fromLocal8Bit(argv[i]));
    bool gui = !arguments.contains("--noscreen");
#if defined(Q_OS_UNIX) && !defined(Q_OS_MAC)
    gui = gui && (!qgetenv("DISPLAY").isEmpty() || !qgetenv("WAYLAND_DISPLAY").isEmpty() ||
        !qgetenv("QT_QPA_PLATFORM").isEmpty());
#endif
    QCoreApplication* app = gui ? new QApplication(argc,argv) : new QCoreApplication(argc,argv);
    QCoreApplication::setApplicationName("MicronEngine");
    if( QApplication* widgets = qobject_cast<QApplication*>(app) )
        widgets->setQuitOnLastWindowClosed(false);
    signal(SIGINT,interruptHandler);
    int result = 0;

    delete app;
    return result;
}
