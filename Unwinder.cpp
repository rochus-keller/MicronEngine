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

#include "Unwinder.h"
#include "DwarfReader.h"
#include "Cpu.h"
#include "WirthBoard.h"
#include <QSet>
#include <climits>
using namespace Dbg;
using namespace Meng;

static qint64 cfiOffset(DwarfReader& r, qint64 factor, bool isSigned)
{
    const qint64 value = isSigned ? r.sleb() : qint64(r.uleb());
    if( value < INT_MIN || value > INT_MAX || (!isSigned && value < 0) )
    {
        r.ok = false;
        return 0;
    }
    return value * factor;
}

bool Unwinder::instructions(const QByteArray& data, int start, int end, quint32 address,
                           const Cie& cie, const State& initial, QList<Row>* rows) const
{
    DwarfReader r(data);
    r.pos = start;
    r.end = end;
    State state = initial;
    QList<State> saved;
    Row first;
    first.address = address;
    first.state = state;
    rows->append(first);

    while( r.ok && r.pos < end )
    {
        const quint8 op = r.byte();
        quint64 advance = 0;
        if( (op & 0xc0) == 0x40 )
            advance = op & 0x3f;
        else if( (op & 0xc0) == 0x80 )
            state.rules.insert(op & 0x3f,Rule(Rule::Offset,cfiOffset(r,cie.dataAlign,false)));
        else if( (op & 0xc0) == 0xc0 )
            state.rules.insert(op & 0x3f,initial.rules.value(op & 0x3f));
        else
        {
            int reg;
            qint64 offset;
            switch( op )
            {
            case 0:
                break;
            case 1:
            {
                const quint64 next = r.number(4);
                if( next < address )
                    r.ok = false;
                address = quint32(next);
                break;
            }
            case 2:
                advance = r.number(1);
                break;
            case 3:
                advance = r.number(2);
                break;
            case 4:
                advance = r.number(4);
                break;
            case 5:
            case 0x11:
            case 0x14:
            case 0x15:
                reg = int(r.uleb());
                offset = cfiOffset(r,cie.dataAlign,op == 0x11 || op == 0x15);
                state.rules.insert(reg,Rule(op == 0x14 || op == 0x15 ?
                    Rule::ValueOffset : Rule::Offset,offset));
                break;
            case 6:
                reg = int(r.uleb());
                state.rules.insert(reg,initial.rules.value(reg));
                break;
            case 7:
            case 8:
                reg = int(r.uleb());
                state.rules.insert(reg,Rule(op == 7 ? Rule::Undefined : Rule::Same));
                break;
            case 9:
                reg = int(r.uleb());
                state.rules.insert(reg,Rule(Rule::Register,r.uleb()));
                break;
            case 0x0a:
                if( saved.size() >= 256 )
                    r.ok = false;
                else
                    saved.append(state);
                break;
            case 0x0b:
                if( saved.isEmpty() )
                    r.ok = false;
                else
                    state = saved.takeLast();
                break;
            case 0x0c:
            case 0x12:
                state.cfaReg = int(r.uleb());
                state.cfaOffset = cfiOffset(r,op == 0x12 ? cie.dataAlign : 1,op == 0x12);
                break;
            case 0x0d:
                state.cfaReg = int(r.uleb());
                break;
            case 0x0e:
                state.cfaOffset = cfiOffset(r,1,false);
                break;
            case 0x13:
                state.cfaOffset = cfiOffset(r,cie.dataAlign,true);
                break;
            case 0x2e:
                r.uleb();
                break;
            default:
                r.ok = false;
                break;
            }
        }

        if( advance > 0 )
        {
            if( cie.codeAlign == 0 || advance > (0xffffffffu - address) / cie.codeAlign )
                r.ok = false;
            else
                address += quint32(advance * cie.codeAlign);
        }

        if( rows->size() >= 1000000 )
            r.ok = false;
        if( !r.ok )
            break;
        if( rows->last().address == address )
            rows->last().state = state;
        else
        {
            Row row;
            row.address = address;
            row.state = state;
            rows->append(row);
        }
    }
    return r.ok;
}

