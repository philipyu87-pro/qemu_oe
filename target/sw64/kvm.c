/*
 * SW64 implementation of KVM hooks
 *
 * Copyright (c) 2018 Lin Hainan
 *
 * This work is licensed under the terms of the GNU GPL, version 2 or later.
 * See the COPYING file in the top-level directory.
 *
 */

#include "qemu/osdep.h"
#include <sys/ioctl.h>

#include <linux/kvm.h>

#include "qemu/timer.h"
#include "qemu/error-report.h"
#include "sysemu/sysemu.h"
#include "sysemu/kvm.h"
#include "kvm_sw64.h"
#include "cpu.h"
#include "exec/memattrs.h"
#include "exec/address-spaces.h"
#include "hw/boards.h"
#include "hw/sw64/core.h"
#include "qemu/log.h"
#include "exec/exec-all.h"
#include "qapi/error.h"

unsigned long core3_init_pc = 0xfff0000000011100;
unsigned long core4_init_pc = 0xfff0000000011002;

const KVMCapabilityInfo kvm_arch_required_capabilities[] = {
    KVM_CAP_LAST_INFO
};

int kvm_sw64_vcpu_init(CPUState *cs)
{
    struct kvm_regs *regs;
    SW64CPU *cpu = SW64_CPU(cs);
    CPUSW64State *env = cpu_env(cs);
    regs = (struct kvm_regs *)cpu->k_regs;
    if (test_feature(env, SW64_FEATURE_CORE3))
        regs->c3_regs.pc = core3_init_pc;
    else if (test_feature(env, SW64_FEATURE_CORE4))
        regs->c4_regs.pc = core4_init_pc;
    return kvm_vcpu_ioctl(cs, KVM_SET_REGS, regs);
}

int kvm_arch_init(MachineState *ms, KVMState *s)
{
    kvm_async_interrupts_allowed = true;
    return 0;
}

void kvm_sw64_reset_vcpu(SW64CPU *cpu)
{
    struct kvm_regs *regs;
    CPUState *cs = CPU(cpu);
    CPUSW64State *env = cpu_env(cs);
    int ret, i, j;
    regs = (struct kvm_regs *)cpu->k_regs;
    if (test_feature(env, SW64_FEATURE_CORE3)) {
        for (i = 0; i < 27; i++) {
            regs->c3_regs.r[i] = 0;
        }
        for (i = 0; i < 124; i++) {
            regs->c3_regs.fp[i] = 0;
        }
        regs->c3_regs.fpcr = 0;
        regs->c3_regs.r16 = 0;
        regs->c3_regs.r17 = 0;
        regs->c3_regs.r18 = 0;

        regs->c3_regs.pc = core3_init_pc;
    } else if (test_feature(env, SW64_FEATURE_CORE4)) {
        for (i = 0; i < 30; i++) {
            regs->c4_regs.r[i] = 0;
        }
        for (i = 0; i < 30; i++) {
            for (j = 0; j < 4; j++) {
                regs->c4_regs.fpstate.fp[i].v[j] = 0;
            }
        }

        regs->c4_regs.fpstate.fpcr = 0;

        if (kvm_arch_vcpu_id(cs) == 0) {
            regs->c4_regs.r[16] = 0xDEED2024;
            regs->c4_regs.r[17] = dtb_start_c4;
        }
        regs->c4_regs.pc = core4_init_pc;
    }
    ret = kvm_vcpu_ioctl(cs, KVM_SET_REGS, regs);
    if (ret < 0) {
        fprintf(stderr, "kvm_sw64_vcpu_init failed: %s\n", strerror(-ret));
        abort();
    }

    ret = kvm_vcpu_ioctl(cs, KVM_SW64_VCPU_INIT, NULL);
    if (ret < 0) {
        fprintf(stderr, "kvm_sw64_vcpu_init failed: %s\n", strerror(-ret));
        abort();
    }
}

unsigned long kvm_arch_vcpu_id(CPUState *cpu)
{
    return cpu->cpu_index;
}

#include <pthread.h>
int kvm_arch_init_vcpu(CPUState *cs)
{
    int ret;
    ret = kvm_sw64_vcpu_init(cs);
    if (ret) {
        return ret;
    }
    return 0;
}

