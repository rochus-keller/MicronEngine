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

#include "Rv32Cpu.h"
#include "WirthBoard.h"
#include "ElfImage.h"
#include <QTemporaryFile>
#include <QBitArray>
#include <QMap>
#include <cstring>
extern "C"
{
#include "rv32emu/riscv.h"
void* lmRvData(riscv_t* vm);
void lmRvSetIo(riscv_t* vm, const riscv_io_t* io);
void lmRvEcall(riscv_t* vm);
uint32_t lmRvCause(riscv_t* vm);
uint32_t lmRvFloat(riscv_t* vm, int i);
void lmRvSetFloat(riscv_t* vm, int i, uint32_t value);
void lmRvResume(riscv_t* vm);
void lmRvInvalidate(riscv_t* vm);
}
using namespace Lema;

struct Rv32Cpu::State
{
    vm_attr_t attr;
    WirthBoard* board;
    riscv_t* cpu;
    QByteArray path;
    StopCause cause;
    QBitArray codePages;
    QSet<quint32> breakpoints;
    QMap<quint32,quint32> patches;
    bool cached, dirty, yielded;
    quint64 revision;
    quint32 originalWord(quint32 address) const
    {
        QMap<quint32,quint32>::const_iterator it = patches.constFind(address);
        return it == patches.constEnd() ? board->readValue(address,4) : it.value();
    }
    static State* of(riscv_t* vm) { return reinterpret_cast<State*>(lmRvData(vm)); }
    static riscv_word_t fetch(riscv_t* vm, riscv_word_t address)
    {
        State* s = of(vm);
        if( (address & 3) || quint64(address) + 4 > s->board->ramSize() )
        {
            if( !s->cached )
                s->board->setFault("Instruction fetch outside RAM or misaligned");
            return 0;
        }
        if( s->cached )
            s->codePages.setBit(int(address >> 12));
        const quint32 value = s->board->readValue(address,4);
        if( value == 0 && !s->cached )
            s->board->setFault("Illegal zero instruction");
        return value;
    }
    static quint32 read(riscv_t* vm, quint32 address, int size)
    {
        State* s = of(vm);
        const quint32 value = s->board->readValue(address,size);
        if( s->board->hasFault() )
            rv_halt(vm);
        return value;
    }
    static void write(riscv_t* vm, quint32 address, quint32 value, int size)
    {
        State* s = of(vm);
        s->board->writeValue(address,value,size);
        if( s->board->hasFault() )
        {
            rv_halt(vm);
            return;
        }
        bool patched = false;
        if( !s->patches.isEmpty() && address < s->board->ramSize() )
        {
            for( quint32 word = address & ~quint32(3); quint64(word) < quint64(address) + size; word += 4 )
            {
                QMap<quint32,quint32>::iterator it = s->patches.find(word);
                if( it == s->patches.end() )
                    continue;
                for( int i = 0; i < size; i++ )
                    if( address + i >= word && address + i < word + 4 )
                    {
                        const int shift = int(address + i - word) * 8;
                        it.value() = (it.value() & ~(quint32(0xff) << shift)) |
                            (((value >> (i * 8)) & 0xff) << shift);
                    }
                s->board->writeValue(word,0x00100073,4);
                patched = true;
            }
        }
        if( !s->cached || address >= s->board->ramSize() )
            return;
        const int first = int(address >> 12);
        const int last = int((quint64(address) + size - 1) >> 12);
        for( int page = first; page <= last; page++ )
            if( patched || s->codePages.testBit(page) )
            {
                s->dirty = s->yielded = true;
                rv_set_pc(vm,rv_get_pc(vm) + 4);
                rv_halt(vm);
                break;
            }
    }
    static riscv_word_t readW(riscv_t* vm, riscv_word_t a) { return read(vm,a,4); }
    static riscv_half_t readS(riscv_t* vm, riscv_word_t a) { return read(vm,a,2); }
    static riscv_byte_t readB(riscv_t* vm, riscv_word_t a) { return read(vm,a,1); }
    static void writeW(riscv_t* vm, riscv_word_t a, riscv_word_t v) { write(vm,a,v,4); }
    static void writeS(riscv_t* vm, riscv_word_t a, riscv_half_t v) { write(vm,a,v,2); }
    static void writeB(riscv_t* vm, riscv_word_t a, riscv_byte_t v) { write(vm,a,v,1); }
    static void trap(riscv_t* vm)
    {
        of(vm)->cause = Cpu::Trap;
        of(vm)->board->setFault(QString("RV32 trap %1 at 0x%2").arg(lmRvCause(vm))
            .arg(rv_get_pc(vm),8,16,QChar('0')));
        rv_halt(vm);
    }
    static void ecall(riscv_t* vm)
    {
        of(vm)->cause = Cpu::Trap;
        of(vm)->board->setFault("Unhandled ECALL");
        rv_halt(vm);
    }
    static void unused(riscv_t*) {}
    static void ebreak(riscv_t* vm)
    {
        State* s = of(vm);
        WirthBoard* board = s->board;
        const quint32 pc = rv_get_pc(vm);
        if( s->patches.contains(pc) )
        {
            s->cause = Cpu::Breakpoint;
            rv_halt(vm);
            return;
        }
        if( pc < 4 || quint64(pc) + 8 > board->ramSize() ||
            s->originalWord(pc - 4) != 0x01f01013 ||
            s->originalWord(pc + 4) != 0x40705013 )
        {
            const quint32 prev = pc >= 4 ? s->originalWord(pc - 4) : 0;
            if( (prev & 0xfff) == 0x37 )
            {
                of(vm)->cause = Cpu::Halt;
                board->setFault(QString("HALT %1").arg(prev >> 12));
            }else
            {
                of(vm)->cause = Cpu::DebugBreak;
                rv_set_pc(vm,pc + 4);
            }
            rv_halt(vm);
            return;
        }
        const quint32 op = rv_get_reg(vm,10);
        const quint32 arg = rv_get_reg(vm,11);
        if( op == 3 )
        {
            const QByteArray text = board->readMemory(arg,1);
            if( text.isEmpty() )
                board->setFault("Invalid semihosting character address");
            else
                board->outputText(QString::fromLatin1(text));
        }else if( op == 4 )
        {
            const QByteArray text = board->readMemory(arg,0x100000);
            const int end = text.indexOf('\0');
            if( end < 0 )
                board->setFault("Unterminated semihosting string");
            else
                board->outputText(QString::fromUtf8(text.constData(),end));
        }else if( op == 0x18 )
        {
            of(vm)->cause = Cpu::Exit;
            rv_halt(vm);
        }else
            board->setFault("Unsupported semihosting operation");
        if( board->hasFault() )
            rv_halt(vm);
        rv_set_pc(vm,pc + 4);
    }
};