bool Unwinder::read(const QByteArray& data, QString* error)
{
    d_fdes.clear();
    QMap<quint32,Cie> cies;
    DwarfReader r(data);
    while( r.ok && r.pos < r.end )
    {
        const int start = r.pos;
        const quint64 length = r.number(4);
        if( length == 0 )
            continue;

        if( length == 0xffffffffu || length < 4 || length > quint64(data.size() - r.pos) )
        {
            r.ok = false;
            break;
        }

        const int end = r.pos + int(length);
        r.end = end;
        const quint32 id = quint32(r.number(4));
        if( id == 0xffffffffu )
        {
            Cie cie;
            const int version = r.byte();
            const QString augmentation = r.string();
            if( version == 4 && (r.byte() != 4 || r.byte() != 0) )
                r.ok = false;
            if( version != 1 && version != 3 && version != 4 )
                r.ok = false;

            cie.codeAlign = r.uleb();
            cie.dataAlign = r.sleb();
            cie.returnReg = version == 1 ? r.byte() : int(r.uleb());

            if( cie.codeAlign == 0 || cie.codeAlign > 0xffffffffu || cie.returnReg < 0 ||
                cie.returnReg > 4096 || cie.dataAlign < -0x100000 || cie.dataAlign > 0x100000 )
                r.ok = false;

            if( !augmentation.isEmpty() )
            {
                if( augmentation != "z" )
                    r.ok = false;
                cie.augmentation = true;
                const quint64 size = r.uleb();
                r.skip(size);
            }

            QList<Row> rows;
            if( r.ok && instructions(data,r.pos,end,0,cie,State(),&rows) )
            {
                cie.initial = rows.last().state;
                cies.insert(start,cie);
            }else
                r.ok = false;
        }else
        {
            Fde fde;
            fde.begin = quint32(r.number(4));
            const quint64 size = r.number(4);
            if( !cies.contains(id) || size > 0xffffffffu - fde.begin )
                r.ok = false;
            fde.end = fde.begin + quint32(size);
            fde.cie = cies.value(id);
            if( fde.cie.augmentation )
            {
                const quint64 count = r.uleb();
                r.skip(count);
            }
            if( r.ok && instructions(data,r.pos,end,fde.begin,fde.cie,fde.cie.initial,&fde.rows) )
                d_fdes.append(fde);
            else
                r.ok = false;
        }
        r.pos = end;
        r.end = data.size();
    }

    if( !r.ok )
    {
        d_fdes.clear();
        *error = QString("Unsupported or malformed .debug_frame at offset %1").arg(r.pos);
    }

    return r.ok;
}

const Unwinder::Fde* Unwinder::find(quint32 pc) const
{
    for( int i = 0; i < d_fdes.size(); i++ )
        if( pc >= d_fdes[i].begin && pc < d_fdes[i].end )
            return &d_fdes[i];
    return 0;
}

QList<Unwinder::Frame> Unwinder::frames(const Cpu* cpu, const WirthBoard* board, int limit) const
{
    QList<Frame> result;
    if( !cpu || limit <= 0 )
        return result;

    Frame frame;
    frame.pc = frame.location = cpu->pc();
    const QList<Register> registers = cpu->registers();
    foreach( const Register& reg, registers )
    {
        if( reg.dwarfNumber < 0 || reg.value.size() > 8 )
            continue;

        quint64 value = 0;
        for( int i = 0; i < reg.value.size(); i++ )
            value |= quint64(quint8(reg.value[i])) << (8 * i);

        frame.registers.insert(reg.dwarfNumber,value);
    }

    QSet<quint64> visited;
    for( int level = 0; level < qMin(limit,256); level++ )
    {
        const quint64 key = quint64(frame.pc) << 32 |
            quint32(frame.registers.value(cpu->stackPointerRegister()));
        if( visited.contains(key) )
        {
            if( !result.isEmpty() )
                result.last().error = "Cyclic stack";
            break;
        }
        visited.insert(key);

        const Fde* fde = find(frame.location);
        if( !fde )
        {
            frame.error = "No call frame information";
            result.append(frame);
            break;
        }

        State state = fde->rows.first().state;
        foreach( const Row& row, fde->rows )
        {
            if( row.address > frame.location )
                break;
            state = row.state;
        }

        if( state.cfaReg < 0 || !frame.registers.contains(state.cfaReg) )
        {
            frame.error = "Canonical frame address is unavailable";
            result.append(frame);
            break;
        }

        const qint64 cfa = qint64(frame.registers.value(state.cfaReg)) + state.cfaOffset;
        if( cfa < 0 || quint64(cfa) > board->ramSize() || (cfa & 3) )
        {
            frame.error = "Canonical frame address is outside aligned RAM";
            result.append(frame);
            break;
        }

        frame.cfa = quint32(cfa);
        frame.hasCfa = true;
        Frame caller;
        bool valid = true;

        QMap<int,Rule>::const_iterator rule = state.rules.constBegin();
        for( ; rule != state.rules.constEnd(); ++rule )
        {
            quint64 value = 0;
            bool known = false;
            if( rule->kind == Rule::Same || rule->kind == Rule::Register )
            {
                const int reg = rule->kind == Rule::Same ? rule.key() : int(rule->value);
                known = frame.registers.contains(reg);
                value = frame.registers.value(reg);
            }else if( rule->kind == Rule::Offset )
            {
                const qint64 address = cfa + rule->value;
                if( address < 0 || quint64(address) + 4 > board->ramSize() )
                    valid = false;
                else
                {
                    const QByteArray bytes = board->readMemory(quint32(address),4);
                    known = bytes.size() == 4;
                    if( known )
                        for( int i = 0; i < 4; i++ )
                            value |= quint64(quint8(bytes[i])) << (8 * i);
                    else
                        valid = false;
                }
            }else if( rule->kind == Rule::ValueOffset )
            {
                value = quint32(cfa + rule->value);
                known = true;
            }
            if( known )
                caller.registers.insert(rule.key(),value);
        }

        if( !valid )
            frame.error = "Saved register is outside readable RAM";

        result.append(frame);
        if( !valid || !caller.registers.contains(fde->cie.returnReg) )
            break;

        caller.pc = quint32(caller.registers.value(fde->cie.returnReg));
        if( caller.pc == 0 )
            break;

        if( (caller.pc & 3) || quint64(caller.pc) + 4 > board->ramSize() )
        {
            result.last().error = "Return address is outside executable RAM";
            break;
        }

        caller.location = caller.pc - 1;
        caller.registers.insert(cpu->stackPointerRegister(),frame.cfa);
        frame = caller;
    }
    return result;
}
