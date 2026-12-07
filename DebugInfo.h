#ifndef LM_DEBUGINFO_H
#define LM_DEBUGINFO_H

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

namespace Meng
{
    class ElfImage;
}
namespace Dbg
{
    class DwarfReader;

    class DebugInfo
    {
    public:
        struct Value
        {
            QString name, type, text, error;
            quint32 typeOffset, address;
            bool hasAddress, expandable, writable;
            int indexedCount;
            QByteArray bytes;
            Value(): typeOffset(0), address(0), hasAddress(false),
                expandable(false), writable(false), indexedCount(0) {}
        };

        bool read(const Meng::ElfImage& image, QString* error);
        QString procedureName(quint32 pc) const;
        QList<Value> locals(const Unwinder::Frame& frame, const Meng::WirthBoard* board) const;
        QList<Value> globals(const Unwinder::Frame& frame, const Meng::WirthBoard* board) const;
        QList<Value> children(const Value& parent, const Meng::WirthBoard* board, int start = 0, int count = 100) const;
        Value evaluate(const QString& expression, const Unwinder::Frame& frame, const Meng::WirthBoard* board) const;
        bool assign(const Value& value, const QString& text, Meng::WirthBoard* board, QString* error) const;

    protected:
        struct Attribute
        {
            quint64 number;
            QString text;
            QByteArray bytes;
            int form;
            Attribute(): number(0), form(0) {}
        };
        struct Die
        {
            quint32 offset, tag, unit;
            int parent;
            QMap<int,Attribute> attributes;
            QList<int> children;
            Die(): offset(0), tag(0), unit(0), parent(-1) {}
        };
        struct Location
        {
            quint64 value;
            bool immediate;
            QString error;
            Location(): value(0), immediate(false) {}
        };
        bool readAttribute(DwarfReader& r, int form, int version, quint32 unit,
                           const QByteArray& strings, Attribute* value, int depth = 0);
        const Die* procedure(quint32 pc) const;
        const Die* type(quint32 offset) const;
        quint32 byteSize(quint32 offset, int depth = 0) const;
        bool readOnly(quint32 offset) const;
        quint32 arrayCount(const Die& die) const;
        QString typeName(quint32 offset, int depth = 0) const;
        Location expression(const QByteArray& bytes, const Unwinder::Frame& frame,
                            const Meng::WirthBoard* board, quint32 frameBase, bool hasBase) const;
        Value variable(const Die& die, const Unwinder::Frame& frame, const Meng::WirthBoard* board) const;
        Value at(const QString& name, quint32 typeOffset, quint32 address, const Meng::WirthBoard* board) const;
        void describe(Value* value, const Meng::WirthBoard* board) const;

    private:
        QList<Die> d_dies;
        QMap<quint32,int> d_offsets;
        QList<int> d_procedures, d_globals;
    };
}
#endif