extern "C" void syscall_handler(riscv_t* vm)
{
    lmRvEcall(vm);
}

Rv32Cpu::Rv32Cpu(): d_state(0)
{
}

Rv32Cpu::~Rv32Cpu()
{
    close();
}

bool Rv32Cpu::open(WirthBoard* board, QString* error)
{
    close();
    QTemporaryFile file;
    if( !file.open() )
    {
        *error = file.errorString();
        return false;
    }
    QByteArray stub(88,0);
    stub.replace(0,7,QByteArray("\177ELF\1\1\1",7));
    stub[16] = 2;
    stub[18] = char(243);
    stub[20] = 1;
    stub.replace(24,4,ElfImage::word(0x1000));
    stub.replace(28,4,ElfImage::word(52));
    stub[40] = 52;
    stub[42] = 32;
    stub[44] = 1;
    stub.replace(52,4,ElfImage::word(1));
    stub.replace(56,4,ElfImage::word(84));
    stub.replace(60,4,ElfImage::word(0x1000));
    stub.replace(64,4,ElfImage::word(0x1000));
    stub.replace(68,4,ElfImage::word(4));
    stub.replace(72,4,ElfImage::word(4));
    stub.replace(76,4,ElfImage::word(7));
    stub.replace(80,4,ElfImage::word(4));
    stub.replace(84,4,ElfImage::word(0x13));
    if( file.write(stub) != stub.size() || !file.flush() )
    {
        *error = file.errorString();
        return false;
    }
    d_state = new State;
    std::memset(&d_state->attr,0,sizeof(vm_attr_t));
    d_state->board = board;
    d_state->cpu = 0;
    d_state->cause = NotStopped;
    d_state->cached = d_state->yielded = false;
    d_state->dirty = true;
    d_state->revision = board->memoryRevision();
    d_state->codePages.resize(int((quint64(board->ramSize()) + 4095) >> 12));
    d_state->path = QFile::encodeName(file.fileName());
    d_state->attr.mem_size = board->ramSize();
    d_state->attr.cycle_per_step = 1;
    d_state->attr.allow_misalign = true;
    d_state->attr.log_level = 4;
    d_state->attr.data.user.elf_program = d_state->path.data();
    d_state->cpu = rv_create(&d_state->attr);
    if( !d_state->cpu )
    {
        *error = "Cannot create RV32 interpreter";
        close();
        return false;
    }
    board->bindMemory(d_state->attr.mem->mem_base);
    std::memset(d_state->attr.mem->mem_base,0,board->ramSize());
    riscv_io_t io;
    std::memset(&io,0,sizeof(io));
    io.mem_ifetch = State::fetch;
    io.mem_read_w = State::readW;
    io.mem_read_s = State::readS;
    io.mem_read_b = State::readB;
    io.mem_write_w = State::writeW;
    io.mem_write_s = State::writeS;
    io.mem_write_b = State::writeB;
    io.on_ecall = State::ecall;
    io.on_ebreak = State::ebreak;
    io.on_trap = State::trap;
    io.on_memset = State::unused;
    io.on_memcpy = State::unused;
    lmRvSetIo(d_state->cpu,&io);
    return true;
}

