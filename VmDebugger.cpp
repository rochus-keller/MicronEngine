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

#include "VmDebugger.h"
#include "Runner.h"
using namespace Dbg;

VmDebugger::VmDebugger(Meng::Runner* runner, QObject* parent): Dap::DebuggerBase(parent), d_runner(runner), d_open(false)
{
    connect(runner,SIGNAL(message(QJsonObject)),this,SLOT(handleIncomingMessage(QJsonObject)));
}

bool VmDebugger::open(const QString& image, const QString& arguments, const QString& workingDir, bool stopAtEntry)
{
    m_pendingResponses.clear();
    m_sequence = 1;

    QString error;
    if( !d_runner->prepare(image,arguments,workingDir,true,&error) )
    {
        emit sigError(error);
        return false;
    }

    d_open = true;
    const QJsonObject initialized = sendAndWait("initialize");
    if( !initialized.value("success").toBool() )
    {
        close();
        return false;
    }

    m_capabilities = initialized.value("body").toObject();
    QJsonObject args;
    args.insert("stopAtEntry",stopAtEntry);

    const QJsonObject launched = sendAndWait("launch",args);
    if( !launched.value("success").toBool() )
    {
        emit sigError(launched.value("message").toString("Cannot launch VM"));
        close();
        return false;
    }

    foreach( const QString& file, m_breakpoints.keys() )
        syncBreakpoints(file);

    const QJsonObject configured = sendAndWait("configurationDone");
    if( !configured.value("success").toBool() )
    {
        close();
        return false;
    }
    return true;
}

bool VmDebugger::isOpen() const
{
    return d_open && d_runner->isOpen();
}

void VmDebugger::close()
{
    if( d_open )
    {
        d_open = false;
        d_runner->stop();
    }
}

void VmDebugger::transmitRequest(const QJsonObject& request)
{
    d_runner->request(request);
}
