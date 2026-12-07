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

#include "DapServer.h"
#include <QJsonArray>
#include <QFileInfo>
#include <climits>
using namespace Dbg;
using namespace Meng;

static QJsonObject item(const char* name, const QJsonValue& value)
{
    QJsonObject result;
    result.insert(name,value);
    return result;
}

static QString hexValue(const QByteArray& bytes)
{
    QByteArray reversed;
    for( int i = bytes.size() - 1; i >= 0; i-- )
        reversed.append(bytes[i]);

    return "0x" + QString::fromLatin1(reversed.toHex());
}

static QString addressText(quint32 address)
{
    return QString("0x%1").arg(address,8,16,QChar('0'));
}

static bool addressValue(const QJsonObject& args, const char* name, quint32* value)
{
    const QJsonValue v = args.value(name);
    bool ok = false;
    quint64 address;
    if( v.isDouble() )
    {
        const double number = v.toDouble();
        if( number < 0 || number > 4294967295.0 || number != quint32(number) )
            return false;

        address = quint32(number);
        ok = true;
    }else
        address = v.toString().toULongLong(&ok,0);

    if( !ok || address > 0xffffffffu )
        return false;

    *value = quint32(address);
    return true;
}

DapServer::DapServer(QObject* parent): QObject(parent),
    d_session(this), d_sequence(1),
    d_stopAtEntry(true), d_initialized(false), d_configured(false), d_launchOptions(false), d_frameBase(1), d_nextFrame(1),
    d_nextVariable(2)
{
    connect(&d_session,SIGNAL(stopped(QString,QString)),this,SLOT(stopped(QString,QString)));
    connect(&d_session,SIGNAL(exited(int)),this,SLOT(exited(int)));
    connect(d_session.board(),SIGNAL(output(QString)),this,SLOT(output(QString)));
}

void DapServer::setLaunchOptions(const Options& options)
{
    d_options = options;
    d_launchOptions = true;
}

bool DapServer::open(const Options& options, QString* error)
{
    d_frames.clear();
    d_variables.clear();
    d_options = options;
    if( !d_session.open(options,error) )
        return false;

    emit targetOpened();
    return true;
}

void DapServer::response(const QJsonObject& request, const QJsonObject& body, const QString& error)
{
    QJsonObject result;
    result.insert("seq",d_sequence++);
    result.insert("type","response");
    result.insert("request_seq",request.value("seq"));
    result.insert("command",request.value("command"));
    result.insert("success",error.isEmpty());
    if( error.isEmpty() )
        result.insert("body",body);
    else
        result.insert("message",error);
    emit message(result);
}

void DapServer::event(const QString& name, const QJsonObject& body)
{
    QJsonObject result;
    result.insert("seq",d_sequence++);
    result.insert("type","event");
    result.insert("event",name);
    result.insert("body",body);
     emit message(result);
}

void DapServer::refreshFrames()
{
    d_variables.clear();
    d_frames = d_session.frames();
    d_frameBase = d_nextFrame;
    d_nextFrame += qMax(1,d_frames.size());
}

int DapServer::addHandle(const VariableHandle& handle)
{
    if( d_variables.size() >= 65536 || d_nextVariable == INT_MAX )
        return 0;

    const int reference = d_nextVariable++;
    d_variables.insert(reference,handle);
    return reference;
}

QJsonObject DapServer::variableObject(const DebugInfo::Value& value, int frame)
{
    QJsonObject result = item("name",value.name);
    result.insert("value",value.text);
    result.insert("type",value.type);

    int reference = 0;
    if( value.expandable )
    {
        VariableHandle handle(VariableHandle::Children,frame);
        handle.parent = value;
        reference = addHandle(handle);
    }

    result.insert("variablesReference",reference);
    if( value.indexedCount > 0 )
       result.insert("indexedVariables",value.indexedCount);

    if( value.hasAddress )
        result.insert("memoryReference",addressText(value.address));

    if( !value.writable )
    {
        QJsonArray attributes;
        attributes.append("readOnly");
        result.insert("presentationHint",item("attributes",attributes));
    }
    return result;
}

