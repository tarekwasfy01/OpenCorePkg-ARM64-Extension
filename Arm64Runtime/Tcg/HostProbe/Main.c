/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <stdio.h>

/* QEMU defines its original entry point under this name in the probe build. */
int OcProbeQemuMain(int argc, char **argv);

int main(int argc, char **argv)
{
    fputs("OPENCORE HOST PROBE ENTERED\n", stderr);
    return OcProbeQemuMain(argc, argv);
}
