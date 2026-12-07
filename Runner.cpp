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

#include "Runner.h"
#include "DapServer.h"
#include "WirthScreen.h"
#include <QApplication>
#include <QDir>
#include <QImage>
#include <QMutex>
#include <QMutexLocker>

namespace Meng
{
class FrameStore
{
public:
    QMutex mutex;
    QImage image;
    QString output;
    bool dirty;

    FrameStore(): dirty(false) {}

    void clear()
    {
        QMutexLocker lock(&mutex);
        image = QImage();
        output.clear();
        dirty = false;
    }
};
}
using namespace Meng;


void Worker::configure(const Meng::Options& options, bool debug, bool provided)
{
    delete d_server;
    d_options = options;
    d_debug = debug;
    d_provided = provided;
    d_active = false;
    d_output.clear();
    d_server = new Dbg::DapServer(this);
    if( provided )
        d_server->setLaunchOptions(options);

    connect(d_server,SIGNAL(message(QJsonObject)),this,SLOT(forward(QJsonObject)));
    connect(d_server,SIGNAL(targetOpened()),this,SLOT(onOpened()));
    connect(d_server,SIGNAL(targetClosed()),this,SLOT(stop()));
    connect(d_server->session(),SIGNAL(stopped(QString,QString)),this,SLOT(onStopped(QString,QString)));
    connect(d_server->session(),SIGNAL(exited(int)),this,SLOT(onExited(int)));
    connect(d_server->session()->board(),SIGNAL(output(QString)),this,SLOT(output(QString)));

    if( !d_timer )
    {
        d_timer = new QTimer(this);
        connect(d_timer,SIGNAL(timeout()),this,SLOT(publish()));
    }
    d_timer->stop();
}

void Worker::run()
{
    if( !d_server )
        return;
    QString text;
    if( !d_server->open(d_options,&text) || !d_server->session()->resume(&text))
    {
        emit error(text);
        d_active = true;
        onExited(1);
    }
}

void Worker::request(const QJsonObject& value)
{
    if( d_server && d_debug )
        d_server->request(value);
}

void Worker::stop()
{
    if( d_active )
        onExited(0);
    else
        emit finished(0);

    if( d_server )
        d_server->session()->close();
}

void Worker::pause()
{
    if( d_active )
        d_server->session()->pause();
}

void Worker::resume()
{
    if( !d_active )
        return;

    QString text;
    if( !d_server->session()->resume(&text) )
        emit error(text);
}

void Worker::key(int value)
{
    if( d_active )
        d_server->session()->board()->keyByte(quint8(value));
}

void Worker::mouse(int x, int y, int buttons)
{
    if( d_active )
        d_server->session()->board()->mouse(x,y,buttons);
}

void Worker::forward(const QJsonObject& value)
{
    if( d_debug && (!d_provided || value.value("event").toString() != "output") )
        emit message(value);
}

void Worker::onOpened()
{
    d_active = true;
    d_options = d_server->session()->board()->options();
    d_timer->start(16);
    publish(true);
    emit opened();
}

void Worker::onStopped(const QString& reason, const QString& text)
{
    publish(true);
    emit stopped(reason,text);
    if( !d_debug && (d_server->session()->stopReason() == Session::HaltStop ||
                     d_server->session()->stopReason() == Session::ExceptionStop))
    {
        if( !text.isEmpty() )
            emit error(text);
        onExited(1);
    }
}

void Worker::onExited(int code)
{
    if( !d_active )
        return;

    publish(true);
    d_active = false;
    d_timer->stop();
    if( !d_debug )
        d_server->session()->close();

    emit finished(code);
}

void Worker::output(const QString& text)
{
    if( d_output.size() < 65536 )
        d_output += text.left(65536 - d_output.size());
}

void Worker::publish(bool force)
{
    if( !d_server )
        return;
    WirthBoard* board = d_server->session()->board();

    QImage image;
    if( !d_options.noScreen && board->memory() && (force || board->takeDirty()))
    {
        image = QImage(board->width(),board->height(),QImage::Format_RGB32);
        if( image.isNull() )
        {
            emit error("Cannot allocate VM display snapshot");
            return;
        }

        const int bpp = board->bytesPerPixel();
        for( int y = 0; y < image.height(); y++ )
        {
            const int row = board->bottomUp() ? image.height() - 1 - y : y;
            const unsigned char* source = board->memory() + board->screenBase() + row * board->pitch();
            QRgb* target = reinterpret_cast<QRgb*>(image.scanLine(y));
            for( int x = 0; x < image.width(); x++ )
            {
                quint32 rgb = 0;
                if( bpp == 0 )
                    rgb = (source[x / 8] >> (x & 7)) & 1 ? 0xffffff : 0;
                else if( bpp == 1 )
                    rgb = board->palette(source[x]);
                else if( bpp == 2 )
                {
                    const quint16 color = source[x * 2] | (quint16(source[x * 2 + 1]) << 8);
                    const int r = color >> 11, g = (color >> 5) & 63, b = color & 31;
                    rgb = ((r << 3 | r >> 2) << 16) | ((g << 2 | g >> 4) << 8) | (b << 3 | b >> 2);
                }else
                {
                    const unsigned char* p = source + x * bpp;
                    rgb = quint32(p[0]) | (quint32(p[1]) << 8) | (quint32(p[2]) << 16);
                }
                target[x] = 0xff000000u | rgb;
            }
        }
    }

    QMutexLocker lock(&d_frames->mutex);
    if( !image.isNull() )
    {
        d_frames->image = image;
        d_frames->dirty = true;
    }

    if( d_frames->output.size() < 65536 )
        d_frames->output += d_output.left(65536 - d_frames->output.size());
    d_output.clear();
}

