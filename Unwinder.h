#ifndef LM_UNWINDER_H
#define LM_UNWINDER_H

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

#include <QMap>
#include <QList>
#include <QString>
#include <QByteArray>

namespace Meng
{
    class Cpu;
    class WirthBoard;
}

namespace Dbg
{
    class Unwinder
    {
    public:
        struct Frame
        {
            quint32 pc, location, cfa;
            bool hasCfa;
            QMap<int,quint64> registers;
            QString error;
            Frame(): pc(0), location(0), cfa(0), hasCfa(false) {}
        };

        bool read(const QByteArray& data, QString* error);
        QList<Frame> frames(const Meng::Cpu* cpu, const Meng::WirthBoard* board, int limit = 128) const;

    protected:
        struct Rule
        {
            enum Kind { Undefined, Same, Offset, Register, ValueOffset };
            Kind kind;
            qint64 value;
            Rule(Kind k = Undefined, qint64 v = 0): kind(k), value(v) {}
        };
        struct State
        {
            int cfaReg;
            qint64 cfaOffset;
            QMap<int,Rule> rules;
            State(): cfaReg(-1), cfaOffset(0) {}
        };
        struct Row
        {
            quint32 address;
            State state;
        };
        struct Cie
        {
            quint64 codeAlign;
            qint64 dataAlign;
            int returnReg;
            bool augmentation;
            State initial;
            Cie(): codeAlign(0), dataAlign(0), returnReg(-1), augmentation(false) {}
        };
        struct Fde
        {
            quint32 begin, end;
            Cie cie;
            QList<Row> rows;
        };

        bool instructions(const QByteArray& data, int start, int end, quint32 address,
                          const Cie& cie, const State& initial, QList<Row>* rows) const;
        const Fde* find(quint32 pc) const;

    private:
        QList<Fde> d_fdes;
    };
}
#endif