void Rv32Cpu::close()
{
    if( d_state )
    {
        unpatchBreakpoints();
        d_state->board->unbindMemory();
        if( d_state->cpu )
            rv_delete(d_state->cpu);
        delete d_state;
        d_state = 0;
    }
}

bool Rv32Cpu::step(QString* error)
{
    if( !d_state || halted() )
    {
        *error = "CPU is not running";
        return false;
    }
    unpatchBreakpoints();
    prepare();
    d_state->dirty = true;
    rv_step_debug(d_state->cpu);
    return result(error);
}

void Rv32Cpu::prepare()
{
    if( d_state->cause == DebugBreak || d_state->cause == Breakpoint )
    {
        lmRvResume(d_state->cpu);
        d_state->cause = NotStopped;
    }
}

bool Rv32Cpu::run(int budget, QString* error)
{
    if( !d_state || halted() || budget <= 0 )
    {
        *error = "CPU is not running or the execution budget is invalid";
        return false;
    }
    prepare();
    if( !patchBreakpoints(error) )
        return false;
    if( d_state->dirty || d_state->revision != d_state->board->memoryRevision() )
    {
        lmRvInvalidate(d_state->cpu);
        d_state->codePages.fill(false);
        d_state->dirty = false;
        d_state->revision = d_state->board->memoryRevision();
    }
    d_state->attr.cycle_per_step = qMin(budget,20000);
    d_state->cached = true;
    rv_step(d_state->cpu);
    d_state->cached = false;
    if( d_state->yielded && !d_state->board->hasFault() )
    {
        d_state->yielded = false;
        lmRvResume(d_state->cpu);
    }
    const bool ok = result(error);
    if( !ok || d_state->cause != NotStopped || rv_has_halted(d_state->cpu) )
        unpatchBreakpoints();
    return ok;
}

void Rv32Cpu::setBreakpoints(const QSet<quint32>& addresses)
{
    if( !d_state || d_state->breakpoints == addresses )
        return;
    unpatchBreakpoints();
    d_state->breakpoints = addresses;
}

