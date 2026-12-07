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

#include "SourceMap.h"
#include "ElfImage.h"
#include <QDir>
#include <QFileInfo>
#include <QStringList>
#include <climits>
using namespace Dbg;

struct Reader
{
    const QByteArray& data;
    int pos, end;
    bool ok;

    Reader(const QByteArray& b): data(b), pos(0), end(b.size()), ok(true) {}

    quint8 byte()
    {
        if( pos >= end )
        {
            ok = false;
            return 0;
        }
        return quint8(data[pos++]);
    }

    quint64 uleb()
    {
        quint64 result = 0;
        for( int shift = 0; shift < 64; shift += 7 )
        {
            const quint8 b = byte();
            if( shift == 63 && (b & 0x7e) )
                ok = false;
            result |= quint64(b & 0x7f) << shift;
            if( !(b & 0x80) )
                return result;
        }
        ok = false;
        return 0;
    }
    qint64 sleb()
    {
        quint64 value = 0;
        int shift = 0;
        quint8 b = 0;
        do
        {
            if( shift >= 64 )
            {
                ok = false;
                return 0;
            }
            b = byte();
            value |= quint64(b & 0x7f) << shift;
            shift += 7;
        }while( ok && (b & 0x80) );
        if( shift < 64 && (b & 0x40) )
            value |= ~quint64(0) << shift;
        return qint64(value);
    }
    QString string()
    {
        const int start = pos;
        while( pos < end && data[pos] )
            ++pos;
        if( pos >= end )
        {
            ok = false;
            return QString();
        }

        ++pos;
        return QString::fromUtf8(data.constData() + start,pos - start - 1);
    }

    quint32 word()
    {
        quint32 value = 0;
        for( int i = 0; i < 4; i++ )
            value |= quint32(byte()) << (8 * i);
        return value;
    }
    quint16 half()
    {
        const quint16 lo = byte();
        const quint16 hi = byte();
        return lo | (hi << 8);
    }
};

bool SourceMap::read(const QByteArray& bytes, QString* error)
{
    d_rows.clear();
    Reader r(bytes);
    while( r.pos < bytes.size() && r.ok )
    {
        r.end = bytes.size();
        const quint32 length = r.word();
        if( length == 0xffffffffu || quint64(r.pos) + length > quint64(bytes.size()))
            r.ok = false;
        if( !r.ok )
            break;

        const int unitEnd = r.pos + int(length);
        r.end = unitEnd;

        const quint16 version = r.half();
        if( version < 2 || version > 4 )
        {
            r.ok = false;
            break;
        }

        const quint32 headerLength = r.word();
        if( quint64(r.pos) + headerLength > quint64(unitEnd) ) { r.ok = false; break; }
        const int program = r.pos + int(headerLength);
        r.end = program;
        const int minimum = r.byte();
        const int maxOps = version == 4 ? r.byte() : 1;
        const int lineBase = qint8(r.byte());
        const int lineRange = r.byte();
        const int opcodeBase = r.byte();

        if( minimum == 0 || maxOps != 1 || lineRange == 0 || opcodeBase == 0 )
        {
            r.ok = false;
            break;
        }

        QList<int> operands;
        operands.append(0);
        for( int i = 1; i < opcodeBase; i++ )
            operands.append(r.byte());
        QStringList directories, files;
        directories.append(QString());
        files.append(QString());

        while( r.ok )
        {
            const QString name = r.string();
            if( name.isEmpty() )
                break;
            directories.append(name);
        }

        while( r.ok )
        {
            const QString name = r.string();
            if( name.isEmpty() )
                break;
            const quint64 dir = r.uleb();
            r.uleb(); r.uleb();
            if( dir >= quint64(directories.size()) )
            {
                r.ok = false;
                break;
            }
            files.append(QDir::cleanPath(QDir(directories[int(dir)]).filePath(name)));
        }

        if( !r.ok )
            break;

        r.pos = program;
        r.end = unitEnd;
        quint64 address = 0;
        qint64 line = 1;
        quint64 file = 1;
        while( r.pos < unitEnd && r.ok )
        {
            const quint8 opcode = r.byte();
            bool emitRow = false, end = false;
            if( opcode == 0 )
            {
                const quint64 size = r.uleb();
                if( size == 0 || quint64(r.pos) + size > quint64(unitEnd) )
                {
                    r.ok = false;
                    break;
                }

                const int extEnd = r.pos + int(size);
                const int ext = r.byte();
                if( ext == 1 ) {
                    emitRow = true;
                    end = true;
                }else if( ext == 2 )
                {
                    if( extEnd - r.pos != 4 ) {
                        r.ok = false;
                        break;
                    }
                    address = r.word();
                }
                r.pos = extEnd;
            }else if( opcode >= opcodeBase )
            {
                const int adjusted = opcode - opcodeBase;
                address += quint64(adjusted / lineRange) * minimum;
                line += lineBase + adjusted % lineRange;
                emitRow = true;
            }else
            {
                switch( opcode )
                {
                case 1:
                    emitRow = true;
                    break;
                case 2:
                    address += r.uleb() * minimum;
                    break;
                case 3:
                    line += r.sleb();
                    break;
                case 4:
                    file = r.uleb();
                    break;
                case 5:
                    r.uleb();
                    break;
                case 6:
                case 7:
                case 10:
                case 11:
                    break;
                case 8:
                    address += quint64((255 - opcodeBase) / lineRange) * minimum;
                    break;
                case 9:
                {
                    const quint16 delta = r.half();
                    address += delta;
                    break;
                }
                default:
                    for( int i = 0; i < operands[opcode]; i++ )
                        r.uleb();
                    break;
                }
            }

            if( address > 0xffffffffu || line < 0 || line > INT_MAX || file >= quint64(files.size()))
            {
                r.ok = false;
                break;
            }

            if( emitRow )
            {
                Row row;
                row.address = quint32(address);
                row.file = files[int(file)];
                row.line = int(line);
                row.end = end;
                d_rows.append(row);
            }

            if( end ) {
                address = 0;
                line = 1;
                file = 1;
            }
        }
        r.pos = unitEnd;
    }
    if( !r.ok )
    {
        d_rows.clear();
        *error = "Unsupported or malformed DWARF line information (requires DWARF 2-4, 32-bit addresses)";
    }
    return r.ok;
}

SourceMap::Row SourceMap::at(quint32 address) const
{
    Row result;
    result.address = 0;
    result.line = 0;
    result.end = true;
    for( int i = 0; i + 1 < d_rows.size(); i++ )
    {
        const Row& row = d_rows[i];
        if( !row.end && address >= row.address && address < d_rows[i + 1].address )
            result = row;
    }
    return result;
}

QList<quint32> SourceMap::addresses(const QString& file, int line) const
{
    QList<quint32> result;
    const QString path = QDir::cleanPath(QFileInfo(file).absoluteFilePath());
    foreach( const Row& row, d_rows )
    {
        if( !row.end && row.line == line && QDir::cleanPath(QFileInfo(row.file).absoluteFilePath()) == path && !result.contains(row.address) )
            result.append(row.address);
    }
    return result;
}
