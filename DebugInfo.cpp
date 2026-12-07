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

#include "DebugInfo.h"
#include "DwarfReader.h"
#include "ElfImage.h"
#include "WirthBoard.h"
#include <QSet>
#include <QFileInfo>
#include <QRegExp>
#include <climits>
#include <cstring>
using namespace Dbg;
using namespace Meng;

struct Abbrev
{
    quint32 tag;
    bool children;
    QList<QPair<int,int> > attributes;
};

bool DebugInfo::readAttribute(DwarfReader& r, int form, int version, quint32 unit,
                              const QByteArray& strings, Attribute* value, int depth)
{
    if( depth > 8 )
        return false;

    value->form = form;
    quint64 count = 0;
    int size = 0;
    bool reference = false;
    switch( form )
    {
    case 1:
    case 6:
    case 0x17:
        size = 4;
        break;
    case 3:
        count = r.number(2);
        break;
    case 4:
        count = r.number(4);
        break;
    case 5:
        size = 2;
        break;
    case 7: case 0x20:
        size = 8;
        break;
    case 8:
        value->text = r.string();
        break;
    case 9: case 0x18:
        count = r.uleb();
        break;
    case 0x0a:
        count = r.byte();
        break;
    case 0x0b:
    case 0x0c:
        size = 1;
        break;
    case 0x0d:
        value->number = quint64(r.sleb());
        break;
    case 0x0e:
    {
        const quint64 offset = r.number(4);
        if( offset >= quint64(strings.size()) )
            return false;
        DwarfReader s(strings);
        s.pos = int(offset);
        value->text = s.string();
        if( !s.ok )
            return false;
        break;
    }
    case 0x0f:
        value->number = r.uleb(); break;
    case 0x10:
        size = 4; break;
    case 0x11:
        size = 1; reference = true;
        break;
    case 0x12:
        size = 2; reference = true;
        break;
    case 0x13:
        size = 4; reference = true;
        break;
    case 0x14:
        size = 8; reference = true;
        break;
    case 0x15:
        value->number = r.uleb(); reference = true; break;
    case 0x16:
        return readAttribute(r,int(r.uleb()),version,unit,strings,value,depth + 1);
    case 0x19:
        value->number = 1;
        break;
    default:
        return false;
    }
    if( size )
        value->number = r.number(size);
    if( count > quint64(INT_MAX) || !r.need(int(count)) )
        return false;
    if( count )
        value->bytes = r.bytes(int(count));
    if( reference )
    {
        if( value->number > 0xffffffffu - unit )
            return false;
        value->number += unit;
    }
    return r.ok;
}

