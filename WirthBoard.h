#ifndef LM_WIRTHBOARD_H
#define LM_WIRTHBOARD_H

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

#include <QObject>
#include <QByteArray>
#include <QQueue>
#include <QElapsedTimer>
#include <QVector>
#include <QFile>
#include <QStringList>

namespace Meng
{
    struct Options
    {
        QString image;
        QString disk;
        quint32 ram;
        int width, height, bytesPerPixel;
        bool noScreen;
        Options();
        static bool splitArguments(const QString& text, QStringList* args, QString* error);
        bool parse(const QString& text, QString* error);
        bool parse(const QStringList& args, QString* error);
    };

    class WirthBoard : public QObject
    {
        Q_OBJECT
    public:
        explicit WirthBoard(QObject* parent = 0);
        ~WirthBoard();

        bool configure(const Options& options, QString* error);
        void bindMemory(unsigned char* memory);
        void unbindMemory();
        quint32 readValue(quint32 address, int size, bool peek = false);
        void writeValue(quint32 address, quint32 value, int size);
        QByteArray readMemory(quint32 address, int size) const;
        bool writeMemory(quint32 address, const QByteArray& bytes);
        const Options& options() const { return d_options; }
        quint32 ramSize() const { return d_ramSize; }
        quint64 memoryRevision() const { return d_memoryRevision; }
        quint32 displayBase() const { return d_displayBase; }
        quint32 screenBase() const { return d_screenBase; }
        quint32 screenLength() const { return d_screenLength; }
        int width() const { return d_width; }
        int height() const { return d_height; }
        int pitch() const { return d_pitch; }
        int bytesPerPixel() const { return d_options.bytesPerPixel; }
        bool bottomUp() const { return d_options.bytesPerPixel == 0; }
        const unsigned char* memory() const { return d_memory; }
        quint32 palette(int index) const { return d_palette[index]; }
        void keyByte(quint8 value);
        void mouse(int x, int y, int buttons);
        bool hasFault() const { return !d_fault.isEmpty(); }
        QString fault() const { return d_fault; }
        void setFault(const QString& text);
        void clearFault() { d_fault.clear(); }
        void outputText(const QString& text);
        bool takeDirty() { const bool value = d_dirty; d_dirty = false; return value; }

    signals:
        void output(const QString& text);

    protected:
        quint32 readIo(quint32 address, bool peek);
        void writeIo(quint32 address, quint32 value);
        quint32 transfer(quint32 value, bool fast);
        void selectDisk(bool on);
        quint8 diskByte(quint8 value);

    private:
        Options d_options;
        unsigned char* d_memory;
        quint64 d_memoryRevision;
        quint32 d_ramSize, d_displayBase, d_screenBase, d_screenLength;
        int d_width, d_height, d_pitch;
        quint32 d_spiControl, d_spiData, d_leds, d_keyboard;
        bool d_keyboardReady;
        QQueue<quint8> d_keys;
        int d_mouseX, d_mouseY, d_mouseButtons;
        QElapsedTimer d_clock;
        QString d_fault;
        QVector<quint32> d_palette;
        QFile d_disk;
        QByteArray d_command, d_tx, d_rx;
        int d_diskState, d_rxCount;
        quint32 d_blockAddress;
        bool d_selected;
        bool d_dirty;
        QQueue<int> d_mouseTransitions;
        int d_shownButtons;
        qint64 d_shownSince;
    };
}
#endif
