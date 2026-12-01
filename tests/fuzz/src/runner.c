#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

#include <irq_ctrl.h>
#include <nsi_cpu_if.h>
#include <nsi_main_semipublic.h>
#include <zephyr/irq.h>
#include <zephyr/kernel.h>

void plejd_fuzz_process(const uint8_t *data, size_t size);

static const uint8_t *input;
static size_t input_size;
static bool processed;
K_SEM_DEFINE(fuzz_sem, 0, 1);

static void fuzz_isr(const void *arg) {
  ARG_UNUSED(arg);
  k_sem_give(&fuzz_sem);
}

int main(void) {
  IRQ_CONNECT(CONFIG_ARCH_POSIX_FUZZ_IRQ, 0, fuzz_isr, NULL, 0);
  irq_enable(CONFIG_ARCH_POSIX_FUZZ_IRQ);
  while (true) {
    k_sem_take(&fuzz_sem, K_FOREVER);
    plejd_fuzz_process(input, input_size);
    processed = true;
  }
}

NATIVE_SIMULATOR_IF int LLVMFuzzerTestOneInput(const uint8_t *data,
                                               size_t size) {
  static bool initialized;

  if (!initialized) {
    nsi_init(0, NULL);
    initialized = true;
  }
  input = data;
  input_size = size;
  processed = false;
  hw_irq_ctrl_set_irq(CONFIG_ARCH_POSIX_FUZZ_IRQ);
  nsi_exec_for(k_ticks_to_us_ceil64(CONFIG_ARCH_POSIX_FUZZ_TICKS));
  if (!processed) {
    abort();
  }
  return 0;
}
