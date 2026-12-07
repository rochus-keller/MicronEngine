#ifndef LM_DWARFREADER_H
#define LM_DWARFREADER_H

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
#include <QString>

namespace Dbg
{
    class DwarfReader
    {
    public:
        const QByteArray& data;
        int pos, end;
        bool ok;

        explicit DwarfReader(const QByteArray& bytes):
            data(bytes), pos(0), end(bytes.size()), ok(true) {}

        bool need(int count)
        {
            if( count < 0 || pos < 0 || pos > end || count > end - pos )
            {
                ok = false;
                return false;
            }
            return true;
        }

        quint8 byte()
        {
            return need(1) ? quint8(data[pos++]) : 0;
        }

        quint64 number(int size)
        {
            if( size < 0 || size > 8 || !need(size) )
            {
                ok = false;
                return 0;
            }

            quint64 value = 0;
            for( int i = 0; i < size; i++ )
                value |= quint64(byte()) << (8 * i);
            return value;
        }

        quint64 uleb()
        {
            quint64 value = 0;
            for( int shift = 0; shift < 64 && ok; shift += 7 )
            {
                const quint8 b = byte();
                if( shift == 63 && (b & 0xfe) )
                    ok = false;
                value |= quint64(b & 0x7f) << shift;
                if( !(b & 0x80) )
                    return value;
            }
            ok = false;
            return 0;
        }

        qint64 sleb()
        {
            quint64 value = 0;
            for( int shift = 0; shift < 64 && ok; shift += 7 )
            {
                const quint8 b = byte();
                if( shift == 63 && b != 0 && b != 0x7f)
                    ok = false;

                value |= quint64(b & 0x7f) << shift;
                if( !(b & 0x80) )
                {
                    if( shift < 57 && (b & 0x40) )
                        value |= ~quint64(0) << (shift + 7);
                    return qint64(value);
                }
            }

            ok = false;
            return 0;
        }

        QByteArray bytes(int count)
        {
            if( !need(count) )
                return QByteArray();

            const QByteArray value = data.mid(pos,count);
            pos += count;
            return value;
        }

        QString string()
        {
            const int start = pos;
            while( ok && need(1) && data[pos] )
                ++pos;

            if( !ok )
                return QString();
            ++pos;
            return QString::fromUtf8(data.constData() + start,pos - start - 1);
        }

        void skip(quint64 count)
        {
            if( count > quint64(end - pos) )
                ok = false;
            else
                pos += int(count);
        }
    };
}
#endif
