#ifndef LM_SESSION_H
#define LM_SESSION_H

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
#include "ElfImage.h"
#include "SourceMap.h"
#include "Cpu.h"
#include "Unwinder.h"
#include "DebugInfo.h"
#include <QTimer>
#include <QSet>

namespace Meng
{
    class Session : public QObject
    {
        Q_OBJECT
    public:
        enum StopReason { EntryStop, StepStop, PauseStop, BreakpointStop, ExceptionStop, HaltStop, TrapStop };

        explicit Session(QObject* parent = 0);
        ~Session();

        bool open(const Options& options, QString* error);
        void close();
        bool resume(QString* error);
        bool step(QString* error, bool source = false, bool over = false);
        bool stepOut(QString* error);
        QList<Dbg::Unwinder::Frame> frames() const { return d_unwinder.frames(d_cpu,&d_board); }
        void pause();
        void setBreakpoints(const QSet<quint32>& addresses);
        bool isOpen() const { return d_cpu != 0; }
        bool running() const { return d_running; }
        StopReason stopReason() const { return d_stopReason; }
        Cpu* cpu() const { return d_cpu; }
        WirthBoard* board() { return &d_board; }
        const WirthBoard* board() const { return &d_board; }
        const ElfImage& image() const { return d_image; }
        const Dbg::SourceMap& sources() const { return d_sources; }
        const Dbg::DebugInfo& debugInfo() const { return d_debugInfo; }

    signals:
        void stopped(const QString& reason, const QString& text);
        void exited(int code);
    private slots:
        void tick();

    protected:
        bool execute(bool cached = false);
        void stop(StopReason reason, const QString& text = QString());
        bool stepComplete();
        void prepareCall();

    private:
        WirthBoard d_board;
        ElfImage d_image;
        Dbg::SourceMap d_sources;
        Dbg::Unwinder d_unwinder;
        Dbg::DebugInfo d_debugInfo;
        Cpu* d_cpu;
        QTimer d_timer;
        QSet<quint32> d_breakpoints;
        bool d_running, d_skipBreakpoint;
        enum StepMode { NoStep, SourceStep, OverCall, OutCall };
        StepMode d_stepMode;
        bool d_stepOver, d_stepSource;
        Dbg::SourceMap::Row d_stepStart;
        quint32 d_returnAddress, d_stackPointer;
        StopReason d_stopReason;
    };
}
#endif
