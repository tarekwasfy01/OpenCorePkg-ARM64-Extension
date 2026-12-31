/*
 * CLANGPDB supplies a trap function for unreachable code and __builtin_trap.
 * Keep the failure local to the test library, with no firmware dependency.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
__attribute__((noreturn)) void OcQemuFatalTrap(void)
{
    __asm__ volatile("ud2");
    for (;;) __asm__ volatile("pause");
}