bool DebugInfo::read(const ElfImage& image, QString* error)
{
    d_dies.clear();
    d_offsets.clear();
    d_procedures.clear();
    d_globals.clear();
    const QByteArray info = image.section(".debug_info");
    const QByteArray abbreviations = image.section(".debug_abbrev");
    const QByteArray strings = image.section(".debug_str");

    DwarfReader r(info);
    while( r.ok && r.pos < r.end )
    {
        const quint32 unit = quint32(r.pos);
        const quint64 length = r.number(4);
        if( length == 0 )
            continue;

        if( length == 0xffffffffu || length < 7 || length > quint64(r.end - r.pos) )
        {
            r.ok = false;
            break;
        }
        const int end = r.pos + int(length);
        r.end = end;
        const int version = int(r.number(2));
        const quint64 abbrevOffset = r.number(4);
        const int addressSize = r.byte();
        if( version < 2 || version > 4 || addressSize != 4 || abbrevOffset >= quint64(abbreviations.size()) )
        {
            r.ok = false;
            break;
        }

        DwarfReader a(abbreviations);
        a.pos = int(abbrevOffset);
        QMap<quint64,Abbrev> table;
        while( a.ok )
        {
            const quint64 id = a.uleb();
            if( id == 0 )
                break;
            Abbrev entry;
            entry.tag = quint32(a.uleb());
            const quint8 children = a.byte();
            entry.children = children == 1;
            if( children > 1 || table.contains(id) || table.size() >= 65536)
                 a.ok = false;
            while( a.ok )
            {
                const quint64 attribute = a.uleb();
                const quint64 form = a.uleb();
                if( attribute == 0 && form == 0 )
                    break;
                if( attribute == 0 || form == 0 || attribute > INT_MAX || form > INT_MAX || entry.attributes.size() >= 4096 )
                {
                    a.ok = false;
                    break;
                }
                entry.attributes.append(qMakePair(int(attribute),int(form)));
            }
            table.insert(id,entry);
        }

        QList<int> parents;
        bool root = false;
        while( r.ok && a.ok && r.pos < end )
        {
            Die die;
            die.offset = quint32(r.pos);
            die.unit = unit;
            const quint64 id = r.uleb();
            if( id == 0 )
            {
                if( parents.isEmpty() )
                    r.ok = false;
                else
                    parents.removeLast();
                continue;
            }

            if( !table.contains(id) || parents.size() >= 256  || d_dies.size() >= 1000000 || (root && parents.isEmpty()))
            {
                r.ok = false;
                break;
            }

            const Abbrev& entry = table[id];
            die.tag = entry.tag;
            if( !parents.isEmpty() )
                die.parent = parents.last();
            else
                root = true;
            for(int i = 0; i < entry.attributes.size() && r.ok; i++)
            {
                Attribute value;
                const QPair<int,int>& attr = entry.attributes[i];
                if( !readAttribute(r,attr.second,version,unit,strings,&value))
                    r.ok = false;
                die.attributes.insert(attr.first,value);
            }

            const int index = d_dies.size();
            if( die.parent >= 0 )
                d_dies[die.parent].children.append(index);
            d_offsets.insert(die.offset,index);
            d_dies.append(die);
            if( entry.children )
                parents.append(index);
        }
        if( !a.ok || !parents.isEmpty() || !root )
            r.ok = false;
        r.end = info.size();
    }

    if( !r.ok )
    {
        d_dies.clear();
        d_offsets.clear();
        *error = QString("Unsupported or malformed .debug_info at offset %1").arg(r.pos);
        return false;
    }

    for(int i = 0; i < d_dies.size(); i++ )
    {
        const Die& die = d_dies[i];
        if( die.tag == 0x2e )
            d_procedures.append(i);
        if( die.tag != 0x34 )
            continue;

        int parent = die.parent;
        while( parent >= 0 && d_dies[parent].tag != 0x2e)
            parent = d_dies[parent].parent;
        if( parent < 0 )
            d_globals.append(i);
    }
    return true;
}

const DebugInfo::Die* DebugInfo::procedure(quint32 pc) const
{
    foreach( int index, d_procedures )
    {
        const Die& die = d_dies[index];
        if( !die.attributes.contains(0x11) || !die.attributes.contains(0x12) )
            continue;
        const quint64 low = die.attributes.value(0x11).number;
        const Attribute high = die.attributes.value(0x12);
        const quint64 end = high.form == 1 ? high.number : low + high.number;
        if( pc >= low && pc < end )
            return &die;
    }
    return 0;
}

QString DebugInfo::procedureName(quint32 pc) const
{
    const Die* die = procedure(pc);
    return die ? die->attributes.value(3).text : QString();
}

const DebugInfo::Die* DebugInfo::type(quint32 offset) const
{
    QSet<quint32> visited;
    while( d_offsets.contains(offset) && visited.size() < 128 && !visited.contains(offset))
    {
        visited.insert(offset);
        const Die& die = d_dies[d_offsets.value(offset)];
        if( die.tag != 0x16 && die.tag != 0x26 && die.tag != 0x35 && die.tag != 0x37 )
            return &die;

        offset = quint32(die.attributes.value(0x49).number);
    }
    return 0;
}

quint32 DebugInfo::arrayCount(const Die& die) const
{
    quint64 count = 1;
    bool found = false;
    foreach( int index, die.children )
    {
        const Die& range = d_dies[index];
        if( range.tag != 0x21 )
            continue;

        const quint64 low = range.attributes.value(0x22).number;
        quint64 length = 0;
        if( range.attributes.contains(0x37) )
            length = range.attributes.value(0x37).number;
        else if( range.attributes.contains(0x2f) && range.attributes.value(0x2f).number >= low )
            length = range.attributes.value(0x2f).number - low + 1;
        if( length > 0x7fffffffu || (length && count > 0x7fffffffu / length) )
            return 0;

        count *= length;
        found = true;
    }
    return found ? quint32(count) : 0;
}