Runner::Runner(QObject* parent): QObject(parent), d_worker(0), d_frames(new FrameStore),
    d_screen(0), d_active(false), d_stopping(false)
{
    qRegisterMetaType<Meng::Options>("Lema::Options");
    qRegisterMetaType<QJsonObject>("QJsonObject");

    d_worker = new Worker(d_frames);
    d_worker->moveToThread(&d_thread);

    connect(&d_thread,SIGNAL(finished()),d_worker,SLOT(deleteLater()));
    connect(this,SIGNAL(configureRequested(Lema::Options,bool,bool)),d_worker,SLOT(configure(Lema::Options,bool,bool)));
    connect(this,SIGNAL(runRequested()),d_worker,SLOT(run()));
    connect(this,SIGNAL(stopRequested()),d_worker,SLOT(stop()));
    connect(this,SIGNAL(pauseRequested()),d_worker,SLOT(pause()));
    connect(this,SIGNAL(resumeRequested()),d_worker,SLOT(resume()));
    connect(this,SIGNAL(requestSent(QJsonObject)),d_worker,SLOT(request(QJsonObject)));
    connect(this,SIGNAL(keySent(int)),d_worker,SLOT(key(int)));
    connect(this,SIGNAL(mouseSent(int,int,int)),d_worker,SLOT(mouse(int,int,int)));
    connect(d_worker,SIGNAL(message(QJsonObject)),this,SIGNAL(message(QJsonObject)));
    connect(d_worker,SIGNAL(error(QString)),this,SIGNAL(error(QString)));
    connect(d_worker,SIGNAL(stopped(QString,QString)),this,SIGNAL(stopped(QString,QString)));
    connect(d_worker,SIGNAL(opened()),this,SLOT(onOpened()));
    connect(d_worker,SIGNAL(finished(int)),this,SLOT(onFinished(int)));
    connect(&d_timer,SIGNAL(timeout()),this,SLOT(poll()));

    d_timer.start(16);
    d_thread.start();
    emit configureRequested(Options(),true,false);
}

Runner::~Runner()
{
    d_thread.quit();
    d_thread.wait();
    delete d_screen;
    delete d_frames;
}

bool Runner::prepare(const QString& image, const QString& arguments, const QString& workingDir, bool debug, QString* error)
{
    Options options;
    options.image = image;
    if( !options.parse(arguments,error) )
        return false;

    if( !options.disk.isEmpty() )
        options.disk = QDir(workingDir).absoluteFilePath(options.disk);
    return prepare(options,debug,error);
}

bool Runner::prepare(const Options& options, bool debug, QString* error)
{
    if( d_active )
    {
        *error = "A VM session is already active";
        return false;
    }

    if( options.image.isEmpty() )
    {
        *error = "No ELF executable specified";
        return false;
    }

    d_frames->clear();
    delete d_screen;
    d_screen = 0;
    d_active = true;
    d_stopping = false;
    emit configureRequested(options,debug,true);
    return true;
}

void Runner::run() {
    emit runRequested();
}

void Runner::stop()
{
    d_stopping = true;
    emit stopRequested();
}
void Runner::pause() {
    emit pauseRequested();
}

void Runner::resume() {
    emit resumeRequested();
}

void Runner::request(const QJsonObject& value) {
    emit requestSent(value);
}

void Runner::onOpened()
{
    d_active = true;
    d_stopping = false;
    emit opened();
}
void Runner::onFinished(int code)
{
    poll();
    d_active = false;
    d_stopping = true;
    delete d_screen;
    d_screen = 0;
    emit finished(code);
}

void Runner::poll()
{
    QImage image;
    QString text;

    {
        QMutexLocker lock(&d_frames->mutex);
        if( d_frames->dirty )
        {
            image = d_frames->image;
            d_frames->dirty = false;
        }
        text = d_frames->output;
        d_frames->output.clear();
        // free
    }

    if( !text.isEmpty() )
        emit output(text);

    if( image.isNull() || d_stopping )
        return;

    if( !d_screen )
    {
        if( !qobject_cast<QApplication*>(QCoreApplication::instance()))
        {
            emit error("VM display requires QApplication; use --noscreen");
            stop();
            return;
        }

        d_screen = new WirthScreen;

        connect(d_screen,SIGNAL(closed()),this,SLOT(stop()));
        connect(d_screen,SIGNAL(keyByte(int)),this,SIGNAL(keySent(int)));
        connect(d_screen,SIGNAL(mouseChanged(int,int,int)),this,SIGNAL(mouseSent(int,int,int)));

        d_screen->show();
    }
    d_screen->setFrame(image);
}