int kvm_arch_destroy_vcpu(CPUState *cs)
{
    return 0;
}

int kvm_arch_get_registers(CPUState *cs)
{
    int ret, i;
    SW64CPU *cpu = SW64_CPU(cs);
    CPUSW64State *env = &cpu->env;

    struct kvm_regs *regs;
    regs = (struct kvm_regs *)cpu->k_regs;
    ret = kvm_vcpu_ioctl(cs, KVM_GET_REGS, regs);
    if (ret < 0)
        return ret;

    ret = kvm_vcpu_ioctl(cs, KVM_SW64_GET_VCB, &cpu->k_vcb);
    if (ret < 0)
       return ret;

    if (test_feature(env, SW64_FEATURE_CORE3)) {
        for (i = 0; i < 16; i++)
            env->ir[i] = regs->c3_regs.r[i];

        for (i = 19; i < 29; i++)
            env->ir[i] = regs->c3_regs.r[i-3];

        env->ir[16] = regs->c3_regs.r16;
        env->ir[17] = regs->c3_regs.r17;
        env->ir[18] = regs->c3_regs.r18;

        env->ir[29] = regs->c3_regs.gp;
        env->pc = regs->c3_regs.pc;
        env->csr[C3_PTBR] = cpu->k_vcb[26];
        if (regs->c3_regs.ps >> 3)
            env->ir[30] = cpu->k_vcb[3];        //usp
        else
            env->ir[30] = cpu->k_vcb[2];        //ksp
    } else if (test_feature(env, SW64_FEATURE_CORE4)) {
        regs->c4_regs.r[30] =  cpu->k_vcb[44];
        for (i = 0; i < 30; i++) {
            env->ir[i] = regs->c4_regs.r[i];
        }
        env->ir[30] = cpu->k_vcb[44];
        env->pc = regs->c4_regs.pc;
        env->csr[C4_PTBR_USR] = cpu->k_vcb[27];
        env->csr[C4_PTBR_SYS] = cpu->k_vcb[28];
    }
    return 0;
}

int kvm_arch_put_registers(CPUState *cs, int level)
{
    int ret, i;
    SW64CPU *cpu = SW64_CPU(cs);
    struct kvm_regs *regs;
    CPUSW64State *env = &cpu->env;

    regs = (struct kvm_regs *)cpu->k_regs;

    if (level == KVM_PUT_RUNTIME_STATE) {
        if (test_feature(env, SW64_FEATURE_CORE3)) {
            for (i = 0; i < 16; i++)
                regs->c3_regs.r[i] = env->ir[i];

            for (i = 19; i < 29; i++)
                regs->c3_regs.r[i-3] = env->ir[i];

            regs->c3_regs.r16 = env->ir[16];
            regs->c3_regs.r17 = env->ir[17];
            regs->c3_regs.r18 = env->ir[18];

            regs->c3_regs.gp = env->ir[29];

            if (regs->c3_regs.ps >> 3)
                cpu->k_vcb[3] = env->ir[30];    //usp
            else
                cpu->k_vcb[2] = env->ir[30];    //ksp

            regs->c3_regs.pc = env->pc;
        } else if (test_feature(env, SW64_FEATURE_CORE4)) {
            for (i = 0; i < 30; i++) {
                regs->c4_regs.r[i] = env->ir[i];
            }
            cpu->k_vcb[44] = env->ir[30];

            /* Using for guest kernel debugging */
            if ((env->pc & 0x2) == 0) {
                env->pc |= 0x2;
            }
            regs->c4_regs.pc = env->pc;
        }
    }

    ret = kvm_vcpu_ioctl(cs, KVM_SET_REGS, regs);
    if (ret < 0)
        return ret;

    if (test_feature(env, SW64_FEATURE_CORE3)) {
        if (level >= KVM_PUT_RESET_STATE) {
            for (i = 0; i < K_VCB_NUM; i++) {
                cpu->k_vcb[i] = 0x0;
            }
            /* set guest interrupt off */
            cpu->k_vcb[24] = 0x1;
        }
    }

    if (test_feature(env, SW64_FEATURE_CORE4)) {
        if (level >= KVM_PUT_RESET_STATE) {
            for (i = 0; i < K_VCB_NUM; i++) {
                cpu->k_vcb[i] = 0x0;
            }
            /* set guest interrupt off */
            cpu->k_vcb[25] = 0x1;
        }
        /* Set initial value of CSR_ATC */
        cpu->k_vcb[50] = 0x3;
        /* Set initial value of CSR_PRI_BASE */
        cpu->k_vcb[51] = 0x10000;
    }

    cpu->k_vcb[15] = kvm_arch_vcpu_id(cs);
    fprintf(stderr, "vcpu %ld init.\n", cpu->k_vcb[15]);

    return kvm_vcpu_ioctl(cs, KVM_SW64_SET_VCB, &cpu->k_vcb);
}

