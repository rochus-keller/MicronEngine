#ifndef LM_DAPSERVER_H
#define LM_DAPSERVER_H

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

#include "Session.h"
#include <QJsonObject>
#include <QMap>

namespace Dbg
{
    class DapServer : public QObject
    {
        Q_OBJECT
    public:
        explicit DapServer(QObject* parent = 0);

        void setLaunchOptions(const Meng::Options& options);
        bool open(const Meng::Options& options, QString* error);
        Meng::Session* session() { return &d_session; }

    signals:
        void message(const QJsonObject& value);
        void targetOpened();
        void targetClosed();

    public slots:
        void request(const QJsonObject& request);
    private slots:
        void stopped(const QString& reason, const QString& text);
        void exited(int code);
        void output(const QString& text);

    protected:
        void response(const QJsonObject& request, const QJsonObject& body = QJsonObject(),
                      const QString& error = QString());
        void event(const QString& name, const QJsonObject& body = QJsonObject());
        void syncBreakpoints();
        void refreshFrames();

    protected:
        struct VariableHandle
        {
            enum Kind { Locals, Globals, Children, SavedRegisters };
            Kind kind;
            int frame;
            DebugInfo::Value parent;
            VariableHandle(Kind k = Locals, int f = 0): kind(k), frame(f) {}
        };

        int addHandle(const VariableHandle& handle);
        QJsonObject variableObject(const DebugInfo::Value& value, int frame);
        QList<DebugInfo::Value> values(const VariableHandle& handle, int start = 0, int count = 4096) const;

    private:
        Meng::Session d_session;
        int d_sequence;
        bool d_stopAtEntry, d_initialized, d_configured, d_launchOptions;
        QSet<quint32> d_instructionBreakpoints;
        QMap<QString,QSet<quint32> > d_sourceBreakpoints;
        Meng::Options d_options;
        QList<Unwinder::Frame> d_frames;
        int d_frameBase, d_nextFrame;
        QMap<int,VariableHandle> d_variables;
        int d_nextVariable;
    };
}

#endif