bool DebugInfo::readOnly(quint32 offset) const
{
    for( int depth = 0; depth < 32 && d_offsets.contains(offset); depth++ )
    {
        const Die& die = d_dies[d_offsets.value(offset)];
        if( die.tag == 0x26 )
            return true;

        if( die.tag != 0x16 && die.tag != 0x35 && die.tag != 0x37 )
            return false;

        offset = quint32(die.attributes.value(0x49).number);
    }
    return true;
}

quint32 DebugInfo::byteSize(quint32 offset, int depth) const
{
    const Die* die = type(offset);
    if( !die || depth > 32 )
        return 0;
    if( die->attributes.contains(0x0b) )
    {
        const quint64 size = die->attributes.value(0x0b).number;
        return size <= 0xffffffffu ? quint32(size) : 0;
    }
    if( die->tag == 0x0f )
        return 4;

    if( die->tag == 1 )
    {
        const quint64 size = quint64(arrayCount(*die)) * byteSize(quint32(die->attributes.value(0x49).number),depth + 1);
        return size <= 0xffffffffu ? quint32(size) : 0;
    }
    return 0;
}

QString DebugInfo::typeName(quint32 offset, int depth) const
{
    if( depth > 16 || !d_offsets.contains(offset) )
        return "?";
    const Die& original = d_dies[d_offsets.value(offset)];
    const QString name = original.attributes.value(3).text;
    if( !name.isEmpty() )
        return name;

    const Die* die = type(offset);
    if( !die )
        return "?";

    const QString element = typeName(quint32(die->attributes.value(0x49).number),depth + 1);
    if( die->tag == 0x0f )
        return element + "*";

    if( die->tag == 1 )
        return QString("%1[%2]").arg(element).arg(arrayCount(*die));

    if( die->tag == 0x13 )
        return "record";
    return "?";
}

DebugInfo::Location DebugInfo::expression(const QByteArray& bytes, const Unwinder::Frame& frame,
                                    const WirthBoard* board, quint32 frameBase, bool hasBase) const
{
    Location result;
    QList<quint64> stack;
    DwarfReader r(bytes);
    int steps = 0;
    while( r.ok && r.pos < r.end && ++steps <= 256 && stack.size() < 64)
    {
        const int op = r.byte();
        if( op == 3 )
            stack.append(r.number(4));
        else if( op >= 0x30 && op <= 0x4f )
            stack.append(op - 0x30);
        else if( (op >= 0x50 && op <= 0x8f) || op == 0x90 || op == 0x92 )
        {
            const bool base = op >= 0x70 && op != 0x90;
            const quint64 reg = op == 0x90 || op == 0x92 ? r.uleb() :
                               quint64(op - (base ? 0x70 : 0x50));
            const qint64 offset = base ? r.sleb() : 0;
            if( reg > INT_MAX || !frame.registers.contains(int(reg)) )
            {
                result.error = QString("Register %1 is unavailable in this frame").arg(reg);
                return result;
            }
            stack.append(quint32(frame.registers.value(int(reg)) + offset));
            result.immediate = !base;
        }else if( op == 0x91 )
        {
            const qint64 offset = r.sleb();
            if( !hasBase )
            {
                result.error = "Frame base is unavailable";
                return result;
            }
            stack.append(quint32(frameBase + offset));
        }else if( op == 0x9c )
        {
            if( !frame.hasCfa )
            {
                result.error = "CFA is unavailable";
                return result;
            }
            stack.append(frame.cfa);
        }else if( op >= 8 && op <= 0x11 )
        {
            const int size = op <= 0x0f ? 1 << ((op - 8) / 2) : 0;
            quint64 value = size ? r.number(size) : op == 0x10 ?
                                       r.uleb() : quint64(r.sleb());
            if( size && (op & 1) && size < 8 && (value & (quint64(1) << (size * 8 - 1))))
                value |= (~quint64(0)) << (size * 8);
            stack.append(value);
        }else if( op == 0x23 && !stack.isEmpty() )
            stack.last() += r.uleb();
        else if( (op == 0x22 || op == 0x1c) && stack.size() >= 2 )
        {
            const quint64 right = stack.takeLast();
            stack.last() = op == 0x22 ? stack.last() + right : stack.last() - right;
        }else if( (op == 6 || op == 0x94) && !stack.isEmpty() )
        {
            const int size = op == 6 ? 4 : r.byte();
            const quint64 address = stack.takeLast();
            if( size < 1 || size > 8 || address + size > board->ramSize() || address > 0xffffffffu)
            {
                result.error = "Location dereference is outside RAM";
                return result;
            }

            const QByteArray data = board->readMemory(quint32(address),size);
            DwarfReader memory(data);
            stack.append(memory.number(size));
            if( !memory.ok )
                r.ok = false;
        }else if( op == 0x9f )
            result.immediate = true;
        else if( op != 0x96 )
        {
            result.error = QString("Unsupported DWARF location operation 0x%1").arg(op,0,16);
            return result;
        }
    }

    if( !r.ok || r.pos != r.end || stack.size() != 1 )
        result.error = "Unsupported or malformed variable location";
    else
        result.value = stack.first();
    return result;
}

