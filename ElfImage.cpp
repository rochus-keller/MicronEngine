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

#include "ElfImage.h"
#include "WirthBoard.h"
#include <QFile>
using namespace Lema;

quint32 ElfImage::read32(const QByteArray& data, int offset)
{
    if( offset < 0 || qint64(offset) + 4 > data.size() )
        return 0;
    const unsigned char* p = reinterpret_cast<const unsigned char*>(data.constData() + offset);
    return quint32(p[0]) | (quint32(p[1]) << 8) | (quint32(p[2]) << 16) | (quint32(p[3]) << 24);
}

quint16 ElfImage::read16(const QByteArray& data, int offset)
{
    if( offset < 0 || qint64(offset) + 2 > data.size() )
        return 0;
    return quint8(data[offset]) | (quint16(quint8(data[offset + 1])) << 8);
}

QByteArray ElfImage::word(quint32 value)
{
    QByteArray result(4, 0);
    for( int i = 0; i < 4; i++ )
        result[i] = char(value >> (8 * i));
    return result;
}

bool ElfImage::open(const QString& path, QString* error)
{
    d_segments.clear();
    d_symbols.clear();
    d_sections.clear();
    d_entry = 0;
    QFile file(path);
    if( !file.open(QIODevice::ReadOnly) || file.size() > 512 * qint64(0x100000) )
    {
        *error = "Cannot read image: " + path;
        return false;
    }
    const QByteArray data = file.readAll();
    if( data.size() < 52 || data.left(7) != QByteArray("\177ELF\1\1\1", 7) ||
        read16(data,16) != 2 || read16(data,18) != 243 )
    {
        *error = "Expected an RV32 little-endian ELF executable";
        return false;
    }
    d_entry = read32(data,24);
    const quint32 phoff = read32(data,28);
    const quint32 phsize = read16(data,42);
    const quint32 phnum = read16(data,44);
    if( phsize < 32 || quint64(phoff) + quint64(phsize) * phnum > quint64(data.size()) )
    {
        *error = "Invalid ELF program header table";
        return false;
    }
    for( quint32 i = 0; i < phnum; i++ )
    {
        const int ph = int(phoff + i * phsize);
        if( read32(data,ph) != 1 )
            continue;
        const quint32 offset = read32(data,ph + 4);
        const quint32 size = read32(data,ph + 16);
        Segment segment;
        segment.address = read32(data,ph + 8);
        segment.size = read32(data,ph + 20);
        segment.flags = read32(data,ph + 24);
        if( size > segment.size || quint64(offset) + size > quint64(data.size()) ||
            quint64(segment.address) + segment.size > 0x100000000ULL )
        {
            *error = "Invalid ELF load segment";
            return false;
        }
        segment.bytes = data.mid(int(offset),int(size));
        d_segments.append(segment);
    }
    if( d_segments.isEmpty() )
    {
        *error = "ELF has no loadable segments";
        return false;
    }
    const quint32 shoff = read32(data,32);
    const quint32 shsize = read16(data,46);
    const quint32 shnum = read16(data,48);
    const quint32 shnames = read16(data,50);
    if( shnum == 0 )
        return true;
    if( shsize < 40 || shnames >= shnum ||
        quint64(shoff) + quint64(shsize) * shnum > quint64(data.size()) )
    {
        *error = "Invalid ELF section header table";
        return false;
    }
    const int namesHeader = int(shoff + shnames * shsize);
    const quint32 namesOffset = read32(data,namesHeader + 16);
    const quint32 namesSize = read32(data,namesHeader + 20);
    if( quint64(namesOffset) + namesSize > quint64(data.size()) )
    {
        *error = "Invalid ELF section names";
        return false;
    }
    const QByteArray names = data.mid(int(namesOffset),int(namesSize));
    for( quint32 i = 0; i < shnum; i++ )
    {
        const int sh = int(shoff + i * shsize);
        const quint32 offset = read32(data,sh + 16);
        const quint32 size = read32(data,sh + 20);
        if( read32(data,sh + 4) == 8 )
            continue;
        if( quint64(offset) + size > quint64(data.size()) )
        {
            *error = "Invalid ELF section";
            return false;
        }
        const quint32 n = read32(data,sh);
        const int end = names.indexOf('\0',int(n));
        if( n < quint32(names.size()) && end >= int(n) )
            d_sections.insert(names.mid(int(n),end - int(n)),data.mid(int(offset),int(size)));
        if( read32(data,sh + 4) != 2 )
            continue;
        const quint32 link = read32(data,sh + 24);
        const quint32 entrySize = read32(data,sh + 36);
        if( link >= shnum || entrySize < 16 || size % entrySize )
            continue;
        const int strHeader = int(shoff + link * shsize);
        const quint32 strOffset = read32(data,strHeader + 16);
        const quint32 strSize = read32(data,strHeader + 20);
        if( quint64(strOffset) + strSize > quint64(data.size()) )
            continue;
        const QByteArray strings = data.mid(int(strOffset),int(strSize));
        for( quint32 s = 0; s < size; s += entrySize )
        {
            const int pos = int(offset + s);
            if( (quint8(data[pos + 12]) & 15) != 2 || read16(data,pos + 14) == 0 )
                continue;
            const quint32 name = read32(data,pos);
            const int term = strings.indexOf('\0',int(name));
            if( name >= quint32(strings.size()) || term < int(name) )
                continue;
            Symbol symbol;
            symbol.address = read32(data,pos + 4);
            symbol.size = read32(data,pos + 8);
            symbol.name = QString::fromUtf8(strings.constData() + name,term - int(name));
            d_symbols.append(symbol);
        }
    }
    return true;
}