static const uint32_t brk_insn = 0x00000080;

int kvm_arch_insert_sw_breakpoint(CPUState *cs, struct kvm_sw_breakpoint *bp)
{
    if (cpu_memory_rw_debug(cs, bp->pc, (uint8_t *)&bp->saved_insn, 4, 0) ||
        cpu_memory_rw_debug(cs, bp->pc, (uint8_t *)&brk_insn, 4, 1)) {
        return -EINVAL;
    }

    return 0;
}

int kvm_arch_remove_sw_breakpoint(CPUState *cs, struct kvm_sw_breakpoint *bp)
{
    static uint32_t brk;

    if (cpu_memory_rw_debug(cs, bp->pc, (uint8_t *)&brk, 4, 0) ||
        brk != brk_insn ||
        cpu_memory_rw_debug(cs, bp->pc, (uint8_t *)&bp->saved_insn, 4, 1)) {
        return -EINVAL;
    }

    return 0;
}

int kvm_arch_insert_hw_breakpoint(target_ulong addr,
                                  target_ulong len, int type)
{
    qemu_log_mask(LOG_UNIMP, "%s: not implemented\n", __func__);
    return -EINVAL;
}

int kvm_arch_remove_hw_breakpoint(target_ulong addr,
                                  target_ulong len, int type)
{
    qemu_log_mask(LOG_UNIMP, "%s: not implemented\n", __func__);
    return -EINVAL;
}

void kvm_arch_remove_all_hw_breakpoints(void)
{
    qemu_log_mask(LOG_UNIMP, "%s: not implemented\n", __func__);
}

int kvm_arch_add_msi_route_post(struct kvm_irq_routing_entry *route,
                                int vector, PCIDevice *dev)
{
    return -1;
}

int kvm_arch_fixup_msi_route(struct kvm_irq_routing_entry *route,
                             uint64_t address, uint32_t data, PCIDevice *dev)
{
    return 0;
}

void kvm_arch_pre_run(CPUState *cs, struct kvm_run *run)
{
}

MemTxAttrs kvm_arch_post_run(CPUState *cs, struct kvm_run *run)
{
    return MEMTXATTRS_UNSPECIFIED;
}

bool kvm_sw64_handle_debug(CPUState *cs, struct kvm_debug_exit_arch *debug_exit)
{
    SW64CPU *cpu = SW64_CPU(cs);
    CPUSW64State *env = &cpu->env;

    /* Ensure PC is synchronised */
    kvm_cpu_synchronize_state(cs);

    /* For gdb correctness, remove the mode bit if it exists */
    if (env->pc & 0x2) {
        env->pc &= ~0x2;
        debug_exit->epc &= ~0x2;
    }

    if (cs->singlestep_enabled) {
        return true;
    } else if (kvm_find_sw_breakpoint(cs, debug_exit->epc)) {
        return true;
    } else {
        error_report("%s: unhandled debug exit (%"PRIx64", %"PRIx64")",
                     __func__, env->pc, debug_exit->epc);
    }

    return false;
}

int kvm_arch_handle_exit(CPUState *cs, struct kvm_run *run)
{
    int ret = 0;

    switch (run->exit_reason) {
    case KVM_EXIT_DEBUG:
        if (kvm_sw64_handle_debug(cs, &run->debug.arch)) {
            ret = EXCP_DEBUG;
        } /* otherwise return to guest */
        break;
    default:
        qemu_log_mask(LOG_UNIMP, "%s: un-handled exit reason %d\n",
                      __func__, run->exit_reason);
        break;
    }
    return ret;
}

