#ifndef VEX_RUNNER_H
#define VEX_RUNNER_H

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

#include "WirthBoard.h"
#include <QThread>
#include <QTimer>
#include <QJsonObject>
#include <QMetaType>

namespace Dbg
{
    class DapServer;
}
namespace Meng
{
    class Worker;
    class FrameStore;
    class WirthScreen;

    class Runner : public QObject
    {
        Q_OBJECT
    public:
        explicit Runner(QObject* parent = 0);
        ~Runner();

        bool prepare(const QString& image, const QString& arguments, const QString& workingDir, bool debug, QString* error);
        bool prepare(const Options& options, bool debug, QString* error);
        bool isOpen() const { return d_active; }

    public slots:
        void run();
        void stop();
        void pause();
        void resume();
        void request(const QJsonObject& value);

    signals:
        void message(const QJsonObject& value);
        void output(const QString& text);
        void error(const QString& text);
        void opened();
        void stopped(const QString& reason, const QString& text);
        void finished(int code);
        void configureRequested(const Meng::Options& options, bool debug, bool provided);
        void runRequested();
        void stopRequested();
        void pauseRequested();
        void resumeRequested();
        void requestSent(const QJsonObject& value);
        void keySent(int value);
        void mouseSent(int x, int y, int buttons);

    private slots:
        void poll();
        void onOpened();
        void onFinished(int code);

    private:
        QThread d_thread;
        Worker* d_worker;
        FrameStore* d_frames;
        WirthScreen* d_screen;
        QTimer d_timer;
        bool d_active, d_stopping;
    };


    class Worker : public QObject
    {
        Q_OBJECT
    public:
        explicit Worker(FrameStore* frames): d_server(0), d_frames(frames),
            d_timer(0), d_debug(false), d_active(false), d_provided(false) {}

    public slots:
        void configure(const Meng::Options& options, bool debug, bool provided);
        void run();
        void request(const QJsonObject& value);
        void stop();
        void pause();
        void resume();
        void key(int value);
        void mouse(int x, int y, int buttons);

    signals:
        void message(const QJsonObject& value);
        void error(const QString& text);
        void opened();
        void stopped(const QString& reason, const QString& text);
        void finished(int code);

    private slots:
        void forward(const QJsonObject& value);
        void onOpened();
        void onStopped(const QString& reason, const QString& text);
        void onExited(int code);
        void output(const QString& text);
        void publish() { publish(false); }

    protected:
        void publish(bool force);

    private:
        Dbg::DapServer* d_server;
        FrameStore* d_frames;
        QTimer* d_timer;
        Options d_options;
        QString d_output;
        bool d_debug, d_active, d_provided;
    };
}

Q_DECLARE_METATYPE(Meng::Options)

#endif
