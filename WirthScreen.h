#ifndef LM_WIRTHSCREEN_H
#define LM_WIRTHSCREEN_H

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

#include <QWidget>
#include <QImage>

namespace Meng
{
    class WirthScreen : public QWidget
    {
        Q_OBJECT
    public:
        WirthScreen();

        void setFrame(const QImage& image);

    signals:
        void closed();
        void keyByte(int value);
        void mouseChanged(int x, int y, int buttons);

    protected:
        void paintEvent(QPaintEvent*);
        void keyPressEvent(QKeyEvent* event);
        void keyReleaseEvent(QKeyEvent* event);
        void mouseMoveEvent(QMouseEvent* event);
        void mousePressEvent(QMouseEvent* event);
        void mouseReleaseEvent(QMouseEvent* event);
        void closeEvent(QCloseEvent* event);
        void key(QKeyEvent* event, bool down);
        void mouse(QMouseEvent* event);

    private:
        QImage d_frame;
    };
}
#endif
