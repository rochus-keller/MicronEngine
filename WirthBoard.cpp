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
#include <QStringList>
#include <QRegExp>
#include <cstring>
using namespace Lema;

static const quint32 RamUnit = 0x100000;
static const quint32 DisplayGap = RamUnit - 0xe7f00;
static const quint32 IoBase = 0xffffffc0;
static const quint32 FbControl = 0xffffffa0;

Options::Options(): ram(RamUnit), width(0), height(0),
    bytesPerPixel(0), noScreen(false)
{
}

bool Options::splitArguments(const QString& text, QStringList* args, QString* error)
{
    args->clear();
    QString value;
    QChar quote;
    bool started = false;
    for( int i = 0; i < text.size(); i++ )
    {
        const QChar ch = text[i];
        if( ch == '\\' && i + 1 < text.size() &&
            (text[i + 1] == quote || (quote.isNull() &&
             (text[i + 1] == '"' || text[i + 1] == '\''))) )
        {
            value += text[++i];
            started = true;
        }else if( !quote.isNull() )
        {
            if( ch == quote )
                quote = QChar();
            else
                value += ch;
        }else if( ch == '"' || ch == '\'' )
        {
            quote = ch;
            started = true;
        }else if( ch.isSpace() )
        {
            if( started )
            {
                args->append(value);
                value.clear();
                started = false;
            }
        }else
        {
            value += ch;
            started = true;
        }
    }
    if( !quote.isNull() )
    {
        *error = "Unterminated quote in arguments";
        args->clear();
        return false;
    }
    if( started )
        args->append(value);
    return true;
}

bool Options::parse(const QString& text, QString* error)
{
    QStringList args;
    return splitArguments(text,&args,error) && parse(args,error);
}

bool Options::parse(const QStringList& args, QString* error)
{
    for( int i = 0; i < args.size(); i++ )
    {
        const QString arg = args[i];
        if( arg == "--noscreen" )
            noScreen = true;
        else if( arg == "--ram" || arg == "--disk" || arg == "--fb" )
        {
            if( ++i == args.size() )
            {
                *error = "Missing value for " + arg;
                return false;
            }
            const QString value = args[i];
            bool ok = true;
            if( arg == "--ram" )
            {
                const quint64 mb = value.toULongLong(&ok);
                ok = ok && mb > 0 && mb <= 512;
                if( ok )
                    ram = quint32(mb * RamUnit);
            }else if( arg == "--disk" )
                disk = value;
            else
            {
                QRegExp re("([0-9]+)x([0-9]+)x(8|16|24|32)");
                ok = re.exactMatch(value);
                if( ok )
                {
                    width = re.cap(1).toInt(&ok);
                    bool hOk = false;
                    height = re.cap(2).toInt(&hOk);
                    bytesPerPixel = re.cap(3).toInt() / 8;
                    ok = ok && hOk && width > 0 && height > 0 &&
                        width <= 65535 && height <= 65535;
                }
            }
            if( !ok )
            {
                *error = "Invalid value for " + arg + ": " + value;
                return false;
            }
        }else if( arg.startsWith('-') || !image.isEmpty() )
        {
            *error = "Unexpected argument: " + arg;
            return false;
        }else
            image = arg;
    }
    return true;
}

WirthBoard::WirthBoard(QObject* parent): QObject(parent), d_memory(0), d_memoryRevision(0),
    d_ramSize(0), d_displayBase(0), d_screenBase(0), d_screenLength(0),
    d_width(0), d_height(0), d_pitch(0), d_spiControl(0), d_spiData(0),
    d_leds(0), d_keyboard(0), d_keyboardReady(false),
    d_mouseX(0), d_mouseY(0), d_mouseButtons(0),
    d_diskState(0), d_rxCount(0), d_blockAddress(0), d_selected(false),
    d_dirty(true), d_shownButtons(0), d_shownSince(0)
{
}

WirthBoard::~WirthBoard()
{
}

