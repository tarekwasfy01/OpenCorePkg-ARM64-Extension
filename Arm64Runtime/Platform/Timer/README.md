# Virtual generic timer

The timer exposes a 64-bit counter, compare value, TVAL, control and
frequency. The runtime handles the EL1 forms of CNTFRQ, CNTVCT and the
virtual timer registers. The machine advances the counter explicitly using
`Arm64TcgRuntimeAdvanceTimer`. A timer IRQ is sampled at block boundaries
through the restricted EL1 exception model.

The caller must supply a clock and advance ticks at the correct rate.
The model does not yet include physical timers, EL0 access controls,
interrupt-controller routing or a host wall-clock source. The 24 MHz
frequency used by the EFI fixture is configurable.

Run the standalone timer tests from the repository root.

```sh
cc -std=c11 -Wall -Wextra -Werror Arm64Runtime/Platform/Timer/GenericTimer.c \\
  Arm64Runtime/Platform/Timer/Test.c -o /tmp/oc-timer-test
/tmp/oc-timer-test
```
