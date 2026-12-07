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

#include "WirthScreen.h"
#include <QPainter>
#include <QImage>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QCloseEvent>
using namespace Meng;

WirthScreen::WirthScreen()
{
    setWindowTitle("MicronEngine - Display");
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    setCursor(Qt::BlankCursor);
}

void WirthScreen::setFrame(const QImage& image)
{
    d_frame = image;
    if( size() != image.size() )
        setFixedSize(image.size());
    update();
}

void WirthScreen::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    painter.drawImage(0,0,d_frame);
}

void WirthScreen::key(QKeyEvent* event, bool down)
{
    if( !down && event->isAutoRepeat() )
        return;
    static const quint8 letters[] = {0x1c,0x32,0x21,0x23,0x24,0x2b,0x34,0x33,0x43,0x3b,0x42,0x4b,0x3a,
        0x31,0x44,0x4d,0x15,0x2d,0x1b,0x2c,0x3c,0x2a,0x1d,0x22,0x35,0x1a};
    static const quint8 digits[] = {0x45,0x16,0x1e,0x26,0x25,0x2e,0x36,0x3d,0x3e,0x46};
    static const quint8 functions[] = {5,6,4,12,3,11,0x83,10,1,9,0x78,7};
    int code = 0;
    bool extended = false;
    const int key = event->key();
    if( key >= Qt::Key_A && key <= Qt::Key_Z )
        code = letters[key - Qt::Key_A];
    else if( key >= Qt::Key_0 && key <= Qt::Key_9 )
        code = digits[key - Qt::Key_0];
    else if( key >= Qt::Key_F1 && key <= Qt::Key_F12 )
        code = functions[key - Qt::Key_F1];
    else
    {
        switch( key )
        {
        case Qt::Key_Return:
        case Qt::Key_Enter:
            code = 0x5a; break;
        case Qt::Key_Space:
            code = 0x29; break;
        case Qt::Key_Escape:
            code = 0x76; break;
        case Qt::Key_Tab:
            code = 0x0d; break;
        case Qt::Key_Backspace:
            code = 0x66; break;
        case Qt::Key_Control:
            code = 0x14; break;
        case Qt::Key_Shift:
            code = 0x12; break;
        case Qt::Key_Alt:
            code = 0x11; break;
        case Qt::Key_CapsLock:
            code = 0x58; break;
        case Qt::Key_Exclam:
            code = 0x16; break;
        case Qt::Key_At:
            code = 0x1e; break;
        case Qt::Key_NumberSign:
            code = 0x26; break;
        case Qt::Key_Dollar:
            code = 0x25; break;
        case Qt::Key_Percent:
            code = 0x2e; break;
        case Qt::Key_AsciiCircum:
            code = 0x36; break;
        case Qt::Key_Ampersand:
            code = 0x3d; break;
        case Qt::Key_Asterisk:
            code = 0x3e; break;
        case Qt::Key_ParenLeft:
            code = 0x46; break;
        case Qt::Key_ParenRight:
            code = 0x45; break;
        case Qt::Key_Minus:
        case Qt::Key_Underscore:
            code = 0x4e; break;
        case Qt::Key_Equal:
        case Qt::Key_Plus:
            code = 0x55; break;
        case Qt::Key_BracketLeft:
        case Qt::Key_BraceLeft:
            code = 0x54; break;
        case Qt::Key_BracketRight:
        case Qt::Key_BraceRight:
            code = 0x5b; break;
        case Qt::Key_Backslash:
        case Qt::Key_Bar:
            code = 0x5d; break;
        case Qt::Key_Semicolon:
        case Qt::Key_Colon:
            code = 0x4c; break;
        case Qt::Key_Apostrophe:
        case Qt::Key_QuoteDbl:
            code = 0x52; break;
        case Qt::Key_Comma:
        case Qt::Key_Less:
            code = 0x41; break;
        case Qt::Key_Period:
        case Qt::Key_Greater:
            code = 0x49; break;
        case Qt::Key_Slash:
        case Qt::Key_Question:
            code = 0x4a; break;
        case Qt::Key_QuoteLeft:
        case Qt::Key_AsciiTilde:
            code = 0x0e; break;
        case Qt::Key_Left:
            code = 0x6b; extended = true; break;
        case Qt::Key_Right:
            code = 0x74; extended = true; break;
        case Qt::Key_Up:
            code = 0x75; extended = true; break;
        case Qt::Key_Down:
            code = 0x72; extended = true; break;
        case Qt::Key_Home:
            code = 0x6c; extended = true; break;
        case Qt::Key_End:
            code = 0x69; extended = true; break;
        case Qt::Key_PageUp:
            code = 0x7d; extended = true; break;
        case Qt::Key_PageDown:
            code = 0x7a; extended = true; break;
        case Qt::Key_Insert:
            code = 0x70; extended = true; break;
        case Qt::Key_Delete:
            code = 0x71; extended = true; break;
        default:
            break;
        }
    }
    if( code )
    {
        if( extended )
            emit keyByte(0xe0);
        if( !down )
            emit keyByte(0xf0);
        emit keyByte(code);
        event->accept();
    }else
        event->ignore();
}

void WirthScreen::keyPressEvent(QKeyEvent* event)
{
    key(event,true);
}

void WirthScreen::keyReleaseEvent(QKeyEvent* event)
{
    key(event,false);
}

void WirthScreen::mouse(QMouseEvent* event)
{
    const Qt::MouseButtons buttons = event->buttons();
    const int bits = (buttons & Qt::LeftButton ? 4 : 0) |
        (buttons & Qt::MiddleButton ? 2 : 0) | (buttons & Qt::RightButton ? 1 : 0);
    emit mouseChanged(event->x(),event->y(),bits);
    event->accept();
}

void WirthScreen::mouseMoveEvent(QMouseEvent* event)
{
    mouse(event);
}

void WirthScreen::mousePressEvent(QMouseEvent* event)
{
    mouse(event);
}

void WirthScreen::mouseReleaseEvent(QMouseEvent* event)
{
    mouse(event);
}

void WirthScreen::closeEvent(QCloseEvent* event)
{
    event->accept();
    emit closed();
}
