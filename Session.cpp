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

#include "Session.h"
#include "Rv32Cpu.h"
using namespace Meng;
using namespace Dbg;

Session::Session(QObject* parent): QObject(parent), d_board(this), d_cpu(0),
    d_running(false), d_skipBreakpoint(false), d_stepMode(NoStep), d_stepOver(false),
    d_stepSource(false), d_returnAddress(0), d_stackPointer(0), d_stopReason(EntryStop)
{
    connect(&d_timer,SIGNAL(timeout()),this,SLOT(tick()));
}

Session::~Session()
{
    close();
}

void Session::close()
{
    d_timer.stop();
    d_running = false;
    d_stepMode = NoStep;
    delete d_cpu;
    d_cpu = 0;
    d_breakpoints.clear();
}

bool Session::open(const Options& options, QString* error)
{
    close();

    if( options.image.isEmpty() )
    {
        *error = "No boot image specified";
        return false;
    }

    if( !d_board.configure(options,error) ||
        !d_image.open(options.image,error) )
        return false;

    d_cpu = new Rv32Cpu;
    if( !d_cpu->open(&d_board,error) || !d_image.load(&d_board,error))
    {
        close();
        return false;
    }

    const quint32 stack = d_board.readValue(8,4) + 0x8000;
    if( stack >= d_board.screenBase() )
    {
        *error = "Initial stack overlaps the display";
        close();
        return false;
    }

    d_cpu->setRegister(2,ElfImage::word(stack));
    d_cpu->setPc(d_image.entry());
    d_stopReason = EntryStop;

    QString warning;
    if( !d_sources.read(d_image.section(".debug_line"),&warning) )
        d_board.outputText(warning + '\n');
    if( !d_unwinder.read(d_image.section(".debug_frame"),&warning) )
        d_board.outputText(warning + '\n');

    if( !d_debugInfo.read(d_image,&warning))
        d_board.outputText(warning + '\n');
    return true;
}

bool Session::resume(QString* error)
{
    if( !d_cpu || d_running || d_cpu->halted() || d_board.hasFault() )
    {
        *error = "Target is not resumable; reset it after a fatal stop";
        return false;
    }

    d_running = true;
    d_stepMode = NoStep;
    d_skipBreakpoint = true;
    d_timer.start(0);
    return true;
}

void Session::pause()
{
    if( !d_running )
        return;
    stop(PauseStop);
}

void Session::setBreakpoints(const QSet<quint32>& addresses)
{
    d_breakpoints = addresses;
    if( d_cpu )
        d_cpu->setBreakpoints(addresses);
}

bool Session::execute(bool cached)
{
    QString error;
    if( !(cached ? d_cpu->run(20000,&error) : d_cpu->step(&error)))
    {
        stop(d_cpu->stopCause() == Cpu::Halt ? HaltStop : ExceptionStop,error);
        return false;
    }

    if( d_cpu->stopCause() == Cpu::Breakpoint )
    {
        stop(BreakpointStop);
        return false;
    }

    if( d_cpu->stopCause() == Cpu::DebugBreak )
    {
        stop(TrapStop);
        return false;
    }

    if( d_cpu->halted() )
    {
        d_timer.stop();
        d_running = false;
        d_stepMode = NoStep;
        emit exited(0);
        return false;
    }
    return true;
}

void Session::stop(StopReason reason, const QString& text)
{
    d_timer.stop();

    if( d_cpu )
        d_cpu->unpatchBreakpoints();

    d_running = false;
    d_stepMode = NoStep;
    d_skipBreakpoint = false;
    d_stopReason = reason;

    static const char* names[] = {
        "entry",
        "step",
        "pause",
        "breakpoint",
        "exception",
        "exception",
        "breakpoint"
    };
    emit stopped(names[reason],text);
}

void Session::prepareCall()
{
    if( d_stepOver && d_cpu->callReturnAddress(&d_returnAddress) )
    {
        d_stackPointer = d_cpu->stackPointer();
        d_stepMode = OverCall;
    }
}

bool Session::step(QString* error, bool source, bool over)
{
    if( !d_cpu || d_running || d_cpu->halted() || d_board.hasFault() )
    {
        *error = "Target is not stopped at an executable instruction";
        return false;
    }

    d_stepStart = d_sources.at(d_cpu->pc());
    d_stepSource = source && d_stepStart.line > 0;
    d_stepOver = over;
    d_stepMode = d_stepSource ? SourceStep : NoStep;

    prepareCall();
    if( !execute() )
        return true;

    if( stepComplete() )
        stop(StepStop);
    else
    {
        d_running = true;
        d_skipBreakpoint = false;
        d_timer.start(0);
    }
    return true;
}

bool Session::stepComplete()
{
    if( d_stepMode == OutCall )
        return d_cpu->pc() == d_returnAddress && d_cpu->stackPointer() >= d_stackPointer;

    if( d_stepMode == OverCall )
    {
        if( d_cpu->pc() != d_returnAddress || d_cpu->stackPointer() < d_stackPointer )
            return false;
        d_stepMode = d_stepSource ? SourceStep : NoStep;
    }

    if( d_stepMode != SourceStep )
        return true;

    const SourceMap::Row row = d_sources.at(d_cpu->pc());
    return row.line > 0 && (row.line != d_stepStart.line || row.file != d_stepStart.file);
}

bool Session::stepOut(QString* error)
{
    if( !d_cpu || d_running || d_cpu->halted() || d_board.hasFault() )
    {
        *error = "Target is not stopped at an executable instruction";
        return false;
    }

    const QList<Unwinder::Frame> stack = frames();
    if( stack.size() < 2 || !stack.first().hasCfa || !stack.first().error.isEmpty() )
    {
        *error = stack.isEmpty() || stack.first().error.isEmpty() ?
            "No caller can be recovered from call frame information" : stack.first().error;
        return false;
    }

    d_returnAddress = stack[1].pc;
    d_stackPointer = stack.first().cfa;
    d_stepMode = OutCall;
    d_stepOver = d_stepSource = false;
    d_running = true;
    d_skipBreakpoint = true;
    d_timer.start(0);
    return true;
}

void Session::tick()
{
    QElapsedTimer slice;
    slice.start();

    for( int i = 0; i < 10000 && d_running && slice.elapsed() < 5; i++ )
    {
        if( !d_skipBreakpoint && d_breakpoints.contains(d_cpu->pc()) )
        {
            stop(BreakpointStop);
            return;
        }

        const bool stepBreakpoint = d_skipBreakpoint && d_breakpoints.contains(d_cpu->pc());
        d_skipBreakpoint = false;
        if( d_stepMode == SourceStep )
            prepareCall();
        if( !execute(d_stepMode == NoStep && !stepBreakpoint) )
            return;

        if( d_stepMode != NoStep && stepComplete() )
        {
            stop(StepStop);
            return;
        }
    }
}
