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

#include "rv32emu/riscv_private.h"

void reset_rv_run_state(void);

void lmRvResume(riscv_t* vm)
{
    vm->halt = false;
    reset_rv_run_state();
}

void lmRvInvalidate(riscv_t* vm)
{
    block_map_clear(vm);
    reset_rv_run_state();
}

void* lmRvData(riscv_t* vm)
{
    return vm->data;
}

void lmRvSetIo(riscv_t* vm, const riscv_io_t* io)
{
    memcpy(&vm->io,io,sizeof(*io));
}

void lmRvEcall(riscv_t* vm)
{
    vm->io.on_ecall(vm);
}

uint32_t lmRvCause(riscv_t* vm)
{
    return vm->csr_mcause;
}

uint32_t lmRvFloat(riscv_t* vm, int i)
{
    return i == 32 ? vm->csr_fcsr : vm->F[i].v;
}

void lmRvSetFloat(riscv_t* vm, int i, uint32_t value)
{
    if( i == 32 )
        vm->csr_fcsr = value & 0xff;
    else
        vm->F[i].v = value;
}