bool kvm_arch_stop_on_emulation_error(CPUState *cs)
{
    return true;
}

int kvm_arch_process_async_events(CPUState *cs)
{
    return 0;
}

void kvm_arch_update_guest_debug(CPUState *cs, struct kvm_guest_debug *dbg)
{
}

void kvm_arch_init_irq_routing(KVMState *s)
{
    /* We know at this point that we're using the in-kernel
     * irqchip, so we can use irqfds, and on x86 we know
     * we can use msi via irqfd and GSI routing.
     */
    kvm_msi_via_irqfd_allowed = true;
    kvm_gsi_routing_allowed = true;
}

int kvm_arch_irqchip_create(KVMState *s)
{
    return 0;
}

int kvm_arch_release_virq_post(int virq)
{
    return -1;
}

int kvm_arch_msi_data_to_gsi(uint32_t data)
{
    return -1;
}


void kvm_sw64_register_slave(SW64CPU *cpu)
{
    CPUState *cs = CPU(cpu);

    kvm_vcpu_ioctl(cs, KVM_SW64_USE_SLAVE, NULL);
}

bool kvm_arch_cpu_check_are_resettable(void)
{
    return true;
}

void kvm_arch_accel_class_init(ObjectClass *oc)
{
}

int kvm_arch_get_default_type(MachineState *ms)
{
    return 0;
}

static int
get_str_ui(char const *s, char **end_ptr, int base, unsigned int *result)
{
    unsigned long long val;
    char *p;
    bool err = false;

    errno = 0;
    val = g_ascii_strtoull(s, &p, base);
    /* This one's tricky.  We _want_ to allow "-1" as shorthand for
     * UINT_MAX regardless of whether long is 32-bit or 64-bit.  But
     * g_ascii_strtoull treats "-1" as ULLONG_MAX, and going from ullong back
     * to uint differs depending on the size of uint.
     */
    if (memchr(s, '-', p - s)) {
        if (-val > UINT_MAX) {
            err = true;
        } else {
            val &= UINT_MAX;
        }
    }

    err |= (errno || (!end_ptr && *p) || p == s || (unsigned int) val != val);
    if (end_ptr) {
        *end_ptr = p;
    }
    if (err) {
        return -1;
    }
    *result = val;
    return 0;
}

static int
sw64_parse_host_cpu_mode_string(const char *str,
                                const char *prefix,
                                unsigned int *mode)
{
    char *p;
    unsigned int ui;
    /* If the string doesn't start with the expected prefix, then
     * we're not looking at the right string and we should move on
     */
    if (!(strncmp(str, prefix, strlen(prefix)) == 0)) {
        return 1;
    }
    /* Skip the prefix */
    str += strlen(prefix);
    /* Skip all whitespace */
    while (g_ascii_isspace(*str)) {
        str++;
    }
    if (*str == '\0') {
        goto error;
    }
    /* Skip the colon. If anything but a colon is found, then we're
     * not looking at the right string and we should move on
     */
    if (*str != ':') {
        return 1;
    }
    str++;
    /* Skip all whitespace */
    while (g_ascii_isspace(*str)) {
        str++;
    }
    if (*str == '\0') {
        goto error;
    }

    if (get_str_ui(str, &p, 10, &ui) < 0 ||
        (*p != '.' && *p != '\0' && !g_ascii_isspace(*p))) {
        goto error;
    }

    *mode = ui;
    return 0;

error:
    error_report("%s: Missing or invalid CPU variation in cpuinfo %s",
                 __func__, CPUINFO_PATH);
    return -1;
}

int
sw64_parse_host_cpu_mode(FILE *cpuinfo, unsigned int *mode)
{
    const char *prefix = "cpu variation";
    char line[1024];

    while (fgets(line, sizeof(line), cpuinfo) != NULL) {
        if (sw64_parse_host_cpu_mode_string(line, prefix, mode) < 0) {
            return -1;
        }
    }

    return 0;
}
