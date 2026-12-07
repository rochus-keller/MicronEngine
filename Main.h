#ifndef LM_MAIN_H
#define LM_MAIN_H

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

#include <QObject>
#include "Runner.h"
#include <cstdio>

class Console : public QObject
{
    Q_OBJECT
public:
    Meng::Runner runner;
    QTimer interruptTimer;
    bool d_dap, d_quit;

    explicit Console(bool dap): runner(this), d_dap(dap), d_quit(false)
    {
        if( !dap )
            connect(&runner,SIGNAL(output(QString)),this,SLOT(output(QString)));
        connect(&runner,SIGNAL(error(QString)),this,SLOT(error(QString)));
        connect(&runner,SIGNAL(finished(int)),this,SLOT(finished(int)));
        connect(&interruptTimer,SIGNAL(timeout()),this,SLOT(checkInterrupt()));
        interruptTimer.start(20);
    }

public slots:
    void output(const QString& text)
    {
        const QByteArray bytes = text.toUtf8();
        fwrite(bytes.constData(),1,bytes.size(),stdout);
        fflush(stdout);
    }

    void error(const QString& text)
    {
        fprintf(stderr,"%s\n",qPrintable(text));
    }

    void finished(int code);

    void request(const QJsonObject& value)
    {
        const QString command = value.value("command").toString();
        if( command == "disconnect" || command == "terminate" )
            d_quit = true;
        runner.request(value);
    }

    void checkInterrupt();
};

#endif
