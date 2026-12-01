#ifndef LM_CPU_H
#define LM_CPU_H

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

#include <QByteArray>
#include <QList>
#include <QSet>
#include <QString>

namespace Lema
{
    struct Register
    {
        QString name;
        int bits;
        int dwarfNumber;
        QByteArray value;
        Register(): bits(0), dwarfNumber(-1) {}
    };

    class WirthBoard;

    class Cpu
    {
    public:
        enum StopCause { NotStopped, Exit, Halt, Trap, DebugBreak, Breakpoint };
        virtual ~Cpu() {}
        virtual bool open(WirthBoard* board, QString* error) = 0;
        virtual void close() = 0;
        virtual bool step(QString* error) = 0;
        virtual bool run(int budget, QString* error) = 0;
        virtual void setBreakpoints(const QSet<quint32>& addresses) = 0;
        virtual void unpatchBreakpoints() = 0;
        virtual quint32 pc() const = 0;
        virtual bool setPc(quint32 value) = 0;
        virtual QList<Register> registers() const = 0;
        virtual bool setRegister(int index, const QByteArray& value) = 0;
        virtual int instructionSize(quint32 address) const = 0;
        virtual bool callReturnAddress(quint32* address) const = 0;
        virtual quint32 stackPointer() const = 0;
        virtual int stackPointerRegister() const = 0;
        virtual StopCause stopCause() const = 0;
        virtual bool halted() const = 0;
    };
}
#endif