DebugInfo::Value DebugInfo::at(const QString& name, quint32 offset, quint32 address, const WirthBoard* board) const
{
    Value value;
    value.name = name;
    value.typeOffset = offset;
    value.address = address;
    value.hasAddress = true;
    describe(&value,board);
    return value;
}

void DebugInfo::describe(Value* value, const WirthBoard* board) const
{
    value->type = typeName(value->typeOffset);
    value->expandable = false;
    value->writable = false;
    value->indexedCount = 0;

    const Die* die = type(value->typeOffset);
    const quint32 size = byteSize(value->typeOffset);
    if( !die )
        value->error = "Type information is unavailable";
    else if( value->hasAddress && (quint64(value->address) + size > board->ramSize()) )
        value->error = "Variable is outside RAM";
    if( value->error.isEmpty() && die && (die->tag == 0x13 || die->tag == 1))
    {
        if( !value->hasAddress )
            value->error = "Composite value has no memory location";
        else
        {
            value->indexedCount = die->tag == 1 ? int(arrayCount(*die)) : 0;
            value->expandable = die->tag == 1 ? value->indexedCount > 0 : !die->children.isEmpty();
            value->text = die->tag == 1 ? QString("[%1 elements]").arg(value->indexedCount) : "{...}";
            return;
        }
    }
    if( value->error.isEmpty() && (size < 1 || size > 8))
        value->error = "Unsupported value size";

    if( value->error.isEmpty() )
    {
        if( value->hasAddress )
            value->bytes = board->readMemory(value->address,int(size));
        if( value->bytes.size() != int(size) )
            value->error = "Value bytes are unavailable";
    }

    if( !value->error.isEmpty() )
    {
        value->text = "<unavailable: " + value->error + ">";
        return;
    }

    DwarfReader r(value->bytes);
    value->writable = value->hasAddress && !readOnly(value->typeOffset) && (die->tag == 0x24 || die->tag == 0x0f || die->tag == 4);
    const quint64 number = r.number(int(size));
    const int encoding = int(die->attributes.value(0x3e).number);
    if( die->tag == 0x0f )
    {
        value->text = QString("0x%1").arg(number,8,16,QChar('0'));
        const quint32 element = quint32(die->attributes.value(0x49).number);
        value->expandable = number && byteSize(element) &&
                number + byteSize(element) <= board->ramSize();
    }else if( encoding == 2 )
        value->text = number ? "true" : "false";
    else if( encoding == 4 && size == 4 )
    {
        const quint32 bits = quint32(number);
        float real;
        std::memcpy(&real,&bits,4);
        value->text = QString::number(real,'g',9);
    }else if( encoding == 4 && size == 8 )
    {
        double real;
        std::memcpy(&real,&number,8);
        value->text = QString::number(real,'g',17);
    }else if( encoding == 5 || encoding == 6 )
    {
        quint64 bits = number;
        if( size < 8 && (bits & (quint64(1) << (size * 8 - 1))) )
            bits |= (~quint64(0)) << (size * 8);
        value->text = QString::number(qint64(bits));
    }else
        value->text = QString::number(number);
}