bool Rv32Cpu::patchBreakpoints(QString* error)
{
    foreach( quint32 address, d_state->breakpoints )
    {
        if( d_state->patches.contains(address) )
            continue;
        if( (address & 3) || quint64(address) + 4 > d_state->board->ramSize() )
        {
            *error = "Breakpoint address is outside RAM or misaligned";
            unpatchBreakpoints();
            return false;
        }
        const quint32 word = d_state->board->readValue(address,4);
        d_state->patches.insert(address,word);
        d_state->board->writeMemory(address,ElfImage::word(0x00100073));
    }
    return true;
}

void Rv32Cpu::unpatchBreakpoints()
{
    if( !d_state )
        return;
    QMap<quint32,quint32>::const_iterator it = d_state->patches.constBegin();
    for( ; it != d_state->patches.constEnd(); ++it )
        d_state->board->writeMemory(it.key(),ElfImage::word(it.value()));
    d_state->patches.clear();
}

bool Rv32Cpu::result(QString* error)
{
    if( d_state->board->hasFault() )
    {
        if( d_state->cause == NotStopped )
            d_state->cause = Trap;
        *error = d_state->board->fault();
        return false;
    }
    return true;
}

quint32 Rv32Cpu::pc() const
{
    return d_state ? rv_get_pc(d_state->cpu) : 0;
}

bool Rv32Cpu::setPc(quint32 value)
{
    return d_state && rv_set_pc(d_state->cpu,value);
}

bool Rv32Cpu::halted() const
{
    return !d_state || (rv_has_halted(d_state->cpu) && d_state->cause != DebugBreak &&
                       d_state->cause != Breakpoint);
}

QList<Register> Rv32Cpu::registers() const
{
    QList<Register> result;
    if( !d_state )
        return result;
    for( int i = 0; i < 66; i++ )
    {
        Register reg;
        reg.bits = 32;
        quint32 value;
        if( i < 32 )
        {
            reg.name = QString("x%1").arg(i);
            reg.dwarfNumber = i;
            value = rv_get_reg(d_state->cpu,i);
        }else if( i == 32 )
        {
            reg.name = "pc";
            value = pc();
        }else if( i < 65 )
        {
            reg.name = QString("f%1").arg(i - 33);
            reg.dwarfNumber = i - 1;
            value = lmRvFloat(d_state->cpu,i - 33);
        }else
        {
            reg.name = "fcsr";
            value = lmRvFloat(d_state->cpu,32);
        }
        reg.value = ElfImage::word(value);
        result.append(reg);
    }
    return result;
}

bool Rv32Cpu::setRegister(int index, const QByteArray& value)
{
    if( !d_state || value.size() != 4 || index < 0 || index >= 66 )
        return false;
    const quint32 word = ElfImage::read32(value,0);
    if( index == 32 )
        return setPc(word);
    if( index < 32 )
        rv_set_reg(d_state->cpu,index,word);
    else if( index < 65 )
        lmRvSetFloat(d_state->cpu,index - 33,word);
    else
        lmRvSetFloat(d_state->cpu,32,word);
    return true;
}

int Rv32Cpu::instructionSize(quint32) const
{
    return 4;
}

bool Rv32Cpu::callReturnAddress(quint32* address) const
{
    if( !d_state )
        return false;
    const QByteArray bytes = d_state->board->readMemory(pc(),4);
    if( bytes.size() != 4 )
        return false;
    const quint32 instruction = ElfImage::read32(bytes,0);
    const quint32 rd = (instruction >> 7) & 31;
    if( (rd == 1 || rd == 5) &&
        ((instruction & 0x7f) == 0x6f || (instruction & 0x707f) == 0x67) )
    {
        *address = pc() + instructionSize(pc());
        return true;
    }
    return false;
}

quint32 Rv32Cpu::stackPointer() const
{
    return d_state ? rv_get_reg(d_state->cpu,2) : 0;
}

Cpu::StopCause Rv32Cpu::stopCause() const
{
    return d_state ? d_state->cause : NotStopped;
}