bool ElfImage::load(WirthBoard* board, QString* error) const
{
    quint64 end = 0;
    quint32 dataOrigin = 0xffffffffu;
    bool entryMapped = false;
    foreach( const Segment& segment, d_segments )
    {
        const quint64 limit = quint64(segment.address) + segment.size;
        if( limit > board->screenBase() - 16 ||
            !board->writeMemory(segment.address,segment.bytes) )
        {
            *error = "Boot image overlaps the frame buffer or exceeds RAM";
            return false;
        }
        entryMapped = entryMapped || (d_entry >= segment.address && quint64(d_entry) + 4 <= limit);
        end = qMax(end,limit);
        if( (segment.flags & 2) && segment.address < dataOrigin )
            dataOrigin = segment.address;
    }
    if( !entryMapped || (d_entry & 3) )
    {
        *error = "Entry point is not a mapped word-aligned instruction";
        return false;
    }
    if( dataOrigin == 0xffffffffu )
        dataOrigin = quint32((end + 31) & ~quint64(31));
    const quint32 imm = d_entry;
    const quint32 jump = ((imm >> 20 & 1) << 31) | ((imm >> 1 & 0x3ff) << 21) |
        ((imm >> 11 & 1) << 20) | ((imm >> 12 & 0xff) << 12) | 0x6f;
    board->writeMemory(0,QByteArray(32,0));
    board->writeMemory(0,word(jump));
    board->writeMemory(8,word(quint32((end + 31) & ~quint64(31))));
    board->writeMemory(12,word(dataOrigin & ~quint32(3)));
    board->writeMemory(16,word(board->screenBase() - 16));
    return true;
}

QString ElfImage::symbol(quint32 address) const
{
    QString result;
    quint32 closest = 0;
    foreach( const Symbol& symbol, d_symbols )
    {
        if( symbol.address <= address && (result.isEmpty() || symbol.address > closest) &&
            (symbol.size == 0 || quint64(address) < quint64(symbol.address) + symbol.size) )
        {
            closest = symbol.address;
            result = symbol.name;
        }
    }
    return result;
}