bool WirthBoard::configure(const Options& options, QString* error)
{
    d_options = options;
    const quint64 length = quint64(options.width) * options.height * options.bytesPerPixel;
    quint64 wanted = qMax(options.ram, RamUnit);
    if( options.bytesPerPixel )
    {
        const quint64 needed = (length + DisplayGap + 4 * RamUnit + RamUnit - 1) &
            ~quint64(RamUnit - 1);
        wanted = qMax(wanted, needed);
    }
    if( wanted > 512 * quint64(RamUnit) || length > 0x1fffffff )
    {
        *error = "Frame buffer or RAM exceeds the 512 MB interpreter limit";
        return false;
    }
    d_ramSize = quint32(wanted);
    d_displayBase = d_ramSize - DisplayGap;
    if( options.bytesPerPixel )
    {
        d_screenBase = (d_displayBase - quint32(length)) & ~quint32(0xfff);
        d_screenLength = quint32(length);
        d_width = options.width;
        d_height = options.height;
        d_pitch = options.width * options.bytesPerPixel;
    }else
    {
        d_screenBase = d_displayBase;
        d_screenLength = 1024 * 768 / 8;
        d_width = 1024;
        d_height = 768;
        d_pitch = 128;
    }
    d_disk.close();
    d_disk.setFileName(options.disk);
    if( !options.disk.isEmpty() && !d_disk.open(QIODevice::ReadWrite) )
    {
        *error = d_disk.errorString();
        return false;
    }
    d_fault.clear();
    d_spiControl = d_spiData = d_leds = d_keyboard = 0;
    d_keyboardReady = false;
    d_keys.clear();
    d_mouseX = d_mouseY = d_mouseButtons = 0;
    d_mouseTransitions.clear();
    d_shownButtons = 0;
    d_shownSince = 0;
    d_dirty = true;
    d_command.clear();
    d_tx.clear();
    d_rx.clear();
    d_diskState = 0;
    d_selected = false;
    d_palette.resize(256);
    for( int i = 0; i < 256; i++ )
        d_palette[i] = quint32(i) * 0x010101;
    d_clock.start();
    return true;
}

void WirthBoard::bindMemory(unsigned char* memory)
{
    d_memory = memory;
}

void WirthBoard::unbindMemory()
{
    d_memory = 0;
}

void WirthBoard::setFault(const QString& text)
{
    if( d_fault.isEmpty() )
        d_fault = text;
}

void WirthBoard::outputText(const QString& text)
{
    emit output(text);
}

quint32 WirthBoard::readValue(quint32 address, int size, bool peek)
{
    if( address >= FbControl )
        return readIo(address & ~quint32(3), peek) & (size == 1 ? 0xffu : size == 2 ? 0xffffu : 0xffffffffu);
    if( !d_memory || quint64(address) + size > d_ramSize )
    {
        if( !peek )
            setFault(QString("Read outside RAM at %1").arg(address, 8, 16, QChar('0')));
        return 0;
    }
    quint32 value = 0;
    for( int i = 0; i < size; i++ )
        value |= quint32(d_memory[address + i]) << (8 * i);
    return value;
}

void WirthBoard::writeValue(quint32 address, quint32 value, int size)
{
    if( address >= FbControl )
    {
        writeIo(address & ~quint32(3), value);
        return;
    }
    if( !d_memory || quint64(address) + size > d_ramSize )
    {
        setFault(QString("Write outside RAM at %1").arg(address, 8, 16, QChar('0')));
        return;
    }
    for( int i = 0; i < size; i++ )
        d_memory[address + i] = quint8(value >> (8 * i));
    if( quint64(address) < quint64(d_screenBase) + d_screenLength &&
        quint64(address) + size > d_screenBase )
        d_dirty = true;
}

QByteArray WirthBoard::readMemory(quint32 address, int size) const
{
    if( size <= 0 || size > 0x100000 || !d_memory )
        return QByteArray();
    if( address < d_ramSize )
        return QByteArray(reinterpret_cast<const char*>(d_memory + address),
            int(qMin(quint64(size), quint64(d_ramSize) - address)));
    QByteArray result;
    if( address >= FbControl )
    {
        for( int i = 0; i < size && quint64(address) + i <= 0xffffffffu; i++ )
        {
            const quint32 a = address + i;
            if( a > 0xffffffe7u )
                break;
            const quint32 value = const_cast<WirthBoard*>(this)->readIo(a & ~quint32(3), true);
            result.append(char(value >> ((a & 3) * 8)));
        }
    }
    return result;
}

bool WirthBoard::writeMemory(quint32 address, const QByteArray& bytes)
{
    if( !d_memory || quint64(address) + bytes.size() > d_ramSize )
        return false;
    std::memcpy(d_memory + address, bytes.constData(), bytes.size());
    ++d_memoryRevision;
    if( quint64(address) < quint64(d_screenBase) + d_screenLength &&
        quint64(address) + bytes.size() > d_screenBase )
        d_dirty = true;
    return true;
}

void WirthBoard::keyByte(quint8 value)
{
    if( d_keys.size() < 1024 )
        d_keys.enqueue(value);
}

void WirthBoard::mouse(int x, int y, int buttons)
{
    d_mouseX = qBound(0, x, d_width - 1);
    d_mouseY = qBound(0, y, d_height - 1);
    buttons &= 7;
    if( d_mouseButtons != buttons && d_mouseTransitions.size() < 64 )
        d_mouseTransitions.enqueue(buttons);
    d_mouseButtons = buttons;
}

