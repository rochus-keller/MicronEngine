#ifndef DBG_VMDEBUGGER_H
#define DBG_VMDEBUGGER_H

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

#include <LeanDap/DapDebuggerBase.h>

namespace Meng {
    class Runner;
}

namespace Dbg
{
    class VmDebugger : public Dap::DebuggerBase
    {
        Q_OBJECT
    public:
        explicit VmDebugger(Meng::Runner* runner, QObject* parent = 0);

        bool open(const QString& image, const QString& arguments, const QString& workingDir, bool stopAtEntry);
        bool isOpen() const;
        void close();

    protected:
        void transmitRequest(const QJsonObject& request);

    private:
        Meng::Runner* d_runner;
        bool d_open;
    };
}
#endif