QList<DebugInfo::Value> DapServer::values(const VariableHandle& handle, int start, int count) const
{
    QList<DebugInfo::Value> result;
    if( handle.frame < 0 || handle.frame >= d_frames.size() || start < 0 )
        return result;

    const DebugInfo& info = d_session.debugInfo();
    const Unwinder::Frame& frame = d_frames[handle.frame];

    if( handle.kind == VariableHandle::Children )
        return info.children(handle.parent,d_session.board(),start,count);

    if( handle.kind == VariableHandle::Locals )
        result = info.locals(frame,d_session.board());
    else if( handle.kind == VariableHandle::Globals )
        result = info.globals(frame,d_session.board());
    else
    {
        foreach( const Register& reg, d_session.cpu()->registers() )
        {
            if( !frame.registers.contains(reg.dwarfNumber) && reg.name != "pc" )
                continue;
            DebugInfo::Value value;
            value.name = reg.name;
            value.type = QString("uint%1").arg(reg.bits);
            value.bytes = ElfImage::word(reg.name == "pc" ? frame.pc : quint32(frame.registers.value(reg.dwarfNumber)));
            value.text = hexValue(value.bytes);
            result.append(value);
        }
    }
    return result.mid(start,qMin(count,4096));
}

void DapServer::stopped(const QString& reason, const QString& text)
{
    refreshFrames();
    QJsonObject body = item("reason",reason);
    body.insert("threadId",1);
    body.insert("allThreadsStopped",true);
    body.insert("leanMachineStopReason",d_session.stopReason() == Session::HaltStop ?
                    "halt" :
                d_session.stopReason() == Session::TrapStop ? "trap" : reason);
    if( !text.isEmpty() )
    {
        body.insert("description",text);
        body.insert("text",text);
        QJsonObject message = item("category","stderr");
        message.insert("output",text + '\n');
        event("output",message);
    }
    event("stopped",body);
}

void DapServer::exited(int code)
{
    event("exited",item("exitCode",code));
    event("terminated");
}

void DapServer::output(const QString& text)
{
    QJsonObject body = item("category","stdout");
    body.insert("output",text);
    event("output",body);
}

void DapServer::syncBreakpoints()
{
    QSet<quint32> addresses = d_instructionBreakpoints;
    QMap<QString,QSet<quint32> >::const_iterator i = d_sourceBreakpoints.constBegin();
    for( ; i != d_sourceBreakpoints.constEnd(); ++i )
          addresses.unite(i.value());
    d_session.setBreakpoints(addresses);
}