DebugInfo::Value DebugInfo::variable(const Die& die, const Unwinder::Frame& frame, const WirthBoard* board) const
{
    Value value;
    value.name = die.attributes.value(3).text;
    value.typeOffset = quint32(die.attributes.value(0x49).number);
    quint32 base = 0;
    bool hasBase = false;

    const Die* proc = procedure(frame.location);
    if( proc )
    {
        const Location location = expression(proc->attributes.value(0x40).bytes,frame,board,0,false);
        hasBase = location.error.isEmpty() && location.value <= 0xffffffffu;
        base = quint32(location.value);
    }

    const Attribute attribute = die.attributes.value(2);
    if( attribute.form != 3 && attribute.form != 4 && attribute.form != 9 &&
        attribute.form != 0x0a && attribute.form != 0x18 )
        value.error = "Missing or unsupported variable location";
    else
    {
        const Location location = expression(attribute.bytes,frame,board,base,hasBase);
        value.error = location.error;
        if( value.error.isEmpty() && location.immediate )
        {
            const quint32 size = byteSize(value.typeOffset);
            if( size <= 8 )
                for( quint32 i = 0; i < size; i++ )
                    value.bytes.append(char(location.value >> (8 * i)));
        }else if( value.error.isEmpty() && location.value <= 0xffffffffu )
        {
            value.address = quint32(location.value);
            value.hasAddress = true;
        }else if( value.error.isEmpty() )
            value.error = "Variable address is too large";
    }

    describe(&value,board);
    return value;
}

QList<DebugInfo::Value> DebugInfo::locals(const Unwinder::Frame& frame, const WirthBoard* board) const
{
    QList<Value> values;
    const Die* proc = procedure(frame.location);
    if( proc )
    {
        foreach( int index, proc->children )
        {
            if( d_dies[index].tag == 5 || d_dies[index].tag == 0x34 )
                values.append(variable(d_dies[index],frame,board));
        }
    }
    return values;
}

QList<DebugInfo::Value> DebugInfo::globals(const Unwinder::Frame& frame, const WirthBoard* board) const
{
    QList<Value> values;
    foreach( int index, d_globals )
    {
        const Die& die = d_dies[index];
        Value value = variable(die,frame,board);
        const Die& unit = d_dies[d_offsets.value(die.unit + 11)];
        const QString module = QFileInfo(unit.attributes.value(3).text).completeBaseName();
        if( !module.isEmpty() )
            value.name = module + "::" + value.name;
        values.append(value);
    }
    return values;
}

QList<DebugInfo::Value> DebugInfo::children(const Value& parent, const WirthBoard* board,
                                         int start, int count) const
{
    QList<Value> values;
    const Die* die = type(parent.typeOffset);
    if( !die || !parent.error.isEmpty() || (!parent.hasAddress && die->tag != 0x0f) || start < 0 || count <= 0 )
        return values;

    count = qMin(count,4096);
    if( die->tag == 0x0f )
    {
        if( start == 0 && parent.bytes.size() == 4 )
        {
            DwarfReader r(parent.bytes);
            const quint32 address = quint32(r.number(4));
            if( address )
                values.append(at("^",quint32(die->attributes.value(0x49).number),address,board));
        }
    }else if( die->tag == 0x13 )
    {
        int position = 0;
        foreach( int index, die->children )
        {
            const Die& member = d_dies[index];
            if( member.tag != 0x0d )
                continue;
            if( position++ < start )
                continue;
            const Attribute offset = member.attributes.value(0x38);
            const quint64 address = quint64(parent.address) + offset.number;
            Value value = at(member.attributes.value(3).text,
                quint32(member.attributes.value(0x49).number),quint32(address),board);
            if( address > 0xffffffffu || !member.attributes.contains(0x38) ||
                (offset.form != 5 && offset.form != 6 && offset.form != 0x0b && offset.form != 0x0f) )
            {
                value.error = "Unsupported member location";
                describe(&value,board);
            }
            values.append(value);
            if( values.size() == count )
                break;
        }
    }else if( die->tag == 1 )
    {
        const quint32 element = quint32(die->attributes.value(0x49).number);
        const quint32 size = byteSize(element);
        const quint32 length = arrayCount(*die);
        if( !size )
            return values;
        for( quint64 i = quint32(start); i < length && values.size() < count; i++ )
        {
            const quint64 address = quint64(parent.address) + i * size;
            if( address > 0xffffffffu )
                break;
            values.append(at(QString("[%1]").arg(i),element,quint32(address),board));
        }
    }
    return values;
}

