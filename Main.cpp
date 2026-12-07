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

#include "Main.h"
#include "Session.h"
#include <LeanDap/DapTransport.h>
#include <QApplication>
#include <QCoreApplication>
#include <csignal>

static volatile sig_atomic_t interrupted = 0;
static void interruptHandler(int) { interrupted = 1; }

void Console::finished(int code)
{
    if( !d_dap || d_quit )
        QCoreApplication::exit(interrupted ? 130 : code);
}

void Console::checkInterrupt()
{
    if( interrupted )
    {
        d_quit = true;
        runner.stop();
    }
}

int main(int argc, char** argv)
{
    QStringList arguments;
    for( int i = 1; i < argc; i++ )
        arguments.append(QString::fromLocal8Bit(argv[i]));

    if( arguments.contains("--help") || arguments.contains("-h") )
    {
        puts("MicronEngine RV32\n"
             "  meng [--disk file] [--ram MB] [--fb WxHx8|16|24|32]\n"
             "              [--noscreen] [--steps N] executable.elf\n"
             "  meng --dap  (also the default with no arguments)");
        return 0;
    }

    const bool dap = arguments.isEmpty() || arguments.removeAll("--dap") != 0;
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
    {
        Console console(dap);
        if( dap )
        {
            DapTransport transport;
            QObject::connect(&transport,SIGNAL(messageReceived(QJsonObject)),&console,SLOT(request(QJsonObject)));
            QObject::connect(&console.runner,SIGNAL(message(QJsonObject)),&transport,SLOT(sendMessage(QJsonObject)));
            result = app->exec();
        }else
        {
            QString error;
            quint64 limit = 0;
            const int index = arguments.indexOf("--steps");
            if( index >= 0 )
            {
                bool ok = false;
                if( index + 1 < arguments.size() )
                    limit = arguments[index + 1].toULongLong(&ok);
                if( !ok || !limit )
                    error = "--steps requires a positive instruction count";
                else
                {
                    arguments.removeAt(index);
                    arguments.removeAt(index);
                }
            }
            Meng::Options options;
            if( error.isEmpty() && options.parse(arguments,&error))
            {
                if( limit )
                {
                    Meng::Session session;
                    QObject::connect(session.board(),SIGNAL(output(QString)),&console,SLOT(output(QString)));
                    if( session.open(options,&error) )
                    {
                        for( quint64 i = 0; i < limit && !session.cpu()->halted() && !interrupted; i++ )
                            if( !session.cpu()->step(&error) )
                                break;
                        fprintf(stderr,"PC 0x%08x\n",session.cpu()->pc());
                    }
                }else if( console.runner.prepare(options,false,&error) )
                {
                    console.runner.run();
                    result = app->exec();
                }
            }
            if( !error.isEmpty() )
            {
                fprintf(stderr,"%s\n",qPrintable(error));
                result = 1;
            }
        }
    }
    delete app;
    return result;
}