void DapServer::request(const QJsonObject& req)
{
    if( req.value("type").toString() != "request" )
        return;

    const QString command = req.value("command").toString();
    const QJsonObject args = req.value("arguments").toObject();

    QJsonObject body;
    QString error;
    if( command == "initialize" )
    {
        if( d_initialized )
        {
            response(req,body,"Already initialized");
            return;
        }
        d_initialized = true;
        body.insert("supportsConfigurationDoneRequest",true);
        body.insert("supportsInstructionBreakpoints",true);
        body.insert("supportsReadMemoryRequest",true);
        body.insert("supportsWriteMemoryRequest",true);
        body.insert("supportsSetVariable",true);
        body.insert("supportsRestartRequest",true);
        body.insert("supportsEvaluateForHovers",true);
        body.insert("supportsSteppingGranularity",true);
        body.insert("supportsTerminateRequest",true);
        response(req,body);
        return;
    }

    if( !d_initialized )
    {
        response(req,body,"initialize must precede other requests");
        return;
    }

    if( command == "disconnect" || command == "terminate" )
    {
        d_session.close();
        response(req);
        event("terminated");
        emit targetClosed();
        return;
    }

    if( command == "launch" )
    {
        if( d_session.isOpen() )
        {
            response(req,body,"A target is already open");
            return;
        }
        Options options = d_options;
        if( !d_launchOptions )
        {
            options = Options();
            QStringList values;
            const QJsonArray array = args.value("args").toArray();
            for( int i = 0; i < array.size(); i++ )
                values.append(array[i].toString());
            options.image = args.value("program").toString();
            if( options.parse(values,&error) && options.image.isEmpty() )
                 error = "launch requires program";
        }
        if( error.isEmpty() )
        {
            d_options = options;
            if( !open(options,&error) )
                d_session.close();
            else
            {
                d_stopAtEntry =  args.value("stopAtEntry").toBool(true);
                d_configured = false;
                d_instructionBreakpoints.clear();
                d_sourceBreakpoints.clear();
            }
        }
        response(req,body,error);
        if( error.isEmpty() )
            event("initialized");
        return;
    }

    if( !d_session.isOpen() )
    {
        response(req,body,"No target is open");
        return;
    }

    if( command == "configurationDone" )
    {
        if( d_configured )
            error = "Target already configured";
        else
        {
            d_configured = true;
            if( !d_stopAtEntry )
                d_session.resume(&error);
        }
        response(req,body,error);
        if( error.isEmpty() && d_stopAtEntry )
            stopped("entry",QString());
        return;
    }

    if( command == "threads" )
    {
        QJsonObject thread = item("id",1);
        thread.insert("name","RV32 CPU");

        QJsonArray threads;
        threads.append(thread);
        body.insert("threads",threads);
        response(req,body);

        return;
    }

    if( command == "setExceptionBreakpoints" )
    {
        body.insert("breakpoints",QJsonArray());
        response(req,body);
        return;
    }

    if( command == "setBreakpoints" ||  command == "setInstructionBreakpoints" )
    {
        QSet<quint32> addresses;
        QJsonArray result;
        const QJsonArray requested = args.value("breakpoints").toArray();
        const QString path = args.value("source").toObject().value("path").toString();
        for( int i = 0; i < requested.size(); i++ )
        {
            const QJsonObject bp = requested[i].toObject();
            QList<quint32> candidates;
            QString message;
            if( bp.contains("condition") || bp.contains("hitCondition") || bp.contains("logMessage") )
                message  = "Conditional breakpoints and logpoints are not supported";
            else if( command == "setInstructionBreakpoints" )
            {
                quint32 address = 0;
                if( addressValue(bp,"instructionReference",&address) )
                {
                    const double offset = bp.value("offset").toDouble(0);
                    const double total = double(address) + offset;
                    if( total >= 0 && total <= 4294967295.0 && total == quint32(total) )
                    {
                        address = quint32(total);
                        if( !(address & 3) && quint64(address) + 4 <= d_session.board()->ramSize() )
                            candidates.append(address);
                    }
                }
                if( candidates.isEmpty() )
                     message = "Invalid instruction address";
            }else
            {
                candidates = d_session.sources().addresses(path,bp.value("line").toInt());
                if( candidates.isEmpty() )
                    message = "No executable DWARF line at this location";
            }
            QJsonObject entry = item("id",i + 1);
            entry.insert("verified",!candidates.isEmpty());
            if( !message.isEmpty() )
                entry.insert("message",message);
            if( bp.contains("line") )
                entry.insert("line",bp.value("line"));
            foreach( quint32 address, candidates )
                addresses.insert(address);
            if( !candidates.isEmpty() )
                entry.insert("instructionReference",addressText(candidates.first()));
            result.append(entry);
        }
        if( command == "setInstructionBreakpoints" )
            d_instructionBreakpoints = addresses;
        else
            d_sourceBreakpoints.insert(path,addresses);
        syncBreakpoints();
        body.insert("breakpoints",result);
        response(req,body);
        return;
    }

    if( command == "restart" )
    {
        const QSet<quint32> instructions = d_instructionBreakpoints;
        if( open(d_options,&error) )
        {
            d_instructionBreakpoints = instructions;
            syncBreakpoints();
        }else
            d_session.close();
        response(req,body,error);
        if( error.isEmpty() )
            stopped("entry",QString());
        return;
    }

    if( command == "continue" )
    {
        if( !d_configured )
            error = "configurationDone is required before execution";
        else
            d_session.resume(&error);
        body.insert("allThreadsContinued",true);
        response(req,body,error);
        if( error.isEmpty() )
        {
            QJsonObject resumed = item("threadId",1);
            resumed.insert("allThreadsContinued",true);
            event("continued",resumed);
        }
        return;
    }

    if( command == "pause" )
    {
        const bool running = d_session.running();
        response(req,body,running ? QString() : QString("Target is already stopped"));
        if( running )
            d_session.pause();
        return;
    }

    if( d_session.running() )
    {
        response(req,body,"Pause the target before inspection or stepping");
        return;
    }

    if( command == "stepIn" || command == "next" )
    {
        if( !d_configured )
            error = "configurationDone is required before execution";
        else if( d_session.cpu()->halted()  || d_session.board()->hasFault() )
            error = "Reset the target after a fatal stop";
        response(req,body,error);

        if( error.isEmpty() )
        {
            if( !d_session.step(&error,args.value("granularity").toString() != "instruction",command == "next") )
                stopped("exception",error);
            if( d_session.running() )
            {
                QJsonObject resumed = item("threadId",1);
                resumed.insert("allThreadsContinued",true);
                event("continued",resumed);
            }
        }
        return;
    }

    if( command == "stepOut" )
    {
        if( !d_configured )
            error = "configurationDone is required before execution";
        else
            d_session.stepOut(&error);
        response(req,body,error);
        if( error.isEmpty() )
        {
            QJsonObject resumed = item("threadId",1);
            resumed.insert("allThreadsContinued",true);
            event("continued",resumed);
        }
        return;
    }

    Cpu* cpu = d_session.cpu();
    if( command == "stackTrace" )
    {
        QJsonArray frames;
        const int start = qMax(0,args.value("startFrame").toInt());
        const int levels = args.value("levels").toInt();
        for( int i = start; i < d_frames.size() && (levels <= 0 || i - start < levels); i++ )
        {
            const Unwinder::Frame& value = d_frames[i];
            const SourceMap::Row location = d_session.sources().at(value.location);
            QJsonObject frame = item("id",d_frameBase + i);
            QString name = d_session.debugInfo().procedureName(value.location);
            if( name.isEmpty() )
                name = d_session.image().symbol(value.location);

            frame.insert("name",name.isEmpty() ? addressText(value.pc) : name);
            frame.insert("line",location.line);
            frame.insert("column",location.line > 0 ? 1 : 0);
            frame.insert("instructionPointerReference",addressText(value.pc));
            if( !value.error.isEmpty() )
                frame.insert("leanMachineUnwindError",value.error);
            if( !location.file.isEmpty() )
            {
                QJsonObject source = item("name",QFileInfo(location.file).fileName());
                source.insert("path",location.file);
                frame.insert("source",source);
            }
            frames.append(frame);
        }
        body.insert("stackFrames",frames);
        body.insert("totalFrames",d_frames.size());

    }else if( command == "scopes" )
    {
        const int frame = args.value("frameId").toInt() - d_frameBase;
        QJsonArray scopes;
        if( frame < 0 || frame >= d_frames.size() )
            error = "Invalid or expired frame";
        else
        {
            const char* names[] = {"Locals","Globals","Registers"};
            for( int i = 0; i < 3; i++ )
            {
                const VariableHandle::Kind kind = i == 0 ? VariableHandle::Locals :
                    i == 1 ? VariableHandle::Globals : VariableHandle::SavedRegisters;
                QJsonObject scope = item("name",names[i]);
                scope.insert("presentationHint",i == 0 ?
                                 "locals" : i == 2 ? "registers" : "globals");
                scope.insert("variablesReference",i == 2 && frame == 0 ?
                                 1 : addHandle(VariableHandle(kind,frame)));
                scope.insert("expensive",i == 1);
                scopes.append(scope);
            }
        }
        body.insert("scopes",scopes);

    }else if( command == "variables" )
    {
        QJsonArray variables;
        const int reference = args.value("variablesReference").toInt();
        if( reference == 1 )
        {
            const QList<Register> registers = cpu->registers();
            const int start = qMax(0,args.value("start").toInt());
            const int count = args.value("count").toInt();
            for( int i = start; i < registers.size() && (count <= 0 || i - start < count); i++ )
            {
                QJsonObject var = item("name",registers[i].name);
                var.insert("value",hexValue(registers[i].value));
                var.insert("type",QString("uint%1").arg(registers[i].bits));
                var.insert("variablesReference",0);
                variables.append(var);
            }
        }else if( d_variables.contains(reference) )
        {
            const VariableHandle handle = d_variables.value(reference);
            const int start = qMax(0,args.value("start").toInt());
            const int count = args.value("count").toInt();
            const QList<DebugInfo::Value> list = values(handle,start,count > 0 ? count : 4096);
            foreach( const DebugInfo::Value& value, list )
                variables.append(variableObject(value,handle.frame));
        }else
            error = "Invalid or expired variables reference";

        body.insert("variables",variables);
    }else if( command == "evaluate" || command == "setVariable" )
    {
        const int reference = args.value("variablesReference").toInt();
        const QString name = args.value(command == "evaluate" ? "expression" : "name").toString().trimmed();
        bool found = false;
        if( command == "setVariable" && reference != 1 )
        {
            if( !d_variables.contains(reference) )
                error = "Invalid or expired variables reference";
            else
            {
                const VariableHandle handle = d_variables.value(reference);
                int start = 0;
                int count = 4096;
                if( handle.kind == VariableHandle::Children && handle.parent.indexedCount > 0 )
                {
                    bool ok = false;
                    if( name.startsWith('[') && name.endsWith(']') )
                        start = name.mid(1,name.size() - 2).toInt(&ok);
                    if( !ok || start < 0 )
                        start = handle.parent.indexedCount;
                    count = 1;
                }
                const QList<DebugInfo::Value> list = values(handle,start,count);
                foreach( const DebugInfo::Value& value, list )
                {
                    if( value.name == name )
                    {
                        found = true;
                        if( d_session.debugInfo().assign(value,args.value("value").toString(), d_session.board(),&error) )
                        {
                            refreshFrames();
                            const QList<DebugInfo::Value> updated = values(handle,start,count);
                            foreach( const DebugInfo::Value& current, updated )
                                if( current.name == name )
                                    body = variableObject(current,handle.frame);
                        }
                        break;
                    }
                }
            }
            if( !found && error.isEmpty() )
                error = "Unknown variable in this scope";
            response(req,body,error);
            return;
        }

        const int frame = args.contains("frameId") ? args.value("frameId").toInt() - d_frameBase : 0;
        if( command == "evaluate" && (frame < 0 || frame >= d_frames.size()) )
        {
            response(req,body,"Invalid or expired frame");
            return;
        }

        if( command == "evaluate" )
        {
            const DebugInfo::Value value = d_session.debugInfo().evaluate(name,d_frames[frame],d_session.board());
            if( value.error.isEmpty() )
            {
                body = variableObject(value,frame);
                body.insert("result",value.text);
                response(req,body);
                return;
            }
            error = value.error;
        }

        const QList<Register> registers = cpu->registers();
        for( int i = 0; i < registers.size(); i++ )
        {
            if( registers[i].name == name || "$" + registers[i].name == name )
            {
                error.clear();
                if( command == "setVariable" )
                {
                    quint32 value = 0;
                    if( args.value("variablesReference").toInt() != 1 ||
                        !addressValue(args,"value",&value) || !cpu->setRegister(i,ElfImage::word(value)) )
                        error = "Invalid register value or scope";
                    else
                        refreshFrames();
                }

                Register reg = cpu->registers()[i];
                if( command == "evaluate" && frame > 0 )
                {
                    if( reg.name == "pc" )
                        reg.value = ElfImage::word(d_frames[frame].pc);
                    else if( d_frames[frame].registers.contains(reg.dwarfNumber) )
                        reg.value = ElfImage::word(quint32(d_frames[frame].registers.value(reg.dwarfNumber)));
                    else
                        error = "Register is unavailable in the selected frame";
                }
                body.insert(command == "evaluate" ? "result" : "value",hexValue(reg.value));
                body.insert("type",QString("uint%1").arg(reg.bits));
                body.insert("variablesReference",0);
                found = true;
                break;
            }
        }

        if( !found && error.isEmpty() )
            error = "Unknown variable or register";
    }else if( command == "readMemory" || command == "writeMemory" )
    {
        quint32 address = 0;
        if( !addressValue(args,"memoryReference",&address) )
            error = "Invalid memory reference";

        const double position = double(address) + args.value("offset").toDouble();
        if( position < 0 || position > 4294967295.0 || position != quint32(position) )
            error = "Invalid memory offset";
        if( error.isEmpty() )
        {
            address = quint32(position);
            if( command == "readMemory" )
            {
                const int count = args.value("count").toInt(-1);
                if( count < 0 || count > 0x100000 )
                    error = "Memory read must be between 0 and 1 MB";
                else
                {
                    const QByteArray bytes = d_session.board()->readMemory(address,count);
                    body.insert("address",addressText(address));
                    body.insert("data",QString::fromLatin1(bytes.toBase64()));
                    body.insert("unreadableBytes",count - bytes.size());
                }
            }else
            {
                const QByteArray encoded = args.value("data").toString().toLatin1();
                const QByteArray bytes = QByteArray::fromBase64(encoded);
                if( encoded.size() > 0x160000 || bytes.toBase64() != encoded ||
                    !d_session.board()->writeMemory(address,bytes) )
                    error = "Invalid data or write outside RAM; device writes are not allowed";
                else
                {
                    body.insert("offset",0);
                    body.insert("bytesWritten",bytes.size());
                    refreshFrames();
                }
            }
        }
    }else if( command == "leanMachine/target" )
    {
        body.insert("version",1);
        body.insert("architecture","rv32imaf");
        body.insert("addressBits",32);
        body.insert("byteOrder","little");
        body.insert("ramSize",double(d_session.board()->ramSize()));
        body.insert("wirthDisplayBase",addressText(d_session.board()->displayBase()));
        body.insert("screenBase",addressText(d_session.board()->screenBase()));
        body.insert("screenLength",double(d_session.board()->screenLength()));
        body.insert("width",d_session.board()->width());
        body.insert("height",d_session.board()->height());
        body.insert("bytesPerPixel",d_session.board()->bytesPerPixel());

        QJsonArray registers;
        foreach( const Register& reg, cpu->registers() )
        {
            QJsonObject entry = item("name",reg.name);
            entry.insert("bits",reg.bits);
            registers.append(entry);
        }
        body.insert("registers",registers);

    }else if( command == "exceptionInfo" )
    {
        body.insert("exceptionId",d_session.stopReason() == Session::HaltStop ? "HALT" : "RV32 trap");
        body.insert("description",d_session.board()->fault());
        body.insert("breakMode","always");
    }else
        error = "Unsupported request: " + command;
    response(req,body,error);
}