DebugInfo::Value DebugInfo::evaluate(const QString& expression, const Unwinder::Frame& frame, const WirthBoard* board) const
{
    QString text = expression.trimmed();
    QRegExp identifier("^[A-Za-z_$][A-Za-z0-9_$!:]*");
    Value value;
    value.error = "Unknown variable";
    if( identifier.indexIn(text) != 0 )
        return value;
    const QString name = identifier.cap(0);
    text.remove(0,name.size());

    const QList<Value> local = locals(frame,board);
    foreach( const Value& candidate, local )
    {
        if( candidate.name == name )
        {
            value = candidate;
            break;
        }
    }

    if( !value.error.isEmpty() && value.error == "Unknown variable" )
    {
        const Die* proc = procedure(frame.location);
        int matches = 0;
        foreach( int index, d_globals )
        {
            const Die& die = d_dies[index];
            const Die& unit = d_dies[d_offsets.value(die.unit + 11)];
            const QString qualified = QFileInfo(unit.attributes.value(3).text).completeBaseName() +
                                            "::" + die.attributes.value(3).text;
            if( qualified == name || (die.attributes.value(3).text == name && (!proc || proc->unit == die.unit)) )
            {
                value = variable(die,frame,board);
                ++matches;
            }
        }
        if( matches > 1 )
            value.error = "Ambiguous global name; use Module::name";
    }

    while( value.error.isEmpty() && !text.isEmpty() )
    {
        QString child;
        int index = 0;
        if( text.startsWith('^') )
        {
            child = "^";
            text.remove(0,1);
        }else if( text.startsWith('.') && identifier.indexIn(text.mid(1)) == 0 )
        {
            child = identifier.cap(0);
            text.remove(0,child.size() + 1);
        }else if( text.startsWith('[') )
        {
            const int end = text.indexOf(']');
            bool ok = false;
            index = text.mid(1,end - 1).toInt(&ok);
            if( end < 0 || !ok || index < 0 )
                break;
            child = QString("[%1]").arg(index);
            text.remove(0,end + 1);
        }else
            break;
        const QList<Value> items = children(value,board,index,child.startsWith('[') ? 1 : 4096);
        bool found = false;
        foreach( const Value& item, items )
            if( item.name == child )
            {
                value = item;
                found = true;
                break;
            }
        if( !found )
            value.error = "No such child or index";
    }
    if( value.error.isEmpty() && !text.isEmpty() )
        value.error = "Only variable, member, index and pointer-dereference expressions are supported";
    return value;
}

bool DebugInfo::assign(const Value& value, const QString& text, WirthBoard* board, QString* error) const
{
    const Die* die = type(value.typeOffset);
    const quint32 size = byteSize(value.typeOffset);
    if( !die || !value.writable || !value.hasAddress || !value.error.isEmpty() ||
            size < 1 || size > 8 ||
        (die->tag != 0x24 && die->tag != 0x0f && die->tag != 4))
    {
        *error = "Variable has no writable scalar RAM location";
        return false;
    }

    const QString input = text.trimmed();
    const int encoding = int(die->attributes.value(0x3e).number);
    bool ok = false;
    quint64 bits = 0;
    if( encoding == 4 && (size == 4 || size == 8) )
    {
        const double real = input.toDouble(&ok);
        if( size == 4 )
        {
            const float single = float(real);
            quint32 data;
            std::memcpy(&data,&single,4);
            bits = data;
        }else
            std::memcpy(&bits,&real,8);
    }else if( encoding == 2 && (input == "true" || input == "false") )
    {
        bits = input == "true";
        ok = true;
    }else if( encoding == 5 || encoding == 6 )
    {
        const qint64 number = input.toLongLong(&ok,0);
        if( size < 8 )
        {
            const qint64 limit = qint64(1) << (size * 8 - 1);
            ok = ok && number >= -limit && number < limit;
        }
        bits = quint64(number);
    }else
    {
        bits = input.toULongLong(&ok,0);
        if( size < 8 )
            ok = ok && bits < (quint64(1) << (size * 8));
        ok = ok && !input.startsWith('-') && (encoding != 2 || bits <= 1);
    }

    if( !ok )
    {
        *error = "Invalid value or value outside the scalar type's range";
        return false;
    }

    QByteArray bytes;
    for( quint32 i = 0; i < size; i++ )
        bytes.append(char(bits >> (8 * i)));
    if( !board->writeMemory(value.address,bytes) )
    {
        *error = "Variable write is outside RAM";
        return false;
    }
    return true;
}
