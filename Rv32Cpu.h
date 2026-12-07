#ifndef LM_RV32CPU_H
#define LM_RV32CPU_H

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

#include "Cpu.h"

namespace Meng
{
    class Rv32Cpu : public Cpu
    {
    public:
        Rv32Cpu();
        ~Rv32Cpu();

        bool open(WirthBoard* board, QString* error);
        void close();
        bool step(QString* error);
        bool run(int budget, QString* error);
        void setBreakpoints(const QSet<quint32>& addresses);
        void unpatchBreakpoints();
        quint32 pc() const;
        bool setPc(quint32 value);
        QList<Register> registers() const;
        bool setRegister(int index, const QByteArray& value);
        int instructionSize(quint32 address) const;
        bool callReturnAddress(quint32* address) const;
        quint32 stackPointer() const;
        int stackPointerRegister() const { return 2; }
        StopCause stopCause() const;
        bool halted() const;
    protected:
        bool result(QString* error);
        void prepare();
        bool patchBreakpoints(QString* error);

    private:
        struct State;
        State* d_state;
    };
}
#endif