quint32 WirthBoard::readIo(quint32 address, bool peek)
{
    switch( address )
    {
    case IoBase: return quint32(d_clock.elapsed());
    case IoBase + 4: return 0;
    case IoBase + 8: return 0;
    case IoBase + 12: return 2;
    case IoBase + 16: return d_spiData;
    case IoBase + 20: return 1;
    case IoBase + 24:
        if( !peek )
        {
            if( !d_mouseTransitions.isEmpty() && d_clock.elapsed() - d_shownSince >= 30 )
            {
                d_shownButtons = d_mouseTransitions.dequeue();
                d_shownSince = d_clock.elapsed();
            }else if( d_mouseTransitions.isEmpty() )
                d_shownButtons = d_mouseButtons;
        }
        if( !peek && !d_keyboardReady && !d_keys.isEmpty() )
        {
            d_keyboard = d_keys.dequeue();
            d_keyboardReady = true;
        }
        return (quint32(d_mouseX) & 0x3ff) |
            ((quint32(bottomUp() ? d_height - 1 - d_mouseY : d_mouseY) & 0x3ff) << 12) |
            (quint32(d_shownButtons) << 24) | (d_keyboardReady ? 1u << 28 : 0);
    case IoBase + 28:
        if( !peek )
            d_keyboardReady = false;
        return d_keyboard;
    case FbControl: return d_options.bytesPerPixel != 0;
    case FbControl + 4: return d_options.bytesPerPixel ? d_screenBase : 0;
    case FbControl + 8: return quint32(d_options.width) | (quint32(d_options.height) << 16);
    case FbControl + 12: return quint32(d_options.bytesPerPixel) |
            (d_options.bytesPerPixel ? quint32(d_pitch) << 8 : 0);
    default: return 0;
    }
}

void WirthBoard::writeIo(quint32 address, quint32 value)
{
    switch( address )
    {
    case IoBase + 4: d_leds = value; break;
    case IoBase + 8: outputText(QString(QChar(value & 0xff))); break;
    case IoBase + 16: d_spiData = transfer(value, d_spiControl & 4); break;
    case IoBase + 20:
        d_spiControl = value;
        selectDisk((value & 3) != 0);
        break;
    case FbControl + 16:
        d_palette[int(value >> 24)] = value & 0xffffff;
        d_dirty = true;
        break;
    default: break;
    }
}

void WirthBoard::selectDisk(bool on)
{
    if( !on && d_selected && d_diskState == 1 )
    {
        d_command.clear();
        d_diskState = 0;
    }
    d_selected = on;
}

quint8 WirthBoard::diskByte(quint8 value)
{
    if( !d_selected )
        return 0xff;
    quint8 result = 0xff;
    switch( d_diskState )
    {
    case 0:
        if( (value & 0xc0) == 0x40 )
        {
            d_command = QByteArray(1,char(value));
            d_diskState = 1;
        }
        break;
    case 1:
        d_command.append(char(value));
        if( d_command.size() == 6 )
        {
            const int command = quint8(d_command[0]) & 0x3f;
            quint32 argument = 0;
            for( int i = 1; i <= 4; i++ )
                argument = (argument << 8) | quint8(d_command[i]);
            d_tx.clear();
            switch( command )
            {
            case 0: d_tx.append(char(1)); break;
            case 8:
                d_tx.append(QByteArray("\1\0\0\1",4));
                d_tx.append(char(argument));
                break;
            case 58: d_tx.append(QByteArray("\0\300\377\200\0",5)); break;
            case 17:
            {
                QByteArray data;
                if( d_disk.isOpen() && d_disk.seek(quint64(argument) * 512) )
                    data = d_disk.read(512);
                if( data.size() < 512 )
                    data.append(QByteArray(512 - data.size(),0));
                d_tx.append(char(0));
                d_tx.append(char(0xfe));
                d_tx.append(data);
                d_tx.append(QByteArray(2,char(0xff)));
                break;
            }
            case 24:
                d_blockAddress = argument;
                d_tx.append(char(0));
                break;
            default: d_tx.append(char(0)); break;
            }
            d_diskState = 2;
        }
        break;
    case 2:
        if( !d_tx.isEmpty() )
        {
            result = quint8(d_tx[0]);
            d_tx.remove(0,1);
        }
        if( d_tx.isEmpty() )
            d_diskState = (quint8(d_command[0]) & 0x3f) == 24 ? 3 : 0;
        break;
    case 3:
        if( value == 0xfe )
        {
            d_rx.clear();
            d_diskState = 4;
        }
        break;
    case 4:
        d_rx.append(char(value));
        if( d_rx.size() == 512 )
        {
            if( d_disk.isOpen() && d_disk.seek(quint64(d_blockAddress) * 512) )
            {
                if( d_disk.write(d_rx) != 512 || !d_disk.flush() )
                    setFault("Cannot write disk image");
            }
            d_rxCount = 0;
            d_diskState = 5;
        }
        break;
    case 5:
        if( ++d_rxCount == 2 )
        {
            d_tx = QByteArray(1,char(5));
            d_command[0] = 0;
            d_diskState = 2;
        }
        break;
    }
    return result;
}

quint32 WirthBoard::transfer(quint32 value, bool fast)
{
    if( !fast )
        return diskByte(quint8(value));
    quint32 result = 0;
    for( int i = 0; i < 4; i++ )
        result |= quint32(diskByte(quint8(value >> (8 * i)))) << (8 * i);
    return result;
}
