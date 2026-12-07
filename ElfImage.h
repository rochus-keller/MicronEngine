#ifndef LM_ELFIMAGE_H
#define LM_ELFIMAGE_H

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
#include <QMap>
#include <QString>

namespace Meng
{
    class WirthBoard;
    class ElfImage
    {
    public:
        struct Segment
        {
            quint32 address, size, flags;
            QByteArray bytes;
        };
        struct Symbol
        {
            quint32 address, size;
            QString name;
        };
        bool open(const QString& path, QString* error);
        bool load(WirthBoard* board, QString* error) const;
        QString symbol(quint32 address) const;
        QByteArray section(const QByteArray& name) const { return d_sections.value(name); }
        quint32 entry() const { return d_entry; }
        static quint32 read32(const QByteArray& data, int offset);
        static quint16 read16(const QByteArray& data, int offset);
        static QByteArray word(quint32 value);
    private:
        QList<Segment> d_segments;
        QList<Symbol> d_symbols;
        QMap<QByteArray,QByteArray> d_sections;
        quint32 d_entry;
    };
}
#endif
